#include "../firmware/src/ble_midi.h"
#include "../firmware/src/library.h"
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
}
int main(){packets();leaderBehavior();actualEngine();}
