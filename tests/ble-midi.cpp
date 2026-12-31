#include "../firmware/src/ble_midi.h"
#include "../firmware/src/library.h"
#include "../firmware/src/usb_midi_transport.h"
#include <algorithm>
#include <initializer_list>
#include <cassert>
#include <cstdio>
#include <vector>
#include <cstring>

namespace {
using namespace seed::ble_midi;
void packets() {
    for(unsigned status:{0x80u,0x90u,0xb0u,0xc0u,0xd0u,0xe0u,0xf8u,0xfau,0xfbu,0xfcu}) {
        for(unsigned timestamp:{0u,127u,128u,8191u,8192u,65535u}) {
            uint8_t bytes[5]{};
            const unsigned n=encode({uint16_t(timestamp),uint8_t(status),60,100},bytes);
            assert(n==3+dataCount(status) && bytes[0]==(0x80|((timestamp>>7)&63)) && bytes[1]==(0x80|(timestamp&127)));
            Batch batch{};assert(decode(bytes,n,batch) && batch.count==1);
            const auto m=batch.events[0];assert(m.timestamp==(timestamp&8191) && m.status==status);
            if(dataCount(status)) assert(m.a==60);
            if(dataCount(status)==2) assert(m.b==100);
        }
    }
    const uint8_t multi[]={0xbf,0xfe,0x91,60,80,0xff,61,90,0x80,0xf8,0x81,62,100,0x82,0xb1,123,0};
    Batch batch{};assert(decode(multi,sizeof multi,batch) && batch.count==5);
    assert(batch.events[0].timestamp==8190 && batch.events[1].timestamp==8191 && batch.events[2].timestamp==0);
    assert(batch.events[3].status==0x91 && batch.events[3].timestamp==1);
    Keys keys;keys.apply({0,0x90,60,100});
    for(unsigned i=0;i<batch.count;++i) keys.apply(batch.events[i]);
    assert(keys.count()==1 && keys.held(0,60) && !keys.held(1,60) && !keys.held(1,61) && !keys.held(1,62));
    keys.apply({0,0x90,60,100});assert(keys.count()==1); // duplicate idempotent
    keys.apply({0,0x90,60,0});assert(!keys.held(0,60) && keys.count()==0);
    keys.apply({0,0x9f,127,127});assert(keys.held(15,127));
    keys.apply({0,0x8f,127,1});assert(!keys.held(15,127));
    keys.apply({0,0x90,1,1});keys.clear();assert(!keys.held(0,1) && keys.count()==0);
    const uint8_t malformed[][5]={{0xc0,0x80,0x90,60,100},{0x80,0x01,0x90,60,100},
        {0x80,0x80,0x90,60,0xff},{0x80,0x80,0xf0,1,2},{0x80,0x80,60,1,2}};
    for(auto& bytes:malformed) {const auto before=batch.count;assert(!decode(bytes,5,batch) && batch.count==before);}
    assert(!decode(multi,1,batch) && !decode(nullptr,3,batch));
    uint8_t overflow[64]{};overflow[0]=0x80;
    for(unsigned i=1;i<35;i+=2) {overflow[i]=0x80;overflow[i+1]=0xf8;}
    assert(!decode(overflow,35,batch)); // 17 events, reject completely
}
void leaderBehavior() {
    Leader leader;std::vector<uint8_t> events;
    auto emit=[&](ClockEvent e){events.push_back(e.status);return true;};
    leader.setLink(1,{10,true,false});
    leader.observe({11,true,false},0,false,emit);assert(events.empty());
    leader.observe({11,false,true},0,false,emit);
    leader.observe({11,true,false},0,false,emit);assert(events.empty());
    leader.observe({0,false,false},0,false,emit);
    leader.observe({0,true,false},0,false,emit);
    assert((events==std::vector<uint8_t>{start,clock}));
    leader.observe({1,true,false},0,false,emit);
    leader.observe({1,false,true},0,false,emit);
    leader.observe({1,true,false},0,false,emit);
    leader.observe({2,true,false},0,false,emit);
    assert((events==std::vector<uint8_t>{start,clock,clock,stop,resume,clock}));
    leader.observe({0,true,false},0,true,emit);
    assert(events[events.size()-2]==start && events.back()==clock);
    leader.observe({2,true,false},0,false,emit);assert(leader.fault());
    const unsigned old=events.size();leader.observe({3,true,false},0,false,emit);assert(events.size()==old);
    leader.setLink(0,{});leader.setLink(2,{});
    leader.observe({0,true,false},0,false,[&](ClockEvent){return false;});assert(leader.fault());
    leader.setLink(3,{});assert(!leader.fault());
}
void actualEngine() {
    seed::Terminal actual(22050),control(22050);
    seed::Player player,other;
    Leader leader;leader.setLink(1,actual.midiClockState());
    assert(player.submit(actual,"study D1")==seed::Reply::PresetStarted);
    assert(other.submit(control,"study D1")==seed::Reply::PresetStarted);
    std::vector<unsigned> ticks;unsigned base=0;
    const unsigned bpm=actual.status().bpm;
    auto emit=[&](ClockEvent e){if(e.status==clock) ticks.push_back(e.milliseconds);return true;};
    leader.observe(actual.midiClockState(),0,true,emit);
    for(unsigned i=0;i<300;++i) {
        int16_t a[256]{},b[256]{};
        player.prepare(actual);other.prepare(control);
        player.renderObserved(actual,a,[&](ClockState state,unsigned frame,bool restart){leader.observe(state,base+frame,restart,emit);});
        other.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));base+=256;
    }
    assert(!leader.fault() && ticks.size()>100 && ticks.front()==0);
    for(unsigned i=1;i<ticks.size();++i) {
        const unsigned expected=(i*22050u*60u+bpm*24u-1)/(bpm*24u);
        assert(ticks[i]==expected);
    }
    assert(ticks.size()==base*bpm*24u/(22050u*60u)+1);
    std::vector<uint8_t> transport;
    auto capture=[&](ClockEvent e){transport.push_back(e.status);return true;};
    assert(player.submit(actual,"pause")==seed::Reply::Paused);
    leader.observe(actual.midiClockState(),base,false,capture);
    int16_t quiet[256]{};
    player.renderObserved(actual,quiet,[&](ClockState state,unsigned frame,bool restart){leader.observe(state,base+frame,restart,capture);});
    assert(player.submit(actual,"play")==seed::Reply::Resumed);
    leader.observe(actual.midiClockState(),base,false,capture);
    assert(player.submit(actual,"stop")==seed::Reply::Stopped);
    leader.observe(actual.midiClockState(),base,false,capture);
    assert(player.submit(actual,"play")==seed::Reply::Resumed);
    leader.observe(actual.midiClockState(),base,false,capture);
    assert((transport==std::vector<uint8_t>{stop,resume,stop,start,clock}));
    std::printf("BLE MIDI: %zu exact engine clock boundaries at %u BPM, %u samples PCM identical.\n",ticks.size(),bpm,base);
}
void actualFollower() {
    seed::Terminal engine(22050);seed::Player player;
    assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted);
    Follower follower;follower.connect(engine);
    RxDiagnostics diagnostics;
    assert(engine.midiFollowing() && !engine.midiClockState().active);
    auto receive=[&](uint8_t status,unsigned ms) {
        const auto prior=follower.state();
        const Message message{uint16_t((8190u+ms)&8191),status,0,0};
        follower.receive(message,ms,engine);
        diagnostics.message(message,ms,prior==Follower::State::Armed || prior==Follower::State::Running || prior==Follower::State::Resume);
    };
    auto render=[&] {
        int16_t block[256]{};player.render(engine,block);
        return engine.midiClockState().tick;
    };
    receive(clock,0);assert(!engine.midiClockState().active && render()==0);
    receive(start,1);assert(follower.state()==Follower::State::Armed && render()==0 && !engine.status().running);
    receive(clock,20);assert(follower.state()==Follower::State::Running && engine.midiClockState().active && engine.status().hits==1);
    assert(engine.midiClockState().tick==0);
    for(unsigned i=1;i<=120;++i) {
        receive(clock,20+i*20);
        assert(engine.midiClockState().tick==i);
        // Deliberately render much more than one normal tick; external
        // source, not the local sample tempo, exclusively advances phase.
        for(unsigned j=0;j<5;++j) assert(render()==i);
    }
    assert(follower.estimatedBpm()==125 && engine.status().bpm==125);
    assert(diagnostics.stats.clocks==122 && diagnostics.stats.accepted==121 && diagnostics.stats.ignored==1);
    assert(diagnostics.stats.wire.count==120 && diagnostics.stats.wire.min==20 && diagnostics.stats.wire.max==20 &&
           diagnostics.stats.arrival.min==20 && diagnostics.stats.arrival.max==20 && diagnostics.stats.deviation.max==0);
    receive(stop,2421);assert(follower.state()==Follower::State::Paused && !engine.midiClockState().active && render()==120);
    receive(clock,2440);assert(render()==120);
    receive(resume,2441);assert(follower.state()==Follower::State::Resume && render()==120);
    receive(clock,2460);assert(follower.state()==Follower::State::Running && render()==121);
    assert(!follower.timeout(2959,engine) && render()==121);
    assert(follower.timeout(2960,engine) && follower.state()==Follower::State::Idle && !engine.midiClockState().active && render()==0);
    receive(clock,2980);assert(!engine.midiClockState().active && render()==0);
    receive(start,2999);receive(clock,3000);assert(engine.midiClockState().active && render()==0);
    follower.localStop(engine);receive(clock,3020);assert(!engine.midiClockState().active && render()==0);
    follower.disconnect(engine);assert(!engine.midiFollowing() && !engine.midiClockState().active);
    assert(player.submit(engine,"play")==seed::Reply::Resumed);
    for(unsigned i=0;i<8;++i) render();
    assert(engine.midiClockState().tick>0); // local clock only after explicit play
    // Millisecond wrap-safe 500ms timeout and no F8-only restart.
    follower.connect(engine);
    follower.receive({0,start,0,0},0xffffff00u,engine);
    follower.receive({0,clock,0,0},0xffffff10u,engine);
    assert(!follower.timeout(0x103u,engine));
    assert(follower.timeout(0x104u,engine));
    std::puts("BLE follower: 120 exact tick positions, real first step, no local phase drift, pause/continue/timeout/loss.");
}

// Offline mirror of the RX owner boundary: callback copies, owner checks
// timeout then bounded queue age/decode, applies transport and monitor.
// This intentionally does not simulate RF, FreeRTOS wake time or DMA.
struct FollowerRxModel {
    struct Entry {uint32_t arrived=0;unsigned size=0;uint8_t bytes[64]{};};
    seed::Terminal engine{22050};seed::Player player;Follower follower;
    RxDiagnostics diag;RemoteNotes notes;std::vector<Entry> fifo;
    bool connected=true;unsigned peak=0,ownerJump=0;RxFault fault=RxFault::None,pending=RxFault::None;
    FollowerRxModel() {
        assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted);
        follower.connect(engine);notes.reset(true);
    }
    void fail(RxFault reason) {
        fault=reason;connected=false;diag.lost(reason);
        diag.panic(notes.keys(),notes.voices());notes.reset(false);
        follower.disconnect(engine);fifo.clear();
    }
    void notify(const Entry& entry) {
        if(!connected || pending!=RxFault::None) return;
        if(entry.size<3 || entry.size>64) {pending=RxFault::Malformed;return;}
        if(fifo.size()==8) {pending=RxFault::Overflow;return;}
        fifo.push_back(entry);peak=std::max(peak,unsigned(fifo.size()));
    }
    // Standards-valid explicit status bytes. Unlike sender Packet, RX
    // permits different timestamp lows in one packet, one wrap of low7.
    void send(uint32_t arrival,std::initializer_list<Message> messages) {
        Entry entry;entry.arrived=arrival;
        for(auto m:messages) {
            uint8_t data[5]{};const unsigned n=encode(m,data),skip=entry.size?1:0;
            assert(n && entry.size+n-skip<=20);
            std::memcpy(entry.bytes+entry.size,data+skip,n-skip);entry.size+=n-skip;
        }
        Batch batch{};assert(decode(entry.bytes,entry.size,batch) && batch.count==messages.size());
        unsigned i=0;for(auto m:messages) {
            const auto d=batch.events[i++];assert(d.timestamp==(m.timestamp&8191) && d.status==m.status && d.a==m.a && d.b==m.b);
        }
        notify(entry);
    }
    void one(uint32_t arrival,uint32_t stamp,uint8_t status,uint8_t a=0,uint8_t b=0) {
        send(arrival,{{uint16_t(stamp&8191),status,a,b}});
    }
    void owner(uint32_t now) {
        if(!connected) return;
        if(pending!=RxFault::None) {fail(pending);return;}
        if(follower.timeout(now,engine)) {
            diag.timeout();diag.panic(notes.keys(),notes.voices());notes.reset(true);
        }
        diag.depth(unsigned(fifo.size()));
        const unsigned before=engine.midiClockState().tick;
        for(unsigned count=0;count<8 && !fifo.empty();++count) {
            const auto entry=fifo.front();fifo.erase(fifo.begin());
            const auto age=int32_t(now-entry.arrived);
            diag.packet(entry.size,age>0?unsigned(age):0);
            if(age>100) {fail(RxFault::Stale);return;}
            Batch batch{};if(!decode(entry.bytes,entry.size,batch)) {fail(RxFault::Malformed);return;}
            for(unsigned i=0;i<batch.count;++i) {
                const auto m=batch.events[i];const auto previous=notes.dropped();
                notes.apply(m,22050);const auto prior=follower.state();
                const bool accept=prior==Follower::State::Armed || prior==Follower::State::Running || prior==Follower::State::Resume;
                follower.receive(m,entry.arrived,engine);
                diag.message(m,entry.arrived,accept,notes.dropped()-previous);
            }
        }
        const auto after=engine.midiClockState().tick;
        if(after>=before) ownerJump=std::max(ownerJump,after-before);
        int16_t pcm[256]{};player.render(engine,pcm);
        assert(engine.midiClockState().tick==after); // only received pulses move phase
    }
};
void followerRxMatrix() {
    using S=Follower::State;
    for(uint32_t anchor:{10000u,0xffffff80u}) {
        for(bool batch:{false,true}) {
            FollowerRxModel rx;
            rx.one(anchor,anchor,start);rx.owner(anchor);
            for(unsigned i=0;i<120;i+=batch?2:1) {
                const auto t=anchor+20+i*20;
                if(batch) rx.send(t+20,{{uint16_t(t&8191),clock,0,0},{uint16_t((t+20)&8191),clock,0,0}});
                else rx.one(t,t,clock);
                rx.owner(t+(batch?20:0)+3);
            }
            const auto& stats=rx.diag.stats;
            assert(rx.follower.state()==S::Running && rx.engine.midiClockState().tick==119 && rx.follower.estimatedBpm()==125);
            assert(stats.accepted==120 && stats.clocks==120 && stats.wire.count==119 && stats.wire.min==20 && stats.wire.max==20);
            assert(stats.age.max==3 && stats.arrival.min==(batch?0u:20u) && stats.arrival.max==(batch?40u:20u));
            assert(rx.ownerJump==(batch?2u:1u) && rx.peak==1);
            std::printf("BLE RX matrix %s wrap=%u ticks=119 BPM125 ownerJump=%u arrival=%u..%u wire=20 ageMax3 packets=%lu\n",
                        batch?"two-F8 batch":"single-F8",anchor>10000,rx.ownerJump,stats.arrival.min,stats.arrival.max,(unsigned long)stats.packets);
            // FC holds exact phase, FB next received F8 resumes, no
            // autonomous clock between owner boundaries.
            rx.one(anchor+2420,anchor+2420,stop);rx.owner(anchor+2420);
            rx.one(anchor+2440,anchor+2440,clock);rx.owner(anchor+2440);
            assert(rx.follower.state()==S::Paused && rx.engine.midiClockState().tick==119);
            rx.one(anchor+2460,anchor+2460,resume);rx.owner(anchor+2460);
            rx.one(anchor+2480,anchor+2480,clock);rx.owner(anchor+2480);
            assert(rx.follower.state()==S::Running && rx.engine.midiClockState().tick==120);
        }
        FollowerRxModel odd;
        odd.one(anchor,anchor,start);odd.owner(anchor);
        odd.one(anchor+20,anchor+20,clock);odd.owner(anchor+20);
        odd.one(anchor+40,anchor+20,clock);odd.owner(anchor+40); // duplicate wire stamp
        odd.one(anchor+60,anchor+220,clock);odd.owner(anchor+60); // 200ms sender gap
        assert(odd.engine.midiClockState().tick==2 && odd.diag.stats.accepted==3 &&
               odd.diag.stats.wireGaps==2 && odd.follower.estimatedBpm()==0);
        odd.one(anchor+80,anchor+240,0x90,60,100);odd.owner(anchor+80);
        assert(odd.notes.keys()==1 && odd.notes.voices()==1);
        // Arrival of a fresh F8 just as timeout is observed does not
        // implicitly rearm transport; timeout uses last accepted clock arrival.
        odd.one(anchor+559,anchor+250,clock);
        odd.owner(anchor+560);
        assert(odd.follower.state()==S::Idle && odd.engine.midiClockState().tick==0 &&
               odd.diag.stats.timeouts==1 && odd.diag.stats.ignored==1 &&
               odd.diag.stats.clearedKeys==1 && odd.diag.stats.clearedVoices==1);
        odd.one(anchor+561,anchor+561,start);odd.one(anchor+562,anchor+562,clock);odd.owner(anchor+562);
        assert(odd.follower.state()==S::Running && odd.engine.midiClockState().tick==0);
        std::printf("BLE RX matrix anomalous stamp wrap=%u duplicate+200ms gap advance 2 ticks, wireGaps=2, 500ms timeout clears key/voice and fresh FA required\n",anchor>10000);
        // Eight queued packets are processed in a single owner boundary.
        FollowerRxModel queued;
        queued.one(anchor,anchor,start);queued.owner(anchor);
        for(unsigned i=0;i<8;++i) queued.one(anchor+20+i*5,anchor+20+i*20,clock);
        queued.owner(anchor+60);
        assert(queued.peak==8 && queued.ownerJump==7 && queued.engine.midiClockState().tick==7 &&
               queued.diag.stats.age.max==40 && queued.diag.stats.accepted==8);
        // 100ms age is accepted; 101ms age disconnects, releases note,
        // and a lone later pulse cannot restore the failed link.
        queued.one(anchor+61,anchor+180,0x90,62,100);queued.owner(anchor+161);
        assert(queued.connected && queued.notes.keys()==1 && queued.diag.stats.age.max==100);
        queued.one(anchor+162,anchor+180,clock);queued.owner(anchor+263);
        assert(!queued.connected && queued.fault==RxFault::Stale && !queued.notes.keys() && queued.diag.stats.stale==1);
        queued.one(anchor+264,anchor+264,clock);queued.owner(anchor+264);assert(!queued.engine.midiClockState().active);
        FollowerRxModel overflow;
        overflow.one(anchor,anchor,start);overflow.owner(anchor);
        for(unsigned i=0;i<9;++i) overflow.one(anchor+20+i,anchor+20+i*20,clock);
        assert(overflow.connected && overflow.pending==RxFault::Overflow && overflow.peak==8);
        overflow.owner(anchor+32);
        assert(!overflow.connected && overflow.fault==RxFault::Overflow && overflow.diag.stats.overflow==1);
        FollowerRxModel malformed;
        malformed.one(anchor,anchor,0x90,64,100);malformed.owner(anchor);
        assert(malformed.notes.keys()==1);
        FollowerRxModel::Entry broken{};broken.arrived=anchor+1;broken.size=3;
        broken.bytes[0]=0x80;broken.bytes[1]=0;broken.bytes[2]=clock;
        malformed.notify(broken);assert(malformed.connected && malformed.notes.keys()==1);
        malformed.owner(anchor+1);
        assert(!malformed.connected && malformed.fault==RxFault::Malformed && !malformed.notes.keys());
        std::printf("BLE RX matrix queue wrap=%u max8 packets jump7 ticks, age100 accepts/101 faults, ninth packet faults at owner, malformed releases key\n",anchor>10000);
    }
}


// Notification identity is not a transport event ID. Exact bytes can
// legitimately recur after a wrapped timestamp and fresh transport start.
void packetIdentityLimits() {
    FollowerRxModel rx;
    constexpr uint32_t at=1000;
    auto startPacket=[](uint32_t stamp) {
        Packet packet{};
        assert(packet.append({uint16_t(stamp&8191),start,0,0}));
        assert(packet.append({uint16_t(stamp&8191),clock,0,0}));
        return packet;
    };
    const auto first=startPacket(at),later=startPacket(at+8192);
    assert(first.size==later.size && !std::memcmp(first.bytes,later.bytes,first.size));
    auto deliver=[&](const Packet& packet,uint32_t arrived) {
        FollowerRxModel::Entry entry{};entry.arrived=arrived;entry.size=packet.size;
        std::memcpy(entry.bytes,packet.bytes,packet.size);rx.notify(entry);rx.owner(arrived);
    };
    deliver(first,at);
    assert(rx.follower.state()==Follower::State::Running && rx.engine.midiClockState().tick==0);
    rx.owner(at+500);
    assert(rx.follower.state()==Follower::State::Idle && rx.diag.stats.timeouts==1);
    // No intervening notification. Identical bytes now mean a new
    // explicit Start + first Clock, not a retransmission.
    deliver(later,at+8192);
    assert(rx.follower.state()==Follower::State::Running && rx.engine.midiClockState().tick==0 &&
           rx.diag.stats.starts==2 && rx.diag.stats.accepted==2);
    uint8_t bytes[5]{},same[5]{};
    const auto n=encode({uint16_t((at+8212)&8191),clock,0,0},bytes);
    const auto nn=encode({uint16_t((at+8212)&8191),clock,0,0},same);
    assert(n==nn && !std::memcmp(bytes,same,n));
    // A byte-exact replay within the controlled session is observable,
    // but no field tells the receiver whether it is an app retry,
    // duplicate source emission, or sender timestamp problem.
    Packet f8{};assert(f8.append({uint16_t((at+8212)&8191),clock,0,0}));
    deliver(f8,at+8212);deliver(f8,at+8232);
    assert(rx.engine.midiClockState().tick==2 && rx.diag.stats.wireGaps==1);
    std::puts("BLE identity: exact FA+F8 bytes recur after 8192ms and timeout, must allow fresh start; adjacent exact F8 copies add a tick and wireGap, identity alone is not transport proof.");
}

void monitorVolume() {
    RemoteNotes volume,reference;
    volume.reset(true);reference.reset(true);
    auto rx=[&](Message m) {
        uint8_t packet[5]{};Batch batch{};
        const auto size=encode(m,packet);
        assert(decode(packet,size,batch) && batch.count==1);
        volume.apply(batch.events[0],22050);
    };
    rx({0,0xbf,7,0});rx({0,0x9f,69,127});
    rx({0,0x91,64,127});reference.apply({0,0x91,64,127},22050);
    for(int i=0;i<512;++i) assert(volume.sample(22050)==reference.sample(22050));
    assert(volume.voices()==2 && volume.held(15,69));
    rx({0,0xb1,7,0});
    for(int i=0;i<256;++i) volume.sample(22050);
    assert(volume.sample(22050)==0 && volume.keys()==2);
    rx({0,0xbf,7,64});
    float peak=0;
    for(int i=0;i<512;++i) peak=std::max(peak,volume.sample(22050));
    assert(peak>0.029f && peak<0.031f);
    rx({0,0x8f,69,0});rx({0,0xbf,7,127});
    rx({0,0xb1,123,0});rx({0,0xb1,7,127});
    for(int i=0;i<256;++i) volume.sample(22050);
    assert(!volume.keys() && !volume.voices());
    rx({0,0xbf,7,0});volume.reset(true);
    rx({0,0x9f,69,127});
    peak=0;
    for(int i=0;i<512;++i) peak=std::max(peak,volume.sample(22050));
    assert(peak>0.059f && peak<=0.06f);
    std::puts("BLE CC7: channel isolation, held silence, gain, release and epoch reset passed.");
}

void isolatedNotes() {
    monitorVolume();
    RemoteNotes notes;notes.reset(false);
    notes.apply({0,0x90,60,100},22050);
    assert(notes.held(0,60) && notes.keys()==1 && notes.voices()==0);
    notes.reset(true);
    // Independent channel/note ownership, no stealing, overflow remains
    // a ledger entry but cannot displace any existing monitor voice.
    for(unsigned i=0;i<8;++i) notes.apply({0,uint8_t(0x90+(i%2)),uint8_t(60+i),100},22050);
    assert(notes.keys()==8 && notes.voices()==8);
    notes.apply({0,0x90,80,100},22050);
    notes.apply({0,0x90,80,100},22050);
    assert(notes.keys()==9 && notes.voices()==8 && notes.dropped()==1 && notes.held(0,80));
    int16_t audio[256]{};notes.mix(audio,22050);
    bool audible=false;for(auto x:audio) audible|=x!=0;assert(audible);
    notes.apply({0,0xb0,123,0},22050);
    assert(notes.keys()==4 && !notes.held(0,60) && notes.held(1,61));
    notes.mix(audio,22050);assert(notes.voices()==4);
    for(unsigned i=1;i<8;i+=2) notes.apply({0,0x91,uint8_t(60+i),0},22050);
    notes.mix(audio,22050);assert(notes.keys()==0 && notes.voices()==0);
    notes.apply({0,0x90,127,127},22050);assert(notes.keys()==1 && notes.voices()==0); // Nyquist guard
    notes.reset(true);
    seed::Terminal engine(22050),control(22050);seed::Player a,b;
    assert(a.submit(engine,"study D1")==seed::Reply::PresetStarted && b.submit(control,"study D1")==seed::Reply::PresetStarted);
    notes.apply({0,0x90,69,127},22050);
    for(unsigned i=0;i<16;++i) {
        int16_t raw[256]{},same[256]{};
        a.render(engine,raw);b.render(control,same);assert(!std::memcmp(raw,same,sizeof raw));
        notes.mix(raw,22050);assert(std::memcmp(raw,same,sizeof raw)!=0);
    }
    notes.reset(false); // disconnect/loss clears immediately; no local voice mutation
    int16_t raw[256]{},same[256]{};
    a.render(engine,raw);b.render(control,same);notes.mix(raw,22050);
    assert(!std::memcmp(raw,same,sizeof raw) && notes.keys()==0 && notes.voices()==0);
    std::puts("BLE remote notes: 8 isolated sine monitors, source-local CC123, no steal, overflow/Nyquist and local PCM parity.");
}

void localNoteOwnership() {
    LocalNotes<3> tx;tx.set(true);
    std::vector<Message> out;
    auto drain=[&]{assert(tx.drain([&](Message m){out.push_back(m);return true;}));};
    const uint8_t a[]={60,64,67},b[]={60};
    tx.trigger(0,3,a,3,100,3);
    tx.trigger(1,3,b,1,90,5);
    drain();assert(out.size()==3 && out[0].status==0x93 && out[0].a==60 && out[1].a==64 && out[2].a==67);
    for(unsigned i=0;i<3;++i) tx.advance([](unsigned){return true;});
    drain();assert(out.size()==5 && out[3].status==0x83 && out[3].a==64 && out[4].a==67);
    tx.extend(1,4);
    for(unsigned i=0;i<3;++i) tx.advance([](unsigned){return true;});
    drain();assert(out.size()==5);
    tx.advance([](unsigned){return true;});drain();
    assert(out.size()==6 && out.back().status==0x83 && out.back().a==60);
    tx.trigger(2,0,b,1,64,5);tx.reconcile([](unsigned){return false;});drain();
    assert(out.size()==8 && out[6].status==0x90 && out[7].status==0x80);
    tx.suspend();tx.trigger(2,0,b,1,64,5);tx.resumeCapture();drain();assert(out.size()==8);
    // Force more than fixed owner staging; fault is sticky until link reset.
    for(unsigned i=0;i<40;++i) tx.trigger(0,0,b,1,64,5);
    assert(tx.fault() && !tx.drain([](Message){return true;}));
    tx.set(false);tx.set(true);assert(!tx.fault());
    tx.trigger(0,0,b,1,64,5);assert(!tx.drain([](Message){return false;}) && tx.fault());
    Packet packet{};
    const Message messages[]={{8191,start,0,0},{8191,clock,0,0},{8191,0x90,36,127},{8191,0x93,60,90},{8191,0x93,64,90}};
    for(auto m:messages) assert(packet.append(m));
    const unsigned size=packet.size;assert(size==17);
    assert(!packet.append({8191,0x93,67,90}) && packet.size==size);
    assert(!packet.append({0,clock,0,0}) && packet.size==size);
    Batch decoded{};assert(decode(packet.bytes,packet.size,decoded) && decoded.count==5);
    for(unsigned i=0;i<5;++i) assert(decoded.events[i].status==messages[i].status && decoded.events[i].a==messages[i].a && decoded.events[i].b==messages[i].b);
}
void actualLocalTx() {
    seed::Terminal engine(22050),control(22050);seed::Player player,other;
    engine.midiLocalNotesSet(true);
    Leader leader;leader.setLink(1,engine.midiClockState());
    assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted && other.submit(control,"study D1")==seed::Reply::PresetStarted);
    struct Trace {unsigned frame;uint8_t status,a,b;};
    std::vector<Trace> trace;
    Keys wire;
    unsigned ons=0,offs=0,clockCount=0;
    auto push=[&](unsigned frame,uint8_t status,uint8_t a,uint8_t b) {
        if(!trace.empty()) assert(frame>=trace.back().frame);
        trace.push_back({frame,status,a,b});
        const unsigned kind=status&0xf0,ch=status&15;
        if(kind==0x90 && b) {assert(!wire.held(ch,a));++ons;}
        else if(kind==0x80 || (kind==0x90 && !b)) {assert(wire.held(ch,a));++offs;}
        if(status==clock) ++clockCount;
        wire.apply({0,status,a,b});
        return true;
    };
    auto observe=[&](ClockState state,unsigned frame,bool restart) {
        leader.observe(state,frame,restart,[&](ClockEvent e){return push(e.milliseconds,e.status,e.a,e.b);});
        assert(engine.midiLocalNotesDrain([&](Message m){return push(frame,m.status,m.a,m.b);}));
    };
    observe(engine.midiClockState(),0,true);
    assert(trace.size()>=4 && trace[0].status==start && trace[1].status==clock);
    bool initialKick=false,initialLead=false;
    for(const auto& e:trace) {
        if(e.status==0x90 && e.a==36) {assert(e.frame==0 && e.b>0);initialKick=true;}
        if(e.status==0x93) {assert(e.frame==0 && e.b>0);initialLead=true;}
    }
    assert(initialKick && initialLead);
    const unsigned kickVelocity=(engine.studio().lanes[0].steps[0].velocity*127u+50)/100;
    for(const auto& e:trace) if(e.status==0x90 && e.a==36) assert(e.b==kickVelocity);
    const unsigned bpm=engine.status().bpm;
    const unsigned gate=22050u*60u/(bpm*4u);
    unsigned frame=0;
    for(unsigned block=0;block<300;++block) {
        int16_t a[256]{},b[256]{};
        player.prepare(engine);other.prepare(control);
        player.renderObserved(engine,a,[&](ClockState state,unsigned pos,bool restart){observe(state,frame+pos,restart);});
        other.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));frame+=256;
    }
    bool kickOff=false;
    for(const auto& e:trace) if(e.status==0x80 && e.a==36) {assert(e.frame==gate);kickOff=true;break;}
    assert(kickOff);
    assert(player.submit(engine,"pause")==seed::Reply::Paused);
    engine.midiLocalNotesReconcile();observe(engine.midiClockState(),frame,false);
    assert(wire.count()==0 && ons==offs);
    assert(player.submit(engine,"play")==seed::Reply::Resumed);
    observe(engine.midiClockState(),frame,false);
    for(unsigned block=0;block<32;++block) {
        int16_t samples[256]{};
        player.renderObserved(engine,samples,[&](ClockState state,unsigned pos,bool restart){observe(state,frame+pos,restart);});
        frame+=256;
    }
    assert(player.submit(engine,"stop")==seed::Reply::Stopped);
    engine.midiLocalNotesReconcile();observe(engine.midiClockState(),frame,false);
    assert(wire.count()==0 && ons==offs && !leader.fault());
    // External follower never arms LocalNotes, nor do remote sine voices
    // enter Terminal trigger or this ledger.
    engine.midiFollowerMode(true);engine.midiLocalNotesSet(true);
    engine.midiFollowerFirst();
    assert(engine.midiLocalNotesDrain([](Message){assert(false);return false;}));
    engine.midiFollowerMode(false);
    const auto d=mdmaDrumNotes;
    const unsigned lanes[]={0,3,3,1,2,5,4};
    for(unsigned i=0;i<7;++i) assert(d[i]%6==lanes[i]);
    std::printf("BLE native TX: %u note-on/off pairs, %u clocks, %u rendered frames, first kick gate=%u, PCM parity.\n",ons,clockCount,frame,gate);
}

void actualTxMuteAndGate() {
    seed::Terminal engine(22050);seed::Player player;
    engine.midiLocalNotesSet(true);
    assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted);
    Keys wire;unsigned kicks=0;
    auto drain=[&] {assert(engine.midiLocalNotesDrain([&](Message m){
        if(m.status==0x90 && m.a==36 && m.b) ++kicks;
        wire.apply(m);return true;
    }));};
    drain();assert(kicks==1 && wire.held(0,36));
    assert(player.submit(engine,"kick1 mute")==seed::Reply::Updated);
    engine.midiLocalNotesReconcile();drain();
    assert(!wire.held(0,36)); // immediate release, not local output stealing
    for(unsigned i=0;i<50;++i) {
        int16_t samples[256]{};
        player.renderObserved(engine,samples,[&](ClockState,unsigned,bool){drain();});
    }
    assert(kicks==1);
    assert(player.submit(engine,"stop")==seed::Reply::Stopped);drain();assert(!wire.count());
    assert(player.submit(engine,"kick1 unmute")==seed::Reply::Updated);
    assert(player.submit(engine,"hit 1 1 gate 50")==seed::Reply::Updated);
    assert(player.submit(engine,"play")==seed::Reply::Resumed);
    drain();assert(wire.held(0,36) && kicks==2);
    const unsigned expected=(22050u*60u/(engine.status().bpm*4u))*50u/100u;
    unsigned released=0,frame=0;
    while(frame<expected+256) {
        int16_t samples[256]{};
        player.renderObserved(engine,samples,[&](ClockState,unsigned pos,bool){
            assert(engine.midiLocalNotesDrain([&](Message m){
                if(m.status==0x80 && m.a==36 && !released) released=frame+pos;
                wire.apply(m);return true;
            }));
        });frame+=256;
    }
    assert(released==expected && !wire.held(0,36));
    assert(player.submit(engine,"stop")==seed::Reply::Stopped);drain();assert(!wire.count());
    std::printf("BLE native TX: actual mute release and no retriggers, explicit 50%% kick gate=%u frames.\n",released);
}

void duePolicy() {
    using D=DuePolicy::Decision;
    RenderTimeline timeline;const uint32_t anchor=0xfffffff0u;timeline.reset(anchor);
    assert(timeline.stamp(0,22050)==anchor+24 && timeline.aligned(anchor));
    assert(!timeline.aligned(anchor-101) && !timeline.aligned(anchor+125));
    unsigned frames=0;
    for(unsigned i=0;i<1000;++i) {
        assert(timeline.stamp(0,22050)==anchor+24+uint64_t(frames)*1000/22050);
        assert(timeline.stamp(256,22050)==anchor+24+uint64_t(frames+256)*1000/22050);
        timeline.advance(256,22050);frames+=256;
    }
    DuePolicy policy;policy.begin(100,3);
    assert(policy.check(101,clock,100)==D::Wait && policy.stats.waits==1);
    // Wrap-safe future and due.
    policy.reset();policy.begin(0xfffffffeu,4);
    assert(policy.check(2,clock,0xfffffffeu)==D::Wait);
    policy.begin(2,4);assert(policy.check(2,start,2)==D::Send && policy.check(2,clock,2,true)==D::Send);
    assert(policy.sent(2,2,true,true,true,2));
    // Ordinary distinct due groups may be close; realtime groups cannot
    // burst together after an overdue poll.
    policy.begin(5,5);assert(policy.check(3,0x90,5)==D::Send);
    assert(policy.sent(3,1,false,false,false,5));
    assert(policy.check(4,0x80,5)==D::Send && policy.sent(4,1,false,false,false,5));
    policy.begin(14,2);assert(policy.check(12,clock,14)==D::Send && policy.sent(12,1,true,true,false,14));
    assert(policy.check(13,clock,14)==D::Fault && policy.stats.bunched==1);
    policy.reset();policy.begin(30,1);
    assert(policy.check(9,0x80,30)==D::Fault && policy.stats.stale==1);
    policy.reset();policy.begin(30,1);assert(policy.check(30,0x90,30)==D::Send);
    assert(!policy.sent(30,1,false,false,false,51) && policy.stats.stale==1 && policy.stats.events==1);
    policy.reset();policy.begin(10,1);assert(policy.check(10,clock,10)==D::Send);
    assert(policy.sent(10,1,true,true,false,10));
    policy.begin(17,1);assert(policy.check(16,clock,17)==D::Fault && policy.stats.bunched==1);
    assert(policy.check(9,0x90,17)==D::Fault && policy.stats.reversed==1);
    // A valid fresh Start resets spacing, so its initial F8 is legal.
    policy.reset();policy.begin(20,2);assert(policy.check(20,clock,20)==D::Send && policy.sent(20,1,true,true,false,20));
    policy.begin(21,2);assert(policy.check(21,start,21)==D::Send && policy.check(21,clock,21,true)==D::Send);
    assert(policy.sent(21,2,true,true,true,21));
    assert(policy.stats.depthMax==2 && policy.stats.groups==2 && policy.stats.packets==2 && policy.stats.events==3);
    // FA can be the final event in a full packet. It resets prior F8
    // spacing even when its matching initial F8 is in the next packet.
    policy.begin(22,2);assert(policy.check(22,start,22)==D::Send && policy.sent(22,1,true,false,true,22));
    assert(policy.check(22,clock,22)==D::Send && policy.sent(22,1,true,true,false,22));
}
void highTempoDueTrace() {
    seed::Terminal engine(22050),control(22050);seed::Player player,other;
    engine.midiLocalNotesSet(true);
    Leader leader;leader.setLink(1,engine.midiClockState());
    assert(player.submit(engine,"tempo 240; kick1 808 techno4; bass1 303 house1")==seed::Reply::Started);
    assert(other.submit(control,"tempo 240; kick1 808 techno4; bass1 303 house1")==seed::Reply::Started);
    RenderTimeline timeline;const uint32_t anchor=0xffffff00u;timeline.reset(anchor);
    std::vector<ClockEvent> trace;unsigned clockCount=0,frames=0;
    auto record=[&](ClockEvent event) {
        if(!trace.empty()) assert(int32_t(event.milliseconds-trace.back().milliseconds)>=0);
        trace.push_back(event);
        return true;
    };
    auto observe=[&](ClockState state,unsigned frame,bool restart) {
        const uint32_t due=timeline.stamp(frame,22050);
        leader.observe(state,due,restart,[&](ClockEvent event){
            if(event.status==clock) {
                const unsigned expected=(clockCount*22050u*60u+240u*24u-1)/(240u*24u);
                assert(frames+frame==expected);
                assert(event.milliseconds==uint32_t(anchor+24+uint64_t(expected)*1000/22050));
                ++clockCount;
            }
            return record(event);
        });
        assert(engine.midiLocalNotesDrain([&](Message m){return record({due,m.status,m.a,m.b});}));
    };
    observe(engine.midiClockState(),0,false);
    for(unsigned block=0;block<256;++block) {
        int16_t a[256]{},b[256]{};
        player.renderObserved(engine,a,observe);other.render(control,b);assert(!std::memcmp(a,b,sizeof a));
        timeline.advance(256,22050);frames+=256;
    }
    assert(clockCount==frames*240u*24u/(22050u*60u)+1 && !leader.fault());
    // Model bounded playback lookahead and a 2ms UI poll. Actual generated
    // event list is fed ahead of time; policy must only send when due,
    // with monotonic wrapped stamps and no two distinct realtime groups.
    DuePolicy policy;unsigned produced=0,sent=0;
    const unsigned end=uint32_t(trace.back().milliseconds-anchor)+4;
    for(unsigned elapsed=0;elapsed<=end;elapsed+=2) {
        const uint32_t wall=anchor+elapsed;
        while(produced<trace.size() && int32_t(trace[produced].milliseconds-(wall+24))<=0) ++produced;
        assert(produced-sent<=96);
        policy.begin(wall,produced-sent);
        for(unsigned budget=0;sent<produced && budget<32;) {
            const auto first=trace[sent];
            const auto d=policy.check(first.milliseconds,first.status,wall);
            if(d==DuePolicy::Decision::Wait) break;
            assert(d==DuePolicy::Decision::Send && int32_t(wall-first.milliseconds)>=0);
            Packet packet{};
            bool hasStart=false,hasClock=false,realtime=false;unsigned events=0;
            while(sent<produced && budget<32 && trace[sent].milliseconds==first.milliseconds) {
                const auto m=trace[sent];
                if(!packet.append({uint16_t(m.milliseconds&8191),m.status,m.a,m.b})) break;
                assert(policy.check(m.milliseconds,m.status,wall,hasStart)==DuePolicy::Decision::Send);
                if(m.status==start) {hasStart=true;hasClock=false;}
                else if(m.status==clock) hasClock=true;
                realtime|=hasStart||hasClock||m.status==resume||m.status==stop;
                ++sent;++budget;++events;
            }
            assert(events && policy.sent(first.milliseconds,events,realtime,hasClock,hasStart,wall));
        }
    }
    assert(sent==trace.size() && policy.stats.events==trace.size() && policy.stats.depthMax<=96 &&
           policy.stats.lateMax<=1 && !policy.stats.bunched && !policy.stats.stale && !policy.stats.reversed);
    std::printf("BLE due scheduler: %u exact 240 BPM clocks, %zu actual events, observed modeled depth %u/96, max due lateness %u ms, wrap and PCM parity.\n",
                clockCount,trace.size(),policy.stats.depthMax,policy.stats.lateMax);
}

// Offline stress of the actual local engine + shared BLE codec/scheduler.
// Render is modeled at native 256-frame block boundaries; each block's
// completed stage becomes available at its modeled start time (zero render
// duration), and radio writes complete immediately except specified stalls.
// This is deterministic queue/policy evidence, not target/ATT latency.
struct StressCase {unsigned cadence,phase,stallAt,stallLength,writeDelay;};
struct StressResult {unsigned peak=0,stagePeak=0,delivered=0,clocks=0,cleanup=0,held=0,faultAt=0;uint32_t pcm=2166136261u;DuePolicy::Stats stats{};bool fault=false;};
StressResult timingCase(StressCase cfg,uint32_t anchor) {
    constexpr unsigned rate=22050,block=256,frames=32768;
    constexpr char dense[]="tempo 240; chords c; kick1 808 techno4; bass1 303 house1; lead1 sine house1; pad1 sine house1; pad2 sine house1";
    seed::Terminal engine(rate),control(rate);seed::Player player,other;
    assert(engine.midiLocalNotesSet(true,mdmaLaneMask));
    Leader leader;leader.setLink(1,engine.midiClockState());
    assert(player.submit(engine,dense)==seed::Reply::Started && other.submit(control,dense)==seed::Reply::Started);
    RenderTimeline timeline;timeline.reset(anchor);
    StressResult result;DuePolicy policy;Keys peer,unrelated;
    unrelated.apply({0,0x90,36,90}); // another source survives the cleanup
    std::vector<ClockEvent> queue,stage;unsigned head=0,rendered=0;
    bool active=true,started=false,stopped=false;
    auto observe=[&](ClockState state,unsigned frame,bool restart) {
        const uint32_t due=timeline.stamp(frame,rate);
        auto push=[&](ClockEvent ev) {
            if(!stage.empty()) assert(int32_t(ev.milliseconds-stage.back().milliseconds)>=0);
            assert(stage.size()<96);stage.push_back(ev);return true;
        };
        leader.observe(state,due,restart,push);
        assert(engine.midiLocalNotesDrain([&](Message m){return push({due,m.status,m.a,m.b});}));
    };
    auto fail=[&](unsigned t) {
        assert(active);active=false;result.fault=true;result.faultAt=t;
        result.held=peer.count();
        // Model only the driver's best-effort scoped cleanup accepted by
        // the peer, not a promise of delivery on a lost physical link.
        for(unsigned channel:{0u,1u,3u,4u}) {
            uint8_t bytes[5]{};Batch rx{};
            const auto n=encode({uint16_t((anchor+t)&8191),uint8_t(0xb0|channel),123,0},bytes);
            assert(n && decode(bytes,n,rx) && rx.count==1);peer.apply(rx.events[0]);++result.cleanup;
        }
        uint8_t bytes[5]{};Batch rx{};
        const auto n=encode({uint16_t((anchor+t)&8191),stop,0,0},bytes);
        assert(n && decode(bytes,n,rx) && rx.count==1 && rx.events[0].status==stop);++result.cleanup;
        assert(!peer.count() && unrelated.count()==1 && unrelated.held(0,36));
        assert(engine.midiLocalNotesSet(false));
        leader.setLink(0,engine.midiClockState());stage.clear();head=queue.size();
    };
    auto flush=[&](unsigned t) {
        assert(!leader.fault());
        result.stagePeak=std::max(result.stagePeak,unsigned(stage.size()));
        if(queue.size()-head+stage.size()>96) {policy.linkFault();fail(t);return;}
        queue.insert(queue.end(),stage.begin(),stage.end());stage.clear();
        result.peak=std::max(result.peak,unsigned(queue.size()-head));
    };
    auto poll=[&](unsigned t) {
        const uint32_t wall=anchor+t;
        policy.begin(wall,unsigned(queue.size()-head));
        for(unsigned budget=0;head<queue.size() && budget<32;) {
            const auto first=queue[head];
            const auto d=policy.check(first.milliseconds,first.status,wall);
            if(d==DuePolicy::Decision::Wait) return;
            if(d==DuePolicy::Decision::Fault) {fail(t);return;}
            assert(int32_t(wall-first.milliseconds)>=0);
            Packet packet{};bool hasStart=false,hasClock=false,realtime=false;unsigned events=0;
            const unsigned begin=head;
            while(head<queue.size() && budget<32 && queue[head].milliseconds==first.milliseconds) {
                const auto m=queue[head];
                if(!packet.append({uint16_t(m.milliseconds&8191),m.status,m.a,m.b})) break;
                const auto next=policy.check(m.milliseconds,m.status,wall,hasStart);
                if(next!=DuePolicy::Decision::Send) {assert(next==DuePolicy::Decision::Fault);fail(t);return;}
                if(m.status==start) {hasStart=true;hasClock=false;}
                else if(m.status==clock) hasClock=true;
                realtime|=hasStart||hasClock||m.status==resume||m.status==stop;
                ++head;++budget;++events;
            }
            Batch decoded{};assert(events && decode(packet.bytes,packet.size,decoded) && decoded.count==events);
            for(unsigned i=0;i<events;++i) {
                const auto m=decoded.events[i];const auto ev=queue[begin+i];
                assert(m.timestamp==(ev.milliseconds&8191) && m.status==ev.status && m.a==ev.a && m.b==ev.b);
                peer.apply(m);if(m.status==clock) ++result.clocks;
            }
            result.delivered+=events;
            const uint32_t completion=wall+cfg.writeDelay;
            if(!policy.sent(first.milliseconds,events,realtime,hasClock,hasStart,completion)) {fail(t+cfg.writeDelay);return;}
            // Nonzero delay is used only for an intentionally over-limit
            // first write; a surviving asynchronous wall model is excluded.
            assert(!cfg.writeDelay);
        }
    };
    const unsigned end=frames*1000/rate+24+100;
    for(unsigned t=0;t<=end;++t) {
        if(rendered<frames && t==rendered*1000/rate) {
            int16_t a[block]{},b[block]{};
            if(active) {
                if(!started) {observe(engine.midiClockState(),0,false);started=true;}
                player.renderObserved(engine,a,observe);
                timeline.advance(block,rate);flush(t);
            } else {
                player.render(engine,a);
                assert(engine.midiLocalNotesDrain([](Message){assert(false);return false;}));
            }
            other.render(control,b);
            assert(!std::memcmp(a,b,sizeof a));
            for(auto sample:a) {result.pcm^=uint16_t(sample);result.pcm*=16777619u;}
            rendered+=block;
        }
        if(rendered==frames && !stopped && t==frames*1000/rate) {
            assert(player.submit(engine,"stop")==seed::Reply::Stopped && other.submit(control,"stop")==seed::Reply::Stopped);
            if(active) {engine.midiLocalNotesReconcile();observe(engine.midiClockState(),0,false);flush(t);}
            stopped=true;
        }
        if(active && t>=cfg.phase && (t-cfg.phase)%cfg.cadence==0 &&
           !(cfg.stallLength && t>=cfg.stallAt && t-cfg.stallAt<cfg.stallLength)) poll(t);
    }
    assert(rendered==frames && stopped && unrelated.count()==1);
    assert(result.peak<=96 && result.stagePeak<=96);
    if(active) assert(head==queue.size() && !peer.count() && !policy.stats.stale && !policy.stats.bunched &&
                      !policy.stats.reversed && result.delivered==queue.size());
    else assert(result.cleanup==5 && !peer.count() && (policy.stats.stale || policy.stats.bunched || policy.stats.linkFaults));
    result.stats=policy.stats;
    assert(result.delivered==result.stats.events && result.stats.depthMax<=result.peak);
    return result;
}
void timingStressMatrix() {
    // Poll phase 0 and half cadence, no physical sleeps. Anchor is chosen
    // to cross both the uint32 wall clock and 13-bit wire stamp mid-scene.
    uint32_t pcm=0;unsigned accept=0,fault=0,stallAccept=0,stallFault=0;
    for(unsigned cadence:{1u,2u,5u,10u,15u,20u}) {
        for(unsigned phaseIndex=0;phaseIndex<(cadence==1?1u:2u);++phaseIndex) {
            const unsigned phase=phaseIndex?cadence/2:0;
            auto r=timingCase({cadence,phase,0,0,0},0xffffff00u);
            auto plain=timingCase({cadence,phase,0,0,0},10000);
            assert(r.pcm==plain.pcm && r.delivered==plain.delivered && r.fault==plain.fault &&
                   r.faultAt==plain.faultAt && r.peak==plain.peak && r.stats.lateMax==plain.stats.lateMax &&
                   r.stats.depthMax==plain.stats.depthMax && r.stats.stale==plain.stats.stale && r.stats.bunched==plain.stats.bunched);
            if(!pcm) pcm=r.pcm;
            assert(r.pcm==pcm);
            const bool expectedFault=cadence>=15 || (cadence==10 && phase==0);
            assert(r.fault==expectedFault);
            if(!r.fault) assert(r.delivered==205 && r.clocks==143);
            else assert(r.stats.bunched==1 && !r.stats.stale);
            if(r.fault) ++fault;else ++accept;
            std::printf("BLE stress cadence=%u phase=%u stall=0: %s t=%u events=%u clocks=%u q=%u stage=%u late=%u stale=%u bunch=%u held=%u cleanup=%u pcm=%08lx\n",
                        cadence,phase,r.fault?"FAIL-CLOSED":"ACCEPT",r.faultAt,r.delivered,r.clocks,r.peak,r.stagePeak,r.stats.lateMax,
                        unsigned(r.stats.stale),unsigned(r.stats.bunched),r.held,r.cleanup,(unsigned long)r.pcm);
        }
    }
    for(unsigned delay:{2u,4u,8u,12u,25u,60u}) {
        auto r=timingCase({2,0,500,delay,0},0xffffff00u);
        assert(r.pcm==pcm);
        assert(r.fault==(delay>=8));
        if(delay>=25) assert(r.stats.stale==1 && !r.stats.bunched);
        else if(delay>=8) assert(r.stats.bunched==1 && !r.stats.stale);
        else assert(r.delivered==205 && r.clocks==143);
        if(r.fault) ++stallFault;else ++stallAccept;
        std::printf("BLE stress cadence=2 phase=0 stall=%u@500: %s t=%u events=%u q=%u late=%u stale=%u bunch=%u held=%u cleanup=%u pcm=%08lx\n",
                    delay,r.fault?"FAIL-CLOSED":"ACCEPT",r.faultAt,r.delivered,r.peak,r.stats.lateMax,
                    unsigned(r.stats.stale),unsigned(r.stats.bunched),r.held,r.cleanup,(unsigned long)r.pcm);
    }
    auto slow=timingCase({2,0,0,0,21},0xffffff00u);
    assert(slow.pcm==pcm && slow.fault && slow.stats.stale && slow.delivered && slow.cleanup==5);
    std::printf("BLE stress first write completion +21ms: FAIL-CLOSED t=%u delivered=%u q=%u late=%u stale=%u cleanup=%u pcm=%08lx\n",
                slow.faultAt,slow.delivered,slow.peak,slow.stats.lateMax,unsigned(slow.stats.stale),slow.cleanup,(unsigned long)slow.pcm);
    assert(pcm==0x63726d91u && accept==6 && fault==5 && stallAccept==2 && stallFault==4);
}

void rxDiagnostics() {
    RxDiagnostics d;
    d.depth(2);d.depth(8);d.depth(0);
    d.packet(9,2);d.packet(20,9);
    assert(d.stats.packets==2 && d.stats.bytes==29 && d.stats.depth.last==0 && d.stats.depth.max==8 &&
           d.stats.age.min==2 && d.stats.age.max==9);
    auto tick=[&](unsigned stamp,uint32_t arrival,bool accepted=true) {
        d.message({uint16_t(stamp),clock,0,0},arrival,accepted);
    };
    d.message({8189,start,0,0},0xffffffefu,false);
    tick(8190,0xfffffff0u);tick(2,0xfffffff4u); // exact 13-bit and 32-bit wrap
    tick(22,0xfffffff4u); // two F8 in same received packet: arrival spacing zero
    tick(42,10u);tick(42,11u); // duplicate sender timestamp counted gap
    tick(242,12u); // wire gap
    tick(262,2000u); // arrival gap despite normal wire interval
    d.message({264,stop,0,0},2010,false);
    tick(300,2020,false);tick(320,2045,false);
    assert(d.stats.clocks==9 && d.stats.accepted==7 && d.stats.ignored==2 && d.stats.starts==1 && d.stats.stops==1);
    assert(d.stats.wire.count==5 && d.stats.wire.min==4 && d.stats.wire.max==20 && d.stats.wireGaps==2);
    assert(d.stats.arrival.count==6 && d.stats.arrival.min==0 && d.stats.arrival.max==25 && d.stats.arrivalGaps==1);
    assert(d.stats.deviation.count==4 && d.stats.deviation.max==20 && d.stats.deviation.last==5);
    d.timeout();tick(340,2065,false); // new segment: no stale comparison
    assert(d.stats.deviation.count==4 && d.stats.timeouts==1 && d.stats.ignored==3);
    d.message({341,resume,0,0},2066,false);assert(d.stats.continues==1);
    RemoteNotes notes;notes.reset(true);
    auto note=[&](Message m) {const unsigned prev=notes.dropped();notes.apply(m,22050);d.message(m,2070,false,notes.dropped()-prev);};
    for(unsigned i=0;i<9;++i) note({0,0x90,uint8_t(60+i),100});
    note({0,0x90,68,100}); // duplicate drop is not re-counted
    note({0,0x90,60,0});note({0,0x80,61,0});note({0,0xb1,123,0}); // unrelated channel
    assert(d.stats.noteOn==10 && d.stats.noteOff==2 && d.stats.cc123==1 && d.stats.drops==1 && notes.keys()==7);
    d.localStop();d.panic(notes.keys(),notes.voices());notes.reset(false);
    assert(d.stats.localStops==1 && d.stats.panics==1 && d.stats.clearedKeys==7 && d.stats.clearedVoices==8);
    d.lost(RxFault::Malformed);d.lost(RxFault::Overflow);d.lost(RxFault::Stale);d.lost(RxFault::Loss);d.lost(RxFault::Other);
    assert(d.stats.losses==5 && d.stats.malformed==1 && d.stats.overflow==1 && d.stats.stale==1 && d.stats.otherFaults==1);
    d.stats.messages=d.stats.clocks=d.stats.accepted=UINT32_MAX;d.stats.bytes=UINT32_MAX-1;
    d.packet(64,100000);tick(0,0);
    assert(d.stats.messages==UINT32_MAX && d.stats.clocks==UINT32_MAX && d.stats.accepted==UINT32_MAX &&
           d.stats.bytes==UINT32_MAX && d.stats.age.max==65535);
    d.stats.depth.count=UINT32_MAX;d.depth(9);assert(d.stats.depth.count==UINT32_MAX && d.stats.depth.max==9);
    d.reset();assert(d.stats.messages==0 && d.stats.wire.count==0 && d.stats.losses==0);
    std::puts("BLE RX diagnostics: wire vs arrival/owner age, batched zero arrival, wraps/gaps, accepted/ignored clock, source note/panic/fault counts and saturation.");
}

void peerRoster() {
    using R=PeerRoster;
    assert(R::validName("MDMA-1234") && R::validName("MDMA-aBcD"));
    const char* invalidNames[]={nullptr,"","MDMA-","MDMA-123","MDMA-12345","MDMA-12G4","mdma-1234","MDMA-12 4","LittleSeed"};
    for(const char* bad:invalidNames) assert(!R::validName(bad));
    R roster;
    assert(!roster.add("MDMA-12G4",-10) && !roster.count() && !roster.total());
    assert(roster.add("MDMA-0001",-70));
    assert(roster.add("MDMA-0002",-20,false));
    assert(roster.add("MDMA-0001",-35)); // same name observed on another address
    assert(roster.add("MDMA-0003",-55));
    assert(roster.add("MDMA-0002",-58)); // previously unknown RSSI gets real observation
    assert(roster.add("MDMA-0004",-77));
    assert(roster.add("MDMA-0005",-44));
    assert(roster.add("MDMA-0006",-40));
    assert(roster.add("MDMA-0007",-60));
    assert(roster.add("MDMA-0008",0,false));
    assert(roster.count()==8 && roster.total()==10 && !roster.truncated());
    assert(roster.add("MDMA-0009",-10)); // strongest omitted still not auto-selected
    assert(roster.count()==8 && roster.total()==11 && roster.truncated());
    assert(roster.add("MDMA-0005",-20));
    roster.sort();
    assert(!std::strcmp(roster.peer(1)->name,"MDMA-0005") && roster.peer(1)->candidates==2 && roster.peer(1)->rssi==-20);
    assert(!std::strcmp(roster.peer(2)->name,"MDMA-0001") && roster.peer(2)->candidates==2);
    assert(!std::strcmp(roster.peer(8)->name,"MDMA-0008") && roster.peer(8)->rssi==R::unknownRssi);
    assert(!roster.peer(0) && !roster.peer(9));
    // Fresh exact-name matcher independent of bounded roster and RSSI.
    R::Exact missing("MDMA-0009");assert(!missing.consider("MDMA-0001") && !missing.unique());
    assert(missing.consider("MDMA-0009") && missing.unique()); // even omitted from cached list
    assert(!missing.consider("MDMA-0009") && !missing.unique() && missing.matches()==2);
    R::Exact exact("MDMA-aBcD");
    assert(!exact.consider("MDMA-ABCD") && exact.consider("MDMA-aBcD") && exact.unique());
    R::Exact invalid("MDMA-12G4");assert(!invalid.consider("MDMA-12G4") && !invalid.unique());
    roster.clear();assert(!roster.count() && !roster.total() && !roster.truncated() && !roster.peer(1));
    for(unsigned i=0;i<66000;++i) assert(roster.add("MDMA-FFFF",-40));
    assert(roster.count()==1 && roster.peer(1)->candidates==UINT16_MAX && roster.total()==UINT16_MAX);
    std::puts("BLE peers: exact case-sensitive MDMA name, duplicate refusal independent of cache/RSSI, bounded 8 names, advisory unknown signal and saturation.");
}

void txLaneAllowlist() {
    uint16_t lanes=0;
    assert(parseMdmaLanes("1245",lanes) && lanes==mdmaLaneMask);
    assert(parseMdmaLanes("42",lanes) && lanes==((1u<<1)|(1u<<3)));
    char formatted[5]{};formatMdmaLanes(lanes,formatted);assert(!std::strcmp(formatted,"24"));
    const auto old=lanes;
    const char* invalid[]={nullptr,"","0","3","6","9","11","12455","1 2","42x","-1"};
    for(const char* text:invalid) assert(!parseMdmaLanes(text,lanes) && lanes==old);
    assert(!validMdmaLanes(0) && !validMdmaLanes(1u<<2) && !validMdmaLanes(0xffff));
    LocalNotes<2> tx;
    assert(tx.set(true,1u<<3));
    const uint8_t note=60;unsigned messages=0;
    tx.trigger(0,0,&note,1,100,4); // excluded drum lane
    assert(tx.drain([&](Message){++messages;return true;}) && messages==0);
    tx.trigger(1,3,&note,1,100,4);
    assert(tx.drain([&](Message m){assert(m.status==0x93 && m.a==60);++messages;return true;}));
    assert(!tx.set(true,1u<<0)); // active mask immutable
    for(unsigned i=0;i<4;++i) tx.advance([](unsigned){return true;});
    assert(tx.drain([&](Message m){assert(m.status==0x83 && m.a==60);++messages;return true;}) && messages==2);
    assert(tx.set(false) && tx.set(true,1u<<0));
    tx.trigger(0,3,&note,1,100,4);assert(tx.drain([&](Message){assert(false);return false;}));
    // Actual D1 contains MDMA drum and lead roles. Filter at native trigger,
    // not at transport sink, and preserve actual local rendered PCM.
    for(unsigned channel:{0u,3u}) {
        seed::Terminal engine(22050),control(22050);seed::Player player,other;
        assert(!engine.midiLocalNotesSet(true,0));
        assert(engine.midiLocalNotesSet(true,1u<<channel));
        assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted && other.submit(control,"study D1")==seed::Reply::PresetStarted);
        Keys wire;unsigned ons=0,offs=0;
        auto drain=[&] {
            assert(engine.midiLocalNotesDrain([&](Message m) {
                assert((m.status&15)==channel);
                if((m.status&0xf0)==0x90) {assert(m.b && !wire.held(channel,m.a));++ons;}
                else {assert((m.status&0xf0)==0x80 && wire.held(channel,m.a));++offs;}
                wire.apply(m);return true;
            }));
        };
        drain();assert(ons>0);
        assert(!engine.midiLocalNotesSet(true,1u<<(channel==0?3:0)));
        for(unsigned block=0;block<128;++block) {
            int16_t a[256]{},b[256]{};
            player.renderObserved(engine,a,[&](ClockState,unsigned,bool){drain();});
            other.render(control,b);assert(!std::memcmp(a,b,sizeof a));
        }
        assert(player.submit(engine,"stop")==seed::Reply::Stopped);drain();
        assert(ons==offs && !wire.count() && ons>5);
        std::printf("BLE TX lane %u only: %u balanced pairs, 32768 local PCM samples identical.\n",channel+1,ons);
    }
}

void leaderCollision() {
    using C=PeerClockConflict;
    LeaderCollision guard;
    auto event=[&](uint8_t status,unsigned timestamp,uint32_t arrival,bool wire=true) {
        return guard.observe({uint16_t(timestamp),status,0,0},arrival,wire);
    };
    assert(event(start,0,0)==C::Start && event(stop,1,1)==C::Start); // latched
    guard.reset();assert(event(resume,0,0)==C::Continue);
    guard.reset();assert(event(stop,0,0)==C::None);
    assert(event(clock,100,10)==C::None);
    assert(event(clock,100,20)==C::None); // duplicate timestamp, no evidence
    assert(event(clock,120,30)==C::None);
    assert(event(stop,121,31)==C::None); // transport cleanup clears candidate
    assert(event(clock,140,40)==C::None && event(clock,160,60)==C::None);
    assert(event(clock,180,200)==C::None); // stale spacing restarts candidate
    assert(event(clock,200,220)==C::None && event(clock,220,240)==C::Clocks);
    guard.reset();
    assert(event(clock,8190,0xfffffff0u)==C::None);
    assert(event(clock,18,0xfffffff0u)==C::None);
    assert(event(clock,38,0xfffffff0u)==C::None); // one batched callback only, no conflict
    assert(event(clock,58,4u)==C::Clocks); // second distinct arrival across wrap
    guard.reset();
    assert(event(clock,1,10)==C::None && event(clock,2,20)==C::None); // implausible wire interval
    assert(event(clock,22,40)==C::None && event(clock,42,60)==C::Clocks);
    guard.reset();
    assert(event(clock,0,10,false)==C::None && event(clock,0,10,false)==C::None);
    assert(event(clock,0,30,false)==C::None && event(clock,0,50,false)==C::Clocks); // USB arrival only
    guard.reset();
    // Stale/malformed packets never reach the guard, and do not count
    // toward corroboration; the link owner separately faults these.
    const uint8_t bad[]={0x80,0x80,0xfa,0x80};Batch batch{};
    assert(!decode(bad,sizeof bad,batch));
    auto fresh=[&](Message m,uint32_t arrival,uint32_t now) {
        return int32_t(now-arrival)>100?C::None:guard.observe(m,arrival);
    };
    assert(fresh({0,start,0,0},10,111)==C::None);
    assert(fresh({0,clock,0,0},120,120)==C::None);
    assert(fresh({20,clock,0,0},140,140)==C::None);
    assert(fresh({40,clock,0,0},160,160)==C::Clocks);
    RxDiagnostics report;report.conflict(C::Clocks);report.lost(RxFault::Conflict);
    assert(report.stats.conflicts==1 && report.stats.losses==1 && report.stats.lastConflict==C::Clocks);
    report.stats.conflicts=UINT32_MAX;report.lost(RxFault::Conflict);assert(report.stats.conflicts==UINT32_MAX);
}
void collisionIsolation() {
    seed::Terminal engine(22050),control(22050);seed::Player local,other;
    engine.midiLocalNotesSet(true);
    assert(local.submit(engine,"study D1")==seed::Reply::PresetStarted && other.submit(control,"study D1")==seed::Reply::PresetStarted);
    RemoteNotes notes;notes.reset(true);notes.apply({0,0x90,60,100},22050);
    assert(notes.keys()==1 && notes.voices()==1);
    unsigned noteOns=0;
    assert(engine.midiLocalNotesDrain([&](Message m){if((m.status&0xf0)==0x90 && m.b) ++noteOns;return true;}));
    assert(noteOns>0);
    int16_t a[256]{},b[256]{};
    local.render(engine,a);other.render(control,b);assert(!std::memcmp(a,b,sizeof a));
    LeaderCollision guard;
    assert(guard.observe({0,start,0,0},10)==PeerClockConflict::Start);
    // Same source-local teardown used by the native link owner: disable
    // local MIDI emission and clear remote monitor, not Terminal transport.
    engine.midiLocalNotesSet(false);notes.reset(false);
    assert(engine.status().running && !notes.keys() && !notes.voices());
    for(unsigned i=0;i<64;++i) {
        local.render(engine,a);other.render(control,b);notes.mix(a,22050);
        assert(!std::memcmp(a,b,sizeof a));
        assert(engine.midiLocalNotesDrain([](Message){assert(false);return false;}));
    }
    guard.reset();assert(guard.observe({0,clock,0,0},100)==PeerClockConflict::None);
    std::puts("BLE leader collision: immediate fresh FA/FB, corroborated F8 only, wrap/duplicate/gap and source-local cleanup without local PCM change.");
}

void liveMonitorOwnership() {
    RemoteNotes notes;notes.reset(true);MonitorOwner owner;owner.bind(7);
    notes.apply({0,0x90,60,100},22050);notes.apply({0,0x91,60,90},22050);
    assert(notes.keys()==2 && notes.voices()==2 && notes.audible());
    assert(!owner.apply({6,1,false},notes) && !owner.apply({7,0,false},notes));
    assert(notes.keys()==2 && notes.voices()==2 && owner.ack()==0);
    assert(owner.apply({7,10,false},notes));
    assert(!notes.audible() && notes.keys()==2 && notes.voices()==0 && owner.ack()==10);
    assert(!owner.apply({7,10,true},notes) && !owner.apply({7,9,true},notes));
    notes.apply({0,0x90,64,100},22050); // received while muted, still tracked
    assert(notes.keys()==3 && notes.voices()==0);
    assert(owner.apply({7,11,true},notes) && notes.audible() && notes.keys()==3 && notes.voices()==0);
    notes.apply({0,0x90,60,100},22050); // duplicate held, never revoiced
    notes.apply({0,0x91,60,90},22050);
    assert(notes.voices()==0 && notes.keys()==3);
    notes.apply({0,0x80,60,0},22050);notes.apply({0,0x90,60,100},22050);
    assert(notes.keys()==3 && notes.voices()==1);
    notes.apply({0,0xb1,123,0},22050);assert(notes.keys()==2 && notes.held(0,60));
    assert(owner.apply({7,12,false},notes) && notes.keys()==2 && notes.voices()==0);
    owner.bind(8);notes.reset(false); // link loss
    assert(!owner.apply({7,13,true},notes) && !notes.audible() && !notes.keys());
    assert(owner.apply({8,0xfffffffeu,true},notes) && owner.apply({8,0xffffffffu,false},notes));
    assert(owner.apply({8,1,true},notes) && !owner.apply({8,0xffffffffu,false},notes));
    assert(notes.audible() && owner.ack()==1);
    RxDiagnostics diagnostics;
    diagnostics.message({0,clock,0,0},0,true);
    diagnostics.monitorChange(3);
    diagnostics.message({20,clock,0,0},20,true);
    assert(diagnostics.stats.monitorChanges==1 && diagnostics.stats.monitorMutedVoices==3 &&
           diagnostics.stats.wire.count==1 && diagnostics.stats.wire.last==20 && !diagnostics.stats.panics);
}
void actualLiveMonitorClock() {
    seed::Terminal engine(22050),control(22050);seed::Player player,other;
    Leader aClock,bClock;aClock.setLink(1,engine.midiClockState());bClock.setLink(1,control.midiClockState());
    assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted && other.submit(control,"study D1")==seed::Reply::PresetStarted);
    std::vector<ClockEvent> aEvents,bEvents;
    auto aEmit=[&](ClockEvent e){aEvents.push_back(e);return true;};
    auto bEmit=[&](ClockEvent e){bEvents.push_back(e);return true;};
    aClock.observe(engine.midiClockState(),0,true,aEmit);bClock.observe(control.midiClockState(),0,true,bEmit);
    RemoteNotes notes;notes.reset(true);MonitorOwner owner;owner.bind(1);
    notes.apply({0,0x90,69,127},22050);
    unsigned frame=0;
    for(unsigned block=0;block<120;++block) {
        if(block==16) assert(owner.apply({1,1,false},notes) && notes.keys()==1 && notes.voices()==0);
        if(block==32) {
            assert(owner.apply({1,2,true},notes) && notes.keys()==1 && notes.voices()==0);
            notes.apply({0,0x90,69,127},22050);assert(notes.voices()==0);
        }
        if(block==48) {
            notes.apply({0,0x80,69,0},22050);notes.apply({0,0x90,69,127},22050);assert(notes.voices()==1);
        }
        if(block==64) assert(owner.apply({1,3,false},notes) && notes.keys()==1 && notes.voices()==0);
        if(block==80) assert(!owner.apply({99,4,true},notes) && !notes.audible());
        int16_t a[256]{},b[256]{};
        player.renderObserved(engine,a,[&](ClockState state,unsigned pos,bool restart){aClock.observe(state,frame+pos,restart,aEmit);});
        other.renderObserved(control,b,[&](ClockState state,unsigned pos,bool restart){bClock.observe(state,frame+pos,restart,bEmit);});
        assert(!std::memcmp(a,b,sizeof a));
        notes.mix(a,22050);
        if(block<16 || (block>=48 && block<64)) assert(std::memcmp(a,b,sizeof a)!=0);
        else assert(!std::memcmp(a,b,sizeof a));
        frame+=256;
    }
    assert(!aClock.fault() && !bClock.fault() && aEvents.size()==bEvents.size() && aEvents.size()>70);
    for(unsigned i=0;i<aEvents.size();++i) assert(aEvents[i].status==bEvents[i].status && aEvents[i].milliseconds==bEvents[i].milliseconds);
    assert(notes.keys()==1 && !notes.voices());
    std::printf("BLE live monitor: %u generated local samples, %zu identical clock events across mute/re-enable/no held retrigger.\n",frame,aEvents.size());
}

}

static void followerCadence() {
    char label[4];formatFollowerBpm(0,label);assert(!std::strcmp(label,"--"));
    formatFollowerBpm(40,label);assert(!std::strcmp(label,"40"));
    formatFollowerBpm(240,label);assert(!std::strcmp(label,"240"));
    for(bool wire:{true,false}) for(unsigned initial:{140u,40u,240u}) {
        seed::Terminal source(22050),sink(22050);seed::Player sourcePlayer,sinkPlayer;
        Follower follower;Leader leader;leader.setLink(1,source.midiClockState());
        assert(sinkPlayer.submit(sink,"study D1")==seed::Reply::PresetStarted);
        follower.connect(sink);
        char command[90];std::snprintf(command,sizeof command,"tempo %u; kick1 808 techno4; bass1 303 house1",initial);
        assert(sourcePlayer.submit(source,command)==seed::Reply::Started);
        constexpr uint32_t anchor=0xfffffef0u;
        unsigned clocks=0,accepted=0,wrong=0,changed=0;bool unknown=false,recovered=false,slow=false;
        auto observe=[&](ClockState state,unsigned frame,bool restart){
            const uint32_t now=anchor+uint64_t(frame)*1000u/22050u;
            leader.observe(state,now,restart,[&](ClockEvent e){
                if(e.status==clock && ++clocks==101 && initial==140)return true; // one original pulse omitted
                Message m{uint16_t(now&8191u),e.status,e.a,e.b};
                if(wire){Packet packet;assert(packet.append(m));Batch b{};assert(decode(packet.bytes,packet.size,b)&&b.count==1);m=b.events[0];}
                else{seed::usb_midi::Packet p{};seed::usb_midi::Message d{};assert(seed::usb_midi::encode({m.status,m.a,m.b},p)&&seed::usb_midi::decode(p,d));m={0,d.status,d.data1,d.data2};}
                follower.receive(m,now,sink,wire);
                if(m.status==clock){
                    ++accepted;assert(sink.midiClockState().tick==accepted-1);
                    unsigned estimate=follower.estimatedBpm();
                    if(initial==140&&clocks>101&&!changed){
                        if(!estimate)unknown=true;
                        if(unknown&&estimate==140)recovered=true;
                        if(estimate&&estimate!=140)++wrong;
                    }
                    if(changed&&estimate==40)slow=true;
                }
                return true;
            });
        };
        observe(source.midiClockState(),0,false);
        for(unsigned frame=0;frame<22050u*(initial==140?14u:8u);frame++){
            if(initial==140&&frame==22050u*5)sourcePlayer.submit(source,"tempo 40");
            int16_t pcm[1]{};sourcePlayer.prepare(source);
            sourcePlayer.renderObserved(source,pcm,[&](ClockState state,unsigned pos,bool restart){observe(state,frame+pos,restart);});
            if(initial==140&&!changed&&source.status().bpm==40)changed=frame;
            if((frame&1u)==0){int16_t remote[1]{};sinkPlayer.render(sink,remote);}
        }
        assert(!leader.fault());
        if(initial==140)assert(changed&&slow&&clocks==accepted+1&&!wrong&&unknown&&recovered);
        else assert(clocks==accepted&&follower.estimatedBpm()+1>=initial&&follower.estimatedBpm()<=initial+1);
        printf("Cadence %s %u BPM: %u source/%u accepted pulses, wrong=%u unknown=%u recovered=%u slow=%u estimate=%u\n",wire?"BLE":"USB",initial,clocks,accepted,wrong,unknown,recovered,slow,follower.estimatedBpm());
    }
}
int main(){packets();leaderBehavior();actualEngine();actualFollower();followerCadence();followerRxMatrix();packetIdentityLimits();isolatedNotes();localNoteOwnership();actualLocalTx();actualTxMuteAndGate();duePolicy();highTempoDueTrace();timingStressMatrix();rxDiagnostics();peerRoster();txLaneAllowlist();leaderCollision();collisionIsolation();liveMonitorOwnership();actualLiveMonitorClock();}
