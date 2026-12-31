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
    outgoing.push_back(out);return true;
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
    assert(delivery(50,49)==Delivery::Wait);
    assert(delivery(50,50)==Delivery::Ready);
    assert(delivery(50,101)==Delivery::Stale);
    assert(delivery(0xFFFFFFFFu,1)==Delivery::Ready);
}
void controllerEntry() {
    Controller controller(22050);
    Terminal engine(22050);Player player;
    const auto begin=[&](uint32_t now){controller.ownerBegin(engine,player,now);};
    const auto local=[&](const char* text){controller.ownerLocal(engine,player,player.submit(engine,text));};
    const auto render=[&] {
        int16_t block[256]{};player.prepare(engine);
        if(controller.ownerLeading())
            player.renderObserved(engine,block,[&](ClockState state,unsigned frame,bool restart){controller.observe(state,frame,restart);});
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
    for(unsigned i=1;i<=120;++i) {
        incomingAt(0xF8,20+i*20);
        for(unsigned j=0;j<5;++j) assert(render()==i);
    }
    assert(engine.status().bpm==125 && std::strstr(controller.command("usb status"),"125 BPM"));
    incomingAt(0xFC,2421);assert(render()==120 && !engine.midiClockState().active);
    incomingAt(0xF8,2440);assert(render()==120);
    incomingAt(0xFB,2441);assert(render()==120);
    incomingAt(0xF8,2460);assert(render()==121);
    controller.ownerBegin(engine,player,2960);assert(render()==0 && !engine.midiClockState().active);
    incomingAt(0xF8,2980);assert(render()==0 && !engine.midiClockState().active);
    incomingAt(0xFA,2999);incomingAt(0xF8,3000);assert(engine.midiClockState().active);
    controller.ownerLocal(engine,player,player.submit(engine,"stop"));
    incomingAt(0xF8,3020);assert(!engine.midiClockState().active && render()==0);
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
}
int main() {actualEngine();model();controllerEntry();actualUsbFollower();audibleMonitor();std::puts("USB reciprocal owner and real UI/audio queue contract: pass.");}
