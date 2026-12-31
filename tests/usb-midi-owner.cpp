// SPDX-License-Identifier: MIT
#include "../firmware/src/usb_midi_controller.h"
#include "../firmware/src/library.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <deque>
#include <vector>

namespace seed::usb_midi {
namespace {
bool mounted=false,writable=true;
std::deque<Packet> incoming;
std::vector<Packet> outgoing;
std::vector<uint32_t> writeTimes;
uint32_t fakeWriteTime=0;
DevicePort port;
DeviceTransport transport(port);
}
bool DevicePort::ready() const {return mounted;}
bool DevicePort::read(Packet& out) {
    if(incoming.empty()) return false;
    out=incoming.front();incoming.pop_front();return true;
}
bool DevicePort::write(Packet& out) {
    if(!writable) return false;
    outgoing.push_back(out);writeTimes.push_back(fakeWriteTime);return true;
}
DeviceTransport& device() {return transport;}
}

namespace {
using namespace seed;
using namespace seed::usb_midi;
using ClockState=ble_midi::ClockState;

void actualEngine() {
    Terminal actual(22050),control(22050);
    Player player,other;
    Owner owner(22050);
    constexpr uint32_t anchor=100;
    owner.beginBlock({1,ClockRole::Local},actual,player,anchor);
    assert(player.submit(actual,"study D1")==Reply::PresetStarted);
    assert(other.submit(control,"study D1")==Reply::PresetStarted);
    owner.observe(actual.midiClockState(),0,true);
    std::vector<TimedOutput> events;
    auto emit=[&](TimedOutput event){events.push_back(event);return true;};
    unsigned base=0;
    const unsigned bpm=actual.status().bpm;
    for(unsigned i=0;i<300;++i) {
        if(i) owner.beginBlock({1,ClockRole::Local},actual,player,anchor+base/22);
        int16_t a[256]{},b[256]{};
        player.prepare(actual);other.prepare(control);
        player.renderObserved(actual,a,[&](ClockState state,unsigned frame,bool restart){owner.observe(state,frame,restart);});
        other.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));base+=256;
        assert(owner.finishBlock(256,true,actual,player,emit));
    }
    assert(!owner.fault() && events.front().message.status==0xFA);
    unsigned tick=0;
    for(const auto& event:events) {
        assert(event.epoch==1);
        if(event.message.status!=0xF8) continue;
        const uint32_t frame=(tick*22050ull*60u+bpm*24u-1)/(bpm*24u);
        assert(event.due==anchor+Owner::leadMilliseconds+frame*1000u/22050u);
        ++tick;
    }
    assert(tick==base*bpm*24u/(22050u*60u)+1);
    assert(tick>100);
    owner.beginBlock({1,ClockRole::Local},actual,player,anchor+base/22);
    events.clear();
    assert(player.submit(actual,"pause")==Reply::Paused);
    owner.observe(actual.midiClockState(),0,false);
    assert(player.submit(actual,"play")==Reply::Resumed);
    owner.observe(actual.midiClockState(),0,false);
    assert(player.submit(actual,"stop")==Reply::Stopped);
    owner.observe(actual.midiClockState(),0,false);
    assert(owner.finishBlock(256,true,actual,player,emit));
    assert(events.size()==3 && events[0].message.status==0xFC && events[1].message.status==0xFB && events[2].message.status==0xFC);
    std::printf("USB owner: %u real sequencer clock boundaries, %u exact PCM frames at %u BPM.\n",tick,base,bpm);
}
void model() {
    Owner owner(22050);
    Terminal engine(22050);Player player;
    const auto begin=[&](Link link,uint32_t now){owner.beginBlock(link,engine,player,now);};
    const auto receive=[&](seed::usb_midi::Input input,uint32_t now){owner.receive({input,now},engine,player,now);};
    begin({2,ClockRole::None},0);
    receive({Source::Usb,2,{0x90,60,100}},0);
    receive({Source::Usb,1,{0x90,61,100}},0);
    assert(owner.status().keys==1 && owner.held(0,60));
    receive({Source::Usb,2,{0x91,60,100}},0);
    receive({Source::Usb,2,{0xB0,123,0}},0);
    assert(owner.held(1,60) && owner.status().keys==1);
    receive({Source::Usb,2,{0x91,60,0}},0);
    assert(owner.status().keys==0);
    receive({Source::Usb,2,{0x91,65,90}},0);
    begin({},0);
    assert(!owner.active() && !owner.status().keys);
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    begin({3,ClockRole::Local},100);
    owner.observe({11,true,false},0,false);
    auto fail=[](TimedOutput){assert(false);return false;};
    assert(owner.finishBlock(256,true,engine,player,fail)); // mid-song arm waits
    assert(player.submit(engine,"stop")==Reply::Stopped);
    begin({3,ClockRole::Local},120);
    owner.observe({0,true,false},0,true);
    receive({Source::Usb,3,{0x90,60,100}},120);
    assert(!owner.finishBlock(256,true,engine,player,[](TimedOutput){return false;}));
    assert(owner.fault() && !owner.active() && !owner.held(0,60));
    begin({3,ClockRole::Local},130);
    assert(!owner.active()); // no same-epoch rearm
    begin({4,ClockRole::Local},140);
    assert(owner.active() && !owner.fault());
    assert(!owner.finishBlock(256,false,engine,player,fail)); // speaker rejected block
    assert(owner.fault());
    begin({5,ClockRole::Local},150);
    owner.observe({0,true,false},0,true);
    for(unsigned tick=1;tick<=Owner::stageCapacity;++tick)
        owner.observe({tick,true,false},tick,false);
    assert(owner.fault() && !owner.finishBlock(256,true,engine,player,fail)); // stage full
    // The shared leader timeline also rejects a render/speaker stall before
    // it produces queued output with timestamps far away from actual wall time.
    begin({6,ClockRole::Local},200);
    begin({6,ClockRole::Local},400);
    assert(owner.fault() && !owner.active());
}
void controllerEntry() {
    Controller controller(22050);
    Terminal engine(22050);Player player;
    const auto begin=[&](uint32_t now){controller.ownerBegin(engine,player,now);};
    const auto local=[&](const char* text){controller.ownerLocal(engine,player,player.submit(engine,text));};
    const auto render=[&] {
        int16_t block[256]{};player.prepare(engine);
        if(controller.ownerLeading())
            player.renderObserved(engine,block,[&](ClockState state,unsigned frame,bool restart){controller.observe(state,frame,restart);controller.collectLocal(engine,frame);});
        else player.render(engine,block);
        controller.mixRemote(block);controller.ownerFinish(256,true,engine,player);
    };
    assert(controller.begin());
    assert(!controller.command("play")); // ordinary command remains untouched
    assert(!std::strcmp(controller.command("usb arm leader"),"USB MIDI not ready"));
    mounted=true;
    incoming.push_back({9,0x90,60,100});controller.service(0);
    assert(outgoing.empty() && incoming.empty());
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    incoming.push_back({9,0x90,62,100});
    incoming.push_back({0xF,0xFA,0,0});
    controller.service(1);begin(1);
    assert(std::strstr(controller.command("usb status"),"keys 1"));
    render();controller.service(25);
    assert(outgoing.empty()); // monitor not a leader; incoming never echoes
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    begin(26);controller.service(26);
    assert(std::strstr(controller.command("usb status"),"off"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    begin(100);local("study D1");render();
    controller.service(123);assert(outgoing.empty());
    controller.service(124);
    assert(outgoing.size()==2 && outgoing[0].status==0xFA && outgoing[1].status==0xF8);
    begin(135);render();
    controller.service(142);assert(outgoing.size()==3 && outgoing.back().status==0xF8);
    incoming.push_back({9,0x90,63,90});controller.service(143);
    begin(143);
    assert(std::strstr(controller.command("usb status"),"keys 1"));
    mounted=false;controller.service(144);begin(144);
    assert(!controller.ownerActive() && std::strstr(controller.command("usb status"),"unmounted"));
    const unsigned before=outgoing.size();
    mounted=true;controller.service(145);assert(outgoing.size()==before);
    // Queue overload, no auto-rearm and no playback mutation or echo.
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    for(unsigned i=0;i<24;++i) incoming.push_back({9,0x90,uint8_t(i),100});
    controller.service(146);controller.service(147);controller.service(148);
    begin(148);
    assert(!controller.ownerActive() && std::strstr(controller.command("usb status"),"fault"));
    assert(outgoing.size()==before);
    controller.service(149);local("stop");
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    begin(200);local("play");render();
    controller.service(300); // stale scheduled output, do not replay burst
    assert(outgoing.size()==before && std::strstr(controller.command("usb status"),"fault"));
    begin(300);assert(!controller.ownerActive());
    controller.service(301);local("stop");
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    begin(400);local("play");render();
    controller.service(424);
    assert(outgoing.size()==before+2 && outgoing.back().status==0xF8);
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    assert(outgoing.size()==before+3 && outgoing.back().status==0xFC);
    controller.command("usb off");assert(outgoing.size()==before+3);
    begin(425);assert(!controller.ownerActive());
    controller.service(426);local("stop");
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    begin(500);local("play");render();
    controller.service(524);
    assert(outgoing.size()==before+5);
    writable=false;
    assert(!std::strcmp(controller.command("usb off"),"USB off; peer stop unconfirmed"));
    assert(outgoing.size()==before+5);
    writable=true;begin(525);assert(!controller.ownerActive());
}

void actualUsbFollower() {
    Controller controller(22050);Terminal engine(22050);Player player;
    assert(controller.begin());
    controller.service(0); // mounted from previous test, drain first
    const auto before=outgoing.size();
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    assert(!std::strcmp(controller.command("usb arm follower"),"USB follower: await Start"));
    controller.ownerBegin(engine,player,1);
    assert(engine.midiFollowing() && !engine.midiClockState().active);
    const auto incomingAt=[&](uint8_t status,uint32_t ms) {
        incoming.push_back({0xF,status,0,0});controller.service(ms);
        controller.ownerBegin(engine,player,ms);
    };
    const auto render=[&] {
        int16_t block[256]{};player.render(engine,block);controller.mixRemote(block);
        controller.ownerFinish(256,true,engine,player);
        return engine.midiClockState().tick;
    };
    incomingAt(0xF8,10);assert(render()==0 && !engine.status().running);
    incomingAt(0xFA,11);assert(render()==0 && !engine.status().running);
    incomingAt(0xF8,20);assert(render()==0 && engine.status().hits==1);
    assert(std::strstr(controller.command("usb status"),"-- BPM"));
    for(unsigned i=1;i<=120;++i) {
        incomingAt(0xF8,20+i*20);
        for(unsigned j=0;j<5;++j) assert(render()==i);
    }
    assert(engine.status().bpm==125 && std::strstr(controller.command("usb status"),"125 BPM"));
    assert(!std::strcmp(controller.command("usb diag rx clock"),"F8122 A121 I1 FA1 FB0 FC0"));
    assert(!std::strcmp(controller.command("usb diag rx jitter"),"USB no wire A20-20 N120"));
    assert(std::strstr(controller.command("usb diag rx"),"P123 M123"));
    incomingAt(0xFC,2421);assert(render()==120 && !engine.midiClockState().active);
    incomingAt(0xF8,2440);assert(render()==120);
    incomingAt(0xFB,2441);assert(render()==120);
    incomingAt(0xF8,2460);assert(render()==121);
    controller.ownerBegin(engine,player,2960);assert(render()==0 && !engine.midiClockState().active);
    incomingAt(0xF8,2980);assert(render()==0 && !engine.midiClockState().active);
    incomingAt(0xFA,2999);incomingAt(0xF8,3000);assert(engine.midiClockState().active);
    controller.ownerLocal(engine,player,player.submit(engine,"stop"));
    incomingAt(0xF8,3020);assert(!engine.midiClockState().active && render()==0);
    assert(std::strstr(controller.command("usb diag rx state"),"Tout1 Loss0 Loc1"));
    // Two clock packets in one USB poll imply unknowable arrival spacing; fail closed.
    incoming.push_back({0xF,0xF8,0,0});incoming.push_back({0xF,0xF8,0,0});
    controller.service(3040);controller.ownerBegin(engine,player,3040);
    assert(!engine.midiFollowing() && !controller.ownerActive());
    assert(outgoing.size()==before && std::strstr(controller.command("usb status"),"fault"));
    controller.service(3041);
    assert(!std::strcmp(controller.command("usb arm follower"),"USB follower: await Start"));
    controller.ownerBegin(engine,player,3100);
    incomingAt(0xFA,3101);incomingAt(0xF8,3102);
    // Even clocks with plausible distinct UI arrival times are rejected if
    // more than two have accumulated before one actual audio-owner block.
    for(unsigned ms:{3120u,3140u,3160u}) {
        incoming.push_back({0xF,0xF8,0,0});controller.service(ms);
    }
    controller.ownerBegin(engine,player,3160);
    controller.ownerFinish(256,true,engine,player);
    assert(!engine.midiFollowing() && !controller.ownerActive());
    controller.service(3161);
    assert(outgoing.size()==before && std::strstr(controller.command("usb status"),"fault"));
    controller.service(3162);
    assert(!std::strcmp(controller.command("usb arm follower"),"USB follower: await Start"));
    controller.ownerBegin(engine,player,3200);
    incoming.push_back({0xF,0xFA,0,0});controller.service(3201);
    controller.ownerBegin(engine,player,3252); // clock/transport arrival too old
    controller.ownerFinish(256,true,engine,player);controller.service(3253);
    assert(!engine.midiFollowing() && !controller.ownerActive() && outgoing.size()==before);
    assert(std::strstr(controller.command("usb diag rx fault"),"Old1"));
    assert(std::strstr(controller.command("usb diag rx state"),"Loss1"));
    std::puts("USB follower: 120 real ticks, start/continue/stop/timeout/loss, no local drift or USB echo.");
}

void audibleMonitor() {
    Controller controller(22050);Terminal engine(22050),control(22050);Player player,other;
    assert(controller.begin());controller.service(0);
    const auto before=outgoing.size();
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    assert(other.submit(control,"study D1")==Reply::PresetStarted);
    assert(!std::strcmp(controller.command("usb notes on"),"USB notes monitor on"));
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    assert(!std::strcmp(controller.command("usb notes off"),"USB: off first"));
    incoming.push_back({9,0x90,69,127});
    controller.service(1);controller.ownerBegin(engine,player,1);
    assert(std::strstr(controller.command("usb status"),"v1"));
    for(unsigned i=0;i<16;++i) {
        int16_t a[256]{},b[256]{};
        player.prepare(engine);other.prepare(control);player.render(engine,a);other.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));
        controller.mixRemote(a);assert(std::memcmp(a,b,sizeof a)!=0);
        controller.ownerFinish(256,true,engine,player);
    }
    auto fader=[&](uint8_t channel,uint8_t value,unsigned now) {
        incoming.push_back({0xb,uint8_t(0xb0|channel),7,value});
        controller.service(now);controller.ownerBegin(engine,player,now);
        int16_t transition[256]{},settled[256]{},silence[256]{};
        controller.mixRemote(transition);controller.mixRemote(settled);
        assert(outgoing.size()==before && std::strstr(controller.command("usb status"),"keys 1"));
        return std::memcmp(settled,silence,sizeof settled)!=0;
    };
    assert(fader(1,0,180) && !fader(0,0,183) && fader(0,127,186));
    incoming.push_back({9,0x91,70,127});incoming.push_back({0xB,0xB0,123,0});
    controller.service(190);controller.ownerBegin(engine,player,190);
    assert(std::strstr(controller.command("usb status"),"keys 1"));
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    controller.ownerBegin(engine,player,200);
    int16_t a[256]{},b[256]{};
    player.render(engine,a);other.render(control,b);controller.mixRemote(a);
    assert(!std::memcmp(a,b,sizeof a) && outgoing.size()==before);
    std::puts("USB audible monitor: local sequencer PCM exact, independent voice, immediate source release, no echo.");
}
void sentLedger() {
    SentNotes sent;
    for(unsigned i=0;i<SentNotes::capacity;++i) {
        const Message m{0x91,uint8_t(i),100};
        assert(sent.permits(m));sent.committed(m);
    }
    assert(sent.count()==SentNotes::capacity && sent.permits({0x91,0,100}));
    assert(!sent.permits({0x91,90,100})); // never write an untrackable Note On
    sent.committed({0x91,0,0});assert(!sent.held(1,0) && sent.count()==31);
    assert(sent.permits({0x92,90,100}));sent.committed({0x92,90,100});
    Message release{};unsigned released=0;
    while(sent.nextRelease(release)) {
        assert(release.status==0x81 || release.status==0x82);
        sent.committed(release);++released;
    }
    assert(released==32 && !sent.count());

}

void actualUsbOutgoingNotes() {
    Terminal engine(22050),control(22050);Player player,other;Owner owner(22050);
    constexpr uint32_t anchor=100;
    const Link link{1,ClockRole::Local,false,true};
    owner.beginBlock(link,engine,player,anchor);
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    assert(other.submit(control,"study D1")==Reply::PresetStarted);
    owner.observe(engine.midiClockState(),0,true);owner.collectAfterCommand(engine);
    std::vector<TimedOutput> events; SentNotes wire;
    unsigned ons=0,offs=0,clocks=0;
    auto emit=[&](TimedOutput event) {
        if(!events.empty()) assert(int32_t(event.due-events.back().due)>=0);
        events.push_back(event);
        const auto m=event.message;const unsigned kind=m.status>>4,channel=m.status&15;
        if(kind==9 && m.data2) {
            assert((channel==0 || channel==1 || channel==3 || channel==4) && !wire.held(channel,m.data1));
            ++ons;
        } else if(kind==8 || (kind==9 && !m.data2)) {assert(wire.held(channel,m.data1));++offs;}
        else if(m.status==0xF8) ++clocks;
        assert(wire.permits(m));wire.committed(m);return true;
    };
    unsigned frames=0,bpm=engine.status().bpm;
    for(unsigned i=0;i<300;++i) {
        if(i) owner.beginBlock(link,engine,player,anchor+frames/22);
        int16_t a[256]{},b[256]{};
        player.prepare(engine);other.prepare(control);
        player.renderObserved(engine,a,[&](ClockState state,unsigned frame,bool restart) {
            owner.observe(state,frame,restart);owner.collectLocal(engine,frame);
        });
        other.render(control,b);assert(!std::memcmp(a,b,sizeof a));frames+=256;
        assert(owner.finishBlock(256,true,engine,player,emit));
    }
    assert(ons>0 && clocks>100 && events[0].message.status==0xFA && events[1].message.status==0xF8);
    const uint32_t initialDue=anchor+Owner::leadMilliseconds;
    bool kick=false,kickOff=false,lead=false;
    for(const auto& event:events) {
        const auto m=event.message;
        if(!kick && m.status==0x90 && m.data1==36) {assert(event.due==initialDue && m.data2==(engine.studio().lanes[0].steps[0].velocity*127u+50)/100);kick=true;}
        if(!lead && m.status==0x93) {assert(event.due==initialDue);lead=true;}
        if(!kickOff && m.status==0x80 && m.data1==36) {
            assert(event.due==initialDue+(22050u*60u/(bpm*4u))*1000u/22050u);kickOff=true;
        }
    }
    assert(kick && kickOff && lead);
    owner.beginBlock(link,engine,player,anchor+frames/22);
    assert(player.submit(engine,"stop")==Reply::Stopped);
    owner.observe(engine.midiClockState(),0,false);owner.collectAfterCommand(engine);
    assert(owner.finishBlock(256,true,engine,player,emit));
    assert(!wire.count() && ons==44 && ons==offs && clocks==190);
    std::printf("USB native TX: %u balanced note pairs, %u clocks, %u exact PCM frames.\n",ons,clocks,frames);
}

void controllerOutgoingAndRelease() {
    Controller controller(22050);Terminal engine(22050);Player player;
    assert(controller.begin());controller.service(0);
    const unsigned before=outgoing.size();
    const auto local=[&](const char* text){controller.ownerLocal(engine,player,player.submit(engine,text));};
    const auto begin=[&](uint32_t now){controller.ownerBegin(engine,player,now);};
    const auto render=[&] {
        int16_t block[256]{};player.prepare(engine);
        if(controller.ownerLeading()) player.renderObserved(engine,block,[&](ClockState state,unsigned frame,bool restart) {
            controller.observe(state,frame,restart);controller.collectLocal(engine,frame);
        });else player.render(engine,block);
        controller.mixRemote(block);controller.ownerFinish(256,true,engine,player);
    };
    assert(!std::strcmp(controller.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(controller.command("usb arm follower"),"TX notes require leader (off first)"));
    assert(player.submit(engine,"study D1")==Reply::PresetStarted); // active when armed
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    begin(100);render();controller.service(124);
    assert(std::strstr(controller.command("usb status"),"TXwait") && outgoing.size()==before);
    begin(125);local("stop");local("play");render();
    controller.service(136);
    assert(outgoing.size()>before+2 && outgoing[before].status==0xFA && outgoing[before+1].status==0xF8);
    SentNotes accepted;
    for(unsigned i=before;i<outgoing.size();++i) {
        auto p=outgoing[i];accepted.committed({p.status,p.data1,p.data2});
    }
    assert(accepted.count() && std::strstr(controller.command("usb status"),"TXon"));
    incoming.push_back({9,0x9f,99,100});
    controller.service(137);begin(137); // incoming note may populate RX, never TX
    for(unsigned i=before;i<outgoing.size();++i) assert(outgoing[i].status!=0x9f);
    const unsigned releaseStart=outgoing.size();
    writable=false;
    assert(!std::strcmp(controller.command("usb off"),"USB releasing notes"));
    begin(138);assert(!controller.ownerActive());
    assert(outgoing.size()==releaseStart);
    writable=true;
    for(unsigned ms=140;ms<220 && std::strstr(controller.command("usb status"),"releasing");ms+=2)
        controller.service(ms);
    assert(std::strstr(controller.command("usb status"),"off"));
    for(unsigned i=releaseStart;i<outgoing.size();++i) {
        const auto p=outgoing[i];if(p.status==0xFC) continue;
        assert(p.status>>4==8 && accepted.held(p.status&15,p.data1));
        accepted.committed({p.status,p.data1,p.data2});
    }
    assert(!accepted.count() && outgoing.back().status==0xFC);
    controller.service(221);local("stop");
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    begin(300);local("play");render();controller.service(324);
    const auto beforeFailure=outgoing.size();
    assert(outgoing.back().status>>4==9);
    writable=false;
    assert(!std::strcmp(controller.command("usb off"),"USB releasing notes"));
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB releasing notes"));
    controller.service(424);
    assert(outgoing.size()==beforeFailure && !device().armed());
    assert(std::strstr(controller.command("usb status"),"peer release unconfirmed"));
    writable=true;begin(425);
    assert(!controller.ownerActive());
    std::puts("USB transmitted-note ledger: opt-in, no RX echo, targeted release after backpressure, unconfirmed safety deadline.");
}

void denseUsbService() {
    // Fake RTOS queue injection deliberately tests the UI endpoint budget,
    // not a claim that a factory pattern has this exact simultaneous group.
    Controller controller(22050);
    assert(controller.begin());
    controller.service(90);
    assert(!std::strcmp(controller.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    QueueHandle_t queue=nullptr;
    for(auto i=fakeQueues.rbegin();i!=fakeQueues.rend();++i)
        if ((*i)->capacity==Controller::txCapacity && (*i)->size==sizeof(TimedOutput)) {queue=i->get();break;}
    assert(queue);
    const auto epoch=device().epoch();
    const auto before=outgoing.size();
    for(unsigned i=0;i<12;++i) {
        TimedOutput event{epoch,100+i/6,{0x93,uint8_t(50+i),100}};
        assert(xQueueSendToBack(queue,&event,0)==pdTRUE);
    }
    controller.service(101);
    assert(outgoing.size()==before+Controller::sendBudget);
    controller.service(103);
    assert(outgoing.size()==before+12);
    assert(!std::strcmp(controller.command("usb off"),"USB releasing notes"));
    assert(outgoing.size()==before+12+Controller::sendBudget && device().armed());
    controller.service(105);
    assert(outgoing.size()==before+24 && !device().armed());
    SentNotes expected;
    for(unsigned i=before;i<before+12;++i) {
        auto p=outgoing[i];expected.committed({p.status,p.data1,p.data2});
    }
    for(unsigned i=before+12;i<before+24;++i) {
        auto p=outgoing[i];assert(p.status==0x83 && expected.held(3,p.data1));
        expected.committed({p.status,p.data1,p.data2});
    }
    assert(!expected.count()); // no Stop without accepted Start
    std::puts("USB dense endpoint: 12 note ons across distinct due times, 8-packet service/cleanup budget, exact scoped offs.");
}

QueueHandle_t latestTxQueue() {
    for(auto i=fakeQueues.rbegin();i!=fakeQueues.rend();++i)
        if ((*i)->capacity==Controller::txCapacity && (*i)->size==sizeof(TimedOutput)) return i->get();
    return nullptr;
}
void sharedUsbDueFaults() {
    Controller controller(22050);Terminal engine(22050);Player player;
    assert(controller.begin());
    controller.service(90);
    assert(!std::strcmp(controller.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    const auto epoch=device().epoch();
    auto* queue=latestTxQueue();assert(queue);
    const auto before=outgoing.size();
    // Accepted Note On becomes late inside the USB write. It must be
    // added to the accepted-note ledger before the post-write timing fault.
    const TimedOutput late{epoch,100,{0x93,60,100}};
    assert(xQueueSendToBack(queue,&late,0)==pdTRUE);
    unsigned reads=0;
    controller.service(100,[&]{return ++reads==1?100u:121u;});
    assert(outgoing.size()==before+2 && outgoing[before].status==0x93 && outgoing.back().status==0x83);
    assert(!device().armed() && std::strstr(controller.command("usb status"),"fault"));
    assert(std::strstr(controller.command("usb diag fault"),"S1"));
    assert(std::strstr(controller.command("usb diag release"),"A1 R1 F0 U0 S0"));
    // A reversed due time or a second overdue realtime group is a fault;
    // cleanup never echoes received notes and does not hide accepted sends.
    controller.service(122);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    const auto second=device().epoch();
    TimedOutput a{second,150,{0x90,65,100}},b{second,149,{0x90,66,100}};
    assert(xQueueSendToBack(queue,&a,0)==pdTRUE && xQueueSendToBack(queue,&b,0)==pdTRUE);
    const auto reverseBefore=outgoing.size();
    controller.service(150);
    assert(outgoing.size()==reverseBefore+2 && outgoing[reverseBefore].data1==65 && outgoing.back().status==0x80);
    assert(std::strstr(controller.command("usb diag fault"),"R1"));
    controller.service(151);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    const auto third=device().epoch();
    a={third,180,{0xFA,0,0}};b={third,181,{0xF8,0,0}};
    assert(xQueueSendToBack(queue,&a,0)==pdTRUE && xQueueSendToBack(queue,&b,0)==pdTRUE);
    const auto groupBefore=outgoing.size();
    controller.service(181);
    assert(outgoing.size()==groupBefore+2 && outgoing[groupBefore].status==0xFA && outgoing.back().status==0xFC);
    assert(std::strstr(controller.command("usb diag fault"),"B1"));
    controller.service(182);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    const auto fourth=device().epoch();
    a={fourth,200,{0xF8,0,0}};
    assert(xQueueSendToBack(queue,&a,0)==pdTRUE);
    controller.service(221); // shared 20 ms threshold, not the old USB 50 ms
    assert(std::strstr(controller.command("usb diag fault"),"S1") && !device().armed());
    std::puts("USB shared timing faults: post-write scoped release, reversed due, bunched realtime and 20ms limit.");
}

void highTempoActualUsbDue() {
    Controller controller(22050);Terminal engine(22050),control(22050);Player player,other;
    assert(controller.begin());
    constexpr uint32_t anchor=0xffffff00u;
    auto poll=[&](unsigned elapsed){fakeWriteTime=anchor+elapsed;controller.service(anchor+elapsed);};
    poll(0);
    const auto before=outgoing.size();
    assert(!std::strcmp(controller.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin(engine,player,anchor);
    const auto reply=player.submit(engine,"tempo 240; kick1 808 techno4; bass1 303 house1");
    assert(reply==Reply::Started && other.submit(control,"tempo 240; kick1 808 techno4; bass1 303 house1")==Reply::Started);
    controller.ownerLocal(engine,player,reply);
    unsigned frames=0,nextPoll=2;
    for(unsigned block=0;block<256;++block) {
        const unsigned elapsed=frames*1000u/22050u;
        while(nextPoll<=elapsed) {poll(nextPoll);nextPoll+=2;}
        if(block) controller.ownerBegin(engine,player,anchor+elapsed);
        int16_t a[256]{},b[256]{};
        player.prepare(engine);other.prepare(control);
        player.renderObserved(engine,a,[&](ClockState state,unsigned frame,bool restart) {
            controller.observe(state,frame,restart);controller.collectLocal(engine,frame);
        });
        other.render(control,b);controller.mixRemote(a);
        assert(!std::memcmp(a,b,sizeof a));
        controller.ownerFinish(256,true,engine,player);
        assert(controller.ownerActive());frames+=256;
    }
    const unsigned end=frames*1000u/22050u+30;
    while(nextPoll<=end) {poll(nextPoll);nextPoll+=2;}
    unsigned clocks=0;
    for(unsigned i=before;i<outgoing.size();++i) if(outgoing[i].status==0xF8) {
        const unsigned frame=(clocks*22050u*60u+240u*24u-1)/(240u*24u);
        const uint32_t due=anchor+Owner::leadMilliseconds+frame*1000u/22050u;
        assert(int32_t(writeTimes[i]-due)>=0 && uint32_t(writeTimes[i]-due)<=1);
        ++clocks;
    }
    assert(clocks==frames*240u*24u/(22050u*60u)+1);
    unsigned depth=0,depthMax=0,late=0,lateMax=0;
    unsigned long groups=0,packets=0,events=0;
    assert(std::sscanf(controller.command("usb diag"),"Q%u/%u L%u/%u G%lu P%lu E%lu",
                       &depth,&depthMax,&late,&lateMax,&groups,&packets,&events)==7);
    assert(depthMax<=Controller::txCapacity && lateMax<=1 && events==outgoing.size()-before && packets==events);
    assert(std::strstr(controller.command("usb diag fault"),"S0 B0 R0 T0 F0"));
    controller.command("usb off");
    for(unsigned i=0;i<10 && device().armed();++i) poll(end+2+i*2);
    assert(!device().armed());
    std::printf("USB actual due service: %u exact 240 BPM clocks, %lu events, modeled depth %u/96, max lateness %u ms, PCM parity.\n",
                clocks,events,depthMax,lateMax);
}

void receiverDiagnostics() {
    ble_midi::RxDiagnostics shared;
    shared.message({8189,0xF8,0,0},0xfffffff0u,true,0,false);
    shared.message({100,0xF8,0,0},4u,true,0,false);
    shared.message({200,0xF8,0,0},4u,false,0,false);
    assert(shared.stats.wire.count==0 && shared.stats.wireGaps==0 && shared.stats.deviation.count==0);
    assert(shared.stats.arrival.count==2 && shared.stats.arrival.min==0 && shared.stats.arrival.max==20);
    assert(shared.stats.accepted==2 && shared.stats.ignored==1);
    Terminal followerEngine(22050);Player followerPlayer;ble_midi::Follower follower;
    assert(followerPlayer.submit(followerEngine,"study D1")==Reply::PresetStarted);
    follower.connect(followerEngine);
    constexpr uint32_t anchor=0xfffffff0u;
    follower.receive({0,0xFA,0,0},anchor,followerEngine,false);
    for(unsigned i=0;i<=24;++i) follower.receive({0,0xF8,0,0},anchor+1+i*20u,followerEngine,false);
    assert(follower.estimatedBpm()==125 && followerEngine.status().bpm==125 && followerEngine.midiClockState().tick==24);
    follower.disconnect(followerEngine);

    Controller controller(22050);Terminal engine(22050);Player player;
    assert(controller.begin());controller.service(0);
    const auto before=outgoing.size();
    assert(!std::strcmp(controller.command("usb notes on"),"USB notes monitor on"));
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    controller.ownerBegin(engine,player,1);
    incoming={{0xF,0xF8,0,0},{9,0x90,60,100},{0x19,0x90,65,100},{0x5,0xF6,0,0}};
    controller.service(100);controller.ownerBegin(engine,player,100,[]{return 105u;});
    incoming={{0xF,0xF8,0,0},{9,0x91,67,100},{8,0x80,60,0},{0xB,0xB1,123,0}};
    controller.service(120);controller.ownerBegin(engine,player,120,[]{return 129u;});
    assert(!std::strcmp(controller.command("usb diag rx clock"),"F82 A0 I2 FA0 FB0 FC0"));
    assert(!std::strcmp(controller.command("usb diag rx jitter"),"USB no wire A20-20 N1"));
    assert(!std::strcmp(controller.command("usb diag rx notes"),"On2 Off1 CC1 Drop0"));
    assert(!std::strcmp(controller.command("usb diag rx"),"P6 M6 Q4/4 A9/9"));
    assert(std::strstr(controller.command("usb diag rx fault"),"Reject2 Ov0 Old0"));
    int16_t silence[256]{};
    controller.mixRemote(silence); // release envelopes from prior CC123/off
    for(unsigned i=0;i<9;++i) incoming.push_back({9,0x90,uint8_t(60+i),100});
    controller.service(130);controller.service(132);
    controller.ownerBegin(engine,player,135);
    assert(!std::strcmp(controller.command("usb diag rx notes"),"On11 Off1 CC1 Drop1"));
    assert(std::strstr(controller.command("usb status"),"keys 9 v8 d1"));
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    controller.ownerBegin(engine,player,136);
    assert(!std::strcmp(controller.command("usb diag rx state"),"Tout0 Loss1 Loc0 P1 K9 V8"));
    assert(outgoing.size()==before);
    controller.service(137);
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    // Until the audio owner publishes the new epoch, do not show old stats.
    assert(!std::strcmp(controller.command("usb diag rx clock"),"F80 A0 I0 FA0 FB0 FC0"));
    controller.ownerBegin(engine,player,138);
    for(unsigned i=0;i<24;++i) incoming.push_back({9,0x90,uint8_t(i),100});
    controller.service(140);controller.service(142);controller.service(144);
    controller.ownerBegin(engine,player,144);
    assert(std::strstr(controller.command("usb diag rx fault"),"Reject0 Ov1 Old0"));
    assert(std::strstr(controller.command("usb diag rx state"),"Loss1"));
    assert(!controller.ownerActive() && outgoing.size()==before);
    controller.service(145);
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    controller.ownerBegin(engine,player,146);
    // Diagnostics-only clock flood may lose telemetry but must not fill the
    // musical queue, trigger a link fault, or steal a note from the monitor.
    for(unsigned i=0;i<16;++i) incoming.push_back({0xF,0xF8,0,0});
    controller.service(150);controller.service(152);
    incoming.push_back({9,0x90,70,100});controller.service(154);
    controller.ownerBegin(engine,player,155);
    assert(controller.ownerActive() && std::strstr(controller.command("usb status"),"keys 1"));
    assert(!std::strcmp(controller.command("usb diag rx clock"),"F88 A0 I8 FA0 FB0 FC0"));
    assert(std::strstr(controller.command("usb diag rx fault"),"Ov0 Old0") &&
           std::strstr(controller.command("usb diag rx fault"),"Dx8"));
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    controller.ownerBegin(engine,player,156);
    assert(outgoing.size()==before);
    std::puts("USB RX diagnostics: no wire/deviation, wrap/arrival estimate, ignored F8, owner ages, reject/overflow, scoped notes/panic, no echo.");
}

void actualUsbLaneMask() {
    const auto verify=[](uint16_t lanes,unsigned channel,unsigned expectedPairs) {
        Terminal engine(22050),control(22050);Player player,other;Owner owner(22050);
        const Link link{1,ClockRole::Local,false,true,lanes};
        owner.beginBlock(link,engine,player,100);
        assert(player.submit(engine,"study D1")==Reply::PresetStarted);
        assert(other.submit(control,"study D1")==Reply::PresetStarted);
        owner.observe(engine.midiClockState(),0,true);owner.collectAfterCommand(engine);
        SentNotes accepted;unsigned on=0,off=0,clocks=0;
        auto emit=[&](TimedOutput event) {
            const auto m=event.message;
            if(m.status==0xF8) ++clocks;
            if(m.status>>4==9 && m.data2) {
                assert((m.status&15)==channel && !accepted.held(channel,m.data1));++on;
            } else if(m.status>>4==8 || (m.status>>4==9 && !m.data2)) {
                assert((m.status&15)==channel && accepted.held(channel,m.data1));++off;
            }
            assert(accepted.permits(m));accepted.committed(m);return true;
        };
        unsigned frames=0;
        for(unsigned i=0;i<128;++i) {
            if(i) owner.beginBlock(link,engine,player,100+frames*1000u/22050u);
            int16_t a[256]{},b[256]{};
            player.prepare(engine);other.prepare(control);
            player.renderObserved(engine,a,[&](ClockState state,unsigned frame,bool restart) {
                owner.observe(state,frame,restart);owner.collectLocal(engine,frame);
            });
            other.render(control,b);
            assert(!std::memcmp(a,b,sizeof a));frames+=256;
            assert(owner.finishBlock(256,true,engine,player,emit));
        }
        owner.beginBlock(link,engine,player,100+frames*1000u/22050u);
        assert(player.submit(engine,"stop")==Reply::Stopped);
        owner.observe(engine.midiClockState(),0,false);owner.collectAfterCommand(engine);
        assert(owner.finishBlock(256,true,engine,player,emit));
        assert(!accepted.count() && on==off && on==expectedPairs && clocks>50);
    };
    verify(1u<<0,0,9);verify(1u<<3,3,7);
    Terminal engine(22050);Player player;Owner owner(22050);
    owner.beginBlock({7,ClockRole::Local,false,true,1u<<0},engine,player,0);
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    owner.observe(engine.midiClockState(),0,true);owner.collectAfterCommand(engine);
    assert(owner.finishBlock(256,true,engine,player,[](TimedOutput){return true;}));
    owner.beginBlock({7,ClockRole::Local,false,true,1u<<3},engine,player,12);
    assert(owner.fault() && !owner.active());
    assert(!owner.finishBlock(256,true,engine,player,[](TimedOutput){assert(false);return false;}));
    std::puts("USB explicit lane masks: actual D1 one-based lanes 1/4, 9/7 balanced pairs, 32768 exact PCM frames each.");
}

void controllerLaneMask() {
    Controller controller(22050);Terminal engine(22050);Player player;
    assert(controller.begin());controller.service(0);
    const auto before=outgoing.size();
    assert(std::strstr(controller.command("usb tx lanes"),"1245"));
    assert(std::strstr(controller.command("usb tx lanes 3"),"unique digits"));
    assert(std::strstr(controller.command("usb tx lanes 11"),"unique digits"));
    assert(std::strstr(controller.command("usb tx lanes"),"1245"));
    assert(std::strstr(controller.command("usb tx lanes 41"),"14 selected"));
    assert(std::strstr(controller.command("usb tx lanes 4"),"4 selected"));
    assert(!std::strcmp(controller.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    assert(!std::strcmp(controller.command("usb tx lanes 1"),"USB: off first"));
    assert(std::strstr(controller.command("usb tx lanes"),"4"));
    controller.ownerBegin(engine,player,100);
    controller.ownerLocal(engine,player,player.submit(engine,"study D1"));
    int16_t block[256]{};
    player.prepare(engine);
    player.renderObserved(engine,block,[&](ClockState state,unsigned frame,bool restart) {
        controller.observe(state,frame,restart);controller.collectLocal(engine,frame);
    });
    controller.ownerFinish(256,true,engine,player);
    controller.service(124);
    assert(outgoing.size()>before+2);
    SentNotes accepted;
    for(unsigned i=before;i<outgoing.size();++i) {
        const auto p=outgoing[i];
        if(p.status>>4==9) assert((p.status&15)==3);
        accepted.committed({p.status,p.data1,p.data2});
    }
    assert(accepted.count());
    const auto releaseStart=outgoing.size();
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    for(unsigned i=releaseStart;i<outgoing.size();++i) {
        const auto p=outgoing[i];
        if(p.status==0xFC) continue;
        assert(p.status==0x83 && accepted.held(3,p.data1));
        accepted.committed({p.status,p.data1,p.data2});
    }
    assert(!accepted.count());
    controller.ownerBegin(engine,player,125);
    controller.service(126);
    assert(std::strstr(controller.command("usb status"),"L4"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    auto* queue=latestTxQueue();assert(queue);
    const auto epoch=device().epoch();
    // Intentionally corrupt a queued event in the fake; the USB endpoint
    // must independently fail closed instead of sending a forbidden lane.
    TimedOutput allowed{epoch,130,{0x93,64,100}},forbidden{epoch,130,{0x90,36,100}};
    assert(xQueueSendToBack(queue,&allowed,0)==pdTRUE && xQueueSendToBack(queue,&forbidden,0)==pdTRUE);
    const auto faultBefore=outgoing.size();
    controller.service(130);
    assert(outgoing.size()==faultBefore+2 && outgoing[faultBefore].status==0x93 && outgoing.back().status==0x83);
    assert(!device().armed() && std::strstr(controller.command("usb status"),"fault"));
    std::puts("USB TX-lane controller: canonical selection, reject active mutation and forbidden queued lane, scoped accepted-key release.");
}

void ownerEpochMutationCleanup() {
    Controller controller(22050);Terminal engine(22050);Player player;
    const auto firstQueue=fakeQueues.size();
    assert(controller.begin());controller.service(0);
    assert(std::strstr(controller.command("usb tx lanes 4"),"4 selected"));
    assert(!std::strcmp(controller.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin(engine,player,100);
    controller.ownerLocal(engine,player,player.submit(engine,"study D1"));
    int16_t block[256]{};
    player.prepare(engine);
    player.renderObserved(engine,block,[&](ClockState state,unsigned frame,bool restart) {
        controller.observe(state,frame,restart);controller.collectLocal(engine,frame);
    });
    controller.ownerFinish(256,true,engine,player);
    const auto before=outgoing.size();controller.service(124);
    SentNotes wire;
    for(unsigned i=before;i<outgoing.size();++i) {
        const auto p=outgoing[i];
        if(p.status>>4==9) assert((p.status&15)==3);
        wire.committed({p.status,p.data1,p.data2});
    }
    assert(wire.count());
    // First queue allocated by Controller::begin is the Link snapshot;
    // the new monitor request has the same size/capacity, so size alone
    // cannot identify a queue under fake FreeRTOS.
    auto* controlQueue=fakeQueues[firstQueue].get();
    assert(controlQueue && controlQueue->capacity==1 && controlQueue->size==sizeof(Link));
    const Link corrupt{device().epoch(),ClockRole::Local,false,true,1u<<0};
    assert(xQueueOverwrite(controlQueue,&corrupt)==pdTRUE);
    controller.ownerBegin(engine,player,125);
    assert(!controller.ownerActive());
    controller.ownerFinish(256,true,engine,player);
    const auto cleanupStart=outgoing.size();controller.service(125);
    assert(!device().armed() && std::strstr(controller.command("usb status"),"fault"));
    for(unsigned i=cleanupStart;i<outgoing.size();++i) {
        const auto p=outgoing[i];
        if(p.status==0xFC) continue;
        assert(p.status==0x83 && wire.held(3,p.data1));wire.committed({p.status,p.data1,p.data2});
    }
    assert(!wire.count() && outgoing.back().status==0xFC);
    std::puts("USB same-epoch role/lane mutation: owner fault, exactly the previously accepted old-lane keys released.");
}

void usbCompetingLeader() {
    // A peer Start while local clock is only armed must disarm, but must
    // neither stop a pre-existing local groove nor send a spurious Stop.
    Controller idleLeader(22050);Terminal engine(22050),control(22050);Player player,other;
    assert(idleLeader.begin());idleLeader.service(0);
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    assert(other.submit(control,"study D1")==Reply::PresetStarted);
    assert(!std::strcmp(idleLeader.command("usb arm leader"),"USB leader: stop/play"));
    idleLeader.ownerBegin(engine,player,100);
    const auto before=outgoing.size();
    incoming.push_back({0xF,0xFA,0,0});idleLeader.service(101);
    idleLeader.ownerBegin(engine,player,101);
    assert(!idleLeader.ownerActive() && !device().armed() && outgoing.size()==before);
    assert(std::strstr(idleLeader.command("usb status"),"clock conflict FA"));
    assert(!std::strcmp(idleLeader.command("usb diag rx conflict"),"USB peer FA; owner C1"));
    for(unsigned i=0;i<8;++i) {
        int16_t a[256]{},b[256]{};
        player.prepare(engine);other.prepare(control);player.render(engine,a);other.render(control,b);
        idleLeader.mixRemote(a);assert(!std::memcmp(a,b,sizeof a));
    }
    assert(engine.midiClockState().active);
    idleLeader.service(102);assert(!device().armed() && outgoing.size()==before);

    // A peer Continue after actual local lane-4 output releases only keys
    // accepted by the endpoint, drops all pending music, and preserves PCM.
    Controller activeLeader(22050);Terminal local(22050),reference(22050);Player lp,rp;
    assert(activeLeader.begin());activeLeader.service(200);
    assert(std::strstr(activeLeader.command("usb tx lanes 4"),"4 selected"));
    assert(!std::strcmp(activeLeader.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(activeLeader.command("usb arm leader"),"USB leader: stop/play"));
    activeLeader.ownerBegin(local,lp,210);
    const auto reply=lp.submit(local,"study D1");assert(reply==Reply::PresetStarted);
    assert(rp.submit(reference,"study D1")==reply);
    activeLeader.ownerLocal(local,lp,reply);
    int16_t a[256]{},b[256]{};
    lp.prepare(local);rp.prepare(reference);
    lp.renderObserved(local,a,[&](ClockState state,unsigned frame,bool restart){
        activeLeader.observe(state,frame,restart);activeLeader.collectLocal(local,frame);
    });
    rp.render(reference,b);assert(!std::memcmp(a,b,sizeof a));
    activeLeader.ownerFinish(256,true,local,lp);
    const auto start=outgoing.size();activeLeader.service(234);
    SentNotes accepted;
    for(unsigned i=start;i<outgoing.size();++i) {
        const auto p=outgoing[i];
        if(p.status>>4==9) assert((p.status&15)==3);
        accepted.committed({p.status,p.data1,p.data2});
    }
    assert(accepted.count() && outgoing[start].status==0xFA);
    const TimedOutput queued{device().epoch(),235,{0x93,99,100}};
    auto* tx=latestTxQueue();assert(tx && xQueueSendToBack(tx,&queued,0)==pdTRUE);
    const auto releaseStart=outgoing.size();
    incoming.push_back({0xF,0xFB,0,0});activeLeader.service(235);
    activeLeader.ownerBegin(local,lp,235);
    assert(!activeLeader.ownerActive() && !device().armed());
    for(unsigned i=releaseStart;i<outgoing.size();++i) {
        const auto p=outgoing[i];if(p.status==0xFC) continue;
        assert(p.status==0x83 && accepted.held(3,p.data1));accepted.committed({p.status,p.data1,p.data2});
    }
    assert(!accepted.count() && outgoing.back().status==0xFC);
    assert(!std::strcmp(activeLeader.command("usb diag rx conflict"),"USB peer FB; owner C1"));
    for(unsigned i=0;i<8;++i) {
        lp.prepare(local);rp.prepare(reference);lp.render(local,a);rp.render(reference,b);
        activeLeader.mixRemote(a);assert(!std::memcmp(a,b,sizeof a));
    }
    assert(local.midiClockState().active); // local groove never stopped/reassigned
    activeLeader.service(236);

    // Arrival-only F8 detection cannot be hidden by telemetry queue drops.
    Controller cadence(22050);Terminal ce(22050);Player cp;
    assert(cadence.begin());cadence.service(300);
    assert(!std::strcmp(cadence.command("usb arm leader"),"USB leader: stop/play"));
    cadence.ownerBegin(ce,cp,301);
    const auto cadenceBefore=outgoing.size();
    incoming.push_back({0x1F,0xF8,0,0});cadence.service(310); // invalid cable: no evidence
    incoming.push_back({0xF,0xF8,0,0});incoming.push_back({0xF,0xF8,0,0});cadence.service(320);
    incoming.push_back({0xF,0xF8,0,0});cadence.service(325); // too close, reseed
    assert(device().armed() && std::strstr(cadence.command("usb diag rx conflict"),"none"));
    for(unsigned i=0;i<8;++i) incoming.push_back({0xF,0xFC,0,0});
    cadence.service(330); // fills ignored queue, FC resets candidate
    cadence.service(331); // establish clean drain before fresh F8 evidence
    for(unsigned ms:{350u,370u}) {incoming.push_back({0xF,0xF8,0,0});cadence.service(ms);assert(device().armed());}
    incoming.push_back({0xF,0xF8,0,0});cadence.service(390);
    cadence.ownerBegin(ce,cp,390);
    assert(!cadence.ownerActive() && !device().armed() && outgoing.size()==cadenceBefore);
    assert(!std::strcmp(cadence.command("usb diag rx conflict"),"USB peer F8; owner C1"));
    assert(!std::strcmp(cadence.command("usb diag rx jitter"),"USB no wire A0-0 N0") ||
           std::strstr(cadence.command("usb diag rx jitter"),"USB no wire"));
    cadence.service(391);

    // A real musical queue overflow earlier in the same UI pass cannot
    // mask a subsequently decoded peer Start. Conflict reason wins.
    assert(!std::strcmp(cadence.command("usb arm leader"),"USB leader: stop/play"));
    cadence.ownerBegin(ce,cp,400);
    for(unsigned i=0;i<16;++i) incoming.push_back({9,0x90,uint8_t(i),100});
    cadence.service(401);cadence.service(402);
    incoming.push_back({9,0x90,70,100});incoming.push_back({0xF,0xFA,0,0});
    cadence.service(403);cadence.ownerBegin(ce,cp,403);
    assert(!device().armed() && !cadence.ownerActive() && outgoing.size()==cadenceBefore);
    assert(!std::strcmp(cadence.command("usb diag rx conflict"),"USB peer FA; owner C1"));
    cadence.service(404);
    assert(!std::strcmp(cadence.command("usb arm monitor"),"USB MIDI monitoring"));
    cadence.ownerBegin(ce,cp,405);
    incoming={{0xF,0xFA,0,0},{0xF,0xFB,0,0},{0xF,0xF8,0,0}};
    cadence.service(410);cadence.ownerBegin(ce,cp,410);
    for(unsigned ms:{430u,450u,470u}) {incoming.push_back({0xF,0xF8,0,0});cadence.service(ms);cadence.ownerBegin(ce,cp,ms);}
    assert(cadence.ownerActive() && device().armed() && outgoing.size()==cadenceBefore);
    assert(!std::strcmp(cadence.command("usb diag rx conflict"),"USB peer none; owner C0"));
    assert(!std::strcmp(cadence.command("usb off"),"USB MIDI off"));
    cadence.ownerBegin(ce,cp,471);
    std::puts("USB competing-leader guard: FA/FB/F8 arrival-only, false candidate/FC reset, queue saturation cannot mask, scoped cleanup and local PCM parity.");
}

void usbCollisionFreshness() {
    Controller controller(22050);Terminal local(22050),reference(22050);Player player,other;
    assert(controller.begin());controller.service(500);
    assert(player.submit(local,"study D1")==Reply::PresetStarted);
    assert(other.submit(reference,"study D1")==Reply::PresetStarted);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin(local,player,501);
    const auto before=outgoing.size();
    // All 24 F8 were placed in the endpoint backlog before the first poll.
    // Three 12ms-separated, saturated UI calls are not three fresh arrivals.
    for(unsigned i=0;i<24;++i) incoming.push_back({0xF,0xF8,0,0});
    for(unsigned ms:{512u,524u,536u}) {
        controller.service(ms);controller.ownerBegin(local,player,ms);
        if(!device().armed() || !controller.ownerActive())
            std::fprintf(stderr,"stale 24-F8 backlog fault at %u ms: %s\n",ms,controller.command("usb diag rx conflict"));
        assert(device().armed() && controller.ownerActive());
    }
    assert(incoming.empty() && !device().drained());
    assert(!std::strcmp(controller.command("usb diag rx conflict"),"USB peer none; owner C0"));
    controller.service(548);controller.ownerBegin(local,player,548); // explicit empty drain
    assert(device().drained() && device().armed());
    for(unsigned ms:{560u,572u}) {
        incoming.push_back({0xF,0xF8,0,0});controller.service(ms);controller.ownerBegin(local,player,ms);
        assert(device().armed());
    }
    incoming.push_back({0xF,0xF8,0,0});controller.service(584);controller.ownerBegin(local,player,584);
    assert(!device().armed() && !controller.ownerActive() && outgoing.size()==before);
    assert(!std::strcmp(controller.command("usb diag rx conflict"),"USB peer F8; owner C1"));
    for(unsigned i=0;i<8;++i) {
        int16_t a[256]{},b[256]{};
        player.prepare(local);other.prepare(reference);player.render(local,a);other.render(reference,b);
        controller.mixRemote(a);assert(!std::memcmp(a,b,sizeof a));
    }
    assert(local.midiClockState().active);
    controller.service(585);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin(local,player,600);
    // Two clean pulses already formed a candidate. A 9-packet backlog
    // saturates one poll and leaves a short final drain: neither may count
    // or preserve the earlier evidence. Three later clean arrivals required.
    for(unsigned ms:{612u,624u}) {
        incoming.push_back({0xF,0xF8,0,0});controller.service(ms);controller.ownerBegin(local,player,ms);
        assert(device().armed());
    }
    for(unsigned i=0;i<9;++i) incoming.push_back({0xF,0xF8,0,0});
    controller.service(636);controller.ownerBegin(local,player,636);
    assert(device().armed() && !device().drained() && incoming.size()==1);
    controller.service(648);controller.ownerBegin(local,player,648);
    assert(device().armed() && device().drained() && incoming.empty());
    for(unsigned ms:{660u,672u}) {
        incoming.push_back({0xF,0xF8,0,0});controller.service(ms);controller.ownerBegin(local,player,ms);
        assert(device().armed());
    }
    incoming.push_back({0xF,0xF8,0,0});controller.service(684);controller.ownerBegin(local,player,684);
    assert(!device().armed() && !controller.ownerActive() && outgoing.size()==before);
    assert(!std::strcmp(controller.command("usb diag rx conflict"),"USB peer F8; owner C1"));
    controller.service(685);

    // Explicit transport conflicts are not cadence inference: valid FA
    // must still fault immediately in a saturated pass with stale clocks.
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin(local,player,700);
    for(unsigned i=0;i<7;++i) incoming.push_back({0xF,0xF8,0,0});
    incoming.push_back({0xF,0xFA,0,0});
    controller.service(710);controller.ownerBegin(local,player,710);
    assert(!device().armed() && !controller.ownerActive() && outgoing.size()==before);
    assert(!std::strcmp(controller.command("usb diag rx conflict"),"USB peer FA; owner C1"));
    for(unsigned i=0;i<8;++i) {
        int16_t a[256]{},b[256]{};
        player.prepare(local);other.prepare(reference);player.render(local,a);other.render(reference,b);
        controller.mixRemote(a);assert(!std::memcmp(a,b,sizeof a));
    }
    assert(local.midiClockState().active);
    controller.service(711);
    // A saturated real musical RX overflow is still a fatal overflow,
    // never relabeled as an inferred F8 conflict from its stale backlog.
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin(local,player,720);
    for(unsigned ms:{732u,744u}) {
        incoming.push_back({0xF,0xF8,0,0});controller.service(ms);controller.ownerBegin(local,player,ms);
        assert(device().armed());
    }
    for(unsigned i=0;i<16;++i) incoming.push_back({9,0x90,uint8_t(i),100});
    controller.service(756);controller.service(768); // leave musical RX full
    incoming.push_back({9,0x90,70,100});
    for(unsigned i=0;i<7;++i) incoming.push_back({0xF,0xF8,0,0});
    controller.service(780);controller.ownerBegin(local,player,780);
    assert(!device().armed() && !controller.ownerActive() && outgoing.size()==before);
    assert(!std::strcmp(controller.command("usb diag rx conflict"),"USB peer none; owner C0"));
    assert(std::strstr(controller.command("usb diag rx fault"),"Ov1"));
    controller.service(781);
    std::puts("USB competing-leader freshness: saturated and final backlog drain reset evidence, three clean arrivals still conflict, immediate FA/overflow preserved, local PCM exact.");
}

void liveUsbMonitor() {
    Controller controller(22050);Terminal engine(22050),control(22050);Player player,other;
    assert(controller.begin());controller.service(0);
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    assert(other.submit(control,"study D1")==Reply::PresetStarted);
    assert(!std::strcmp(controller.command("usb notes on"),"USB notes monitor on"));
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    controller.ownerBegin(engine,player,1);
    const auto before=outgoing.size();
    const auto render=[&](bool audible) {
        int16_t a[256]{},b[256]{};
        player.prepare(engine);other.prepare(control);player.render(engine,a);other.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));controller.mixRemote(a);
        assert(bool(std::memcmp(a,b,sizeof a))==audible);
        controller.ownerFinish(256,true,engine,player);
    };
    incoming.push_back({9,0x90,69,127});controller.service(2);controller.ownerBegin(engine,player,2);
    assert(!std::strcmp(controller.command("usb monitor"),"Monitor ON K1 V1"));
    render(true);
    assert(!std::strcmp(controller.command("usb monitor off"),"Monitor OFF queued"));
    assert(!std::strcmp(controller.command("usb monitor"),"Monitor OFF pending"));
    assert(!std::strcmp(controller.command("usb monitor on"),"Monitor pending; query status"));
    controller.ownerBegin(engine,player,14);
    assert(!std::strcmp(controller.command("usb monitor"),"Monitor OFF K1 V0"));
    render(false);
    assert(!std::strcmp(controller.command("usb monitor on"),"Monitor ON queued"));
    controller.ownerBegin(engine,player,26);
    assert(!std::strcmp(controller.command("usb monitor"),"Monitor ON K1 V0"));
    incoming.push_back({9,0x90,69,127});controller.service(27);controller.ownerBegin(engine,player,27);
    render(false); // already-held duplicate cannot revoice
    incoming.push_back({8,0x80,69,0});incoming.push_back({9,0x90,69,127});
    controller.service(39);controller.ownerBegin(engine,player,39);render(true);
    assert(!std::strcmp(controller.command("usb diag rx monitor"),"M2 V1"));
    // A queued but unacknowledged old-epoch request cannot alter new config.
    assert(!std::strcmp(controller.command("usb monitor off"),"Monitor OFF queued"));
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    controller.service(51);
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    controller.ownerBegin(engine,player,51);
    assert(!std::strcmp(controller.command("usb monitor"),"Monitor ON K0 V0"));
    assert(!std::strcmp(controller.command("usb diag rx monitor"),"M0 V0"));
    render(false);
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    controller.ownerBegin(engine,player,63);
    assert(outgoing.size()==before);
    std::puts("USB live source-local monitor: ACK/pending, held key survives mute, no duplicate revoice, stale epoch ignored, PCM exact/no TX.");
}

void liveUsbLeaderFollower() {
    Controller leader(22050);Terminal engine(22050),control(22050);Player player,other;
    assert(leader.begin());leader.service(0);
    assert(!std::strcmp(leader.command("usb notes on"),"USB notes monitor on"));
    assert(!std::strcmp(leader.command("usb tx notes on"),"USB local notes TX on"));
    assert(!std::strcmp(leader.command("usb arm leader"),"USB leader: stop/play"));
    leader.ownerBegin(engine,player,100);
    const auto reply=player.submit(engine,"study D1");
    assert(reply==Reply::PresetStarted && other.submit(control,"study D1")==reply);
    leader.ownerLocal(engine,player,reply);
    const auto start=outgoing.size();
    const auto render=[&](bool audible) {
        int16_t a[256]{},b[256]{};
        player.prepare(engine);other.prepare(control);
        player.renderObserved(engine,a,[&](ClockState state,unsigned frame,bool restart){
            leader.observe(state,frame,restart);leader.collectLocal(engine,frame);
        });
        other.render(control,b);assert(!std::memcmp(a,b,sizeof a));
        leader.mixRemote(a);assert(bool(std::memcmp(a,b,sizeof a))==audible);
        leader.ownerFinish(256,true,engine,player);
    };
    render(false);leader.service(124);
    assert(outgoing.size()>start+2);
    incoming.push_back({9,0x9f,69,100});leader.service(125);leader.ownerBegin(engine,player,125);
    render(true);leader.service(142);
    const auto beforeMute=outgoing.size();const auto epoch=device().epoch();
    assert(!std::strcmp(leader.command("usb monitor off"),"Monitor OFF queued"));
    leader.ownerBegin(engine,player,145);
    assert(leader.ownerLeading() && device().epoch()==epoch && outgoing.size()==beforeMute);
    render(false);leader.service(160);
    assert(leader.ownerLeading() && device().epoch()==epoch && std::strstr(leader.command("usb status"),"TXon"));
    for(unsigned i=start;i<outgoing.size();++i) {
        assert(outgoing[i].status!=0xFC && outgoing[i].status!=0x9f); // neither gate reset nor echo
    }
    leader.command("usb off");leader.ownerBegin(engine,player,161);leader.service(162);
    // Follower phase and timeout behavior also remain independent of monitor.
    Controller follower(22050);Terminal external(22050);Player ep;
    assert(follower.begin());follower.service(200);
    assert(ep.submit(external,"study D1")==Reply::PresetStarted);
    assert(!std::strcmp(follower.command("usb arm follower"),"USB follower: await Start"));
    follower.ownerBegin(external,ep,201);
    incoming={{0xF,0xFA,0,0},{0xF,0xF8,0,0}};
    follower.service(220);follower.ownerBegin(external,ep,220);
    assert(external.midiClockState().active && external.midiClockState().tick==0);
    assert(!std::strcmp(follower.command("usb monitor on"),"Monitor ON queued"));
    incoming={{0xF,0xF8,0,0},{9,0x90,69,100}};
    follower.service(240);follower.ownerBegin(external,ep,240);
    assert(follower.ownerFollowing() && external.midiClockState().tick==1 &&
           !std::strcmp(follower.command("usb monitor"),"Monitor ON K1 V1"));
    assert(!std::strcmp(follower.command("usb monitor off"),"Monitor OFF queued"));
    incoming={{0xF,0xF8,0,0}};follower.service(260);follower.ownerBegin(external,ep,260);
    assert(follower.ownerFollowing() && external.midiClockState().tick==2 &&
           !std::strcmp(follower.command("usb monitor"),"Monitor OFF K1 V0"));
    follower.command("usb off");follower.ownerBegin(external,ep,261);
    std::puts("USB live monitor parity: leader clock/native TX/epoch preserved, follower advances unchanged, local PCM exact.");
}

}
int main() {actualEngine();model();controllerEntry();actualUsbFollower();audibleMonitor();sentLedger();actualUsbOutgoingNotes();controllerOutgoingAndRelease();denseUsbService();sharedUsbDueFaults();highTempoActualUsbDue();receiverDiagnostics();actualUsbLaneMask();controllerLaneMask();ownerEpochMutationCleanup();usbCompetingLeader();usbCollisionFreshness();liveUsbMonitor();liveUsbLeaderFollower();std::puts("USB reciprocal owner and real UI/audio queue contract: pass.");}
