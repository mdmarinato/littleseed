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
    const auto initial=actual.midiClockState();
    owner.beginBlock({1,ClockRole::Local},initial,anchor);
    assert(player.submit(actual,"study D1")==Reply::PresetStarted);
    assert(other.submit(control,"study D1")==Reply::PresetStarted);
    owner.observe(actual.midiClockState(),0,true);
    std::vector<TimedOutput> events;
    auto emit=[&](TimedOutput event){events.push_back(event);return true;};
    unsigned base=0;
    const unsigned bpm=actual.status().bpm;
    for(unsigned i=0;i<300;++i) {
        if(i) owner.beginBlock({1,ClockRole::Local},actual.midiClockState(),anchor+base/22);
        int16_t a[256]{},b[256]{};
        player.prepare(actual);other.prepare(control);
        player.renderObserved(actual,a,[&](ClockState state,unsigned frame,bool restart){owner.observe(state,frame,restart);});
        other.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));base+=256;
        assert(owner.finishBlock(256,true,emit));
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
    owner.beginBlock({1,ClockRole::Local},actual.midiClockState(),anchor+base/22);
    events.clear();
    assert(player.submit(actual,"pause")==Reply::Paused);
    owner.observe(actual.midiClockState(),0,false);
    assert(player.submit(actual,"play")==Reply::Resumed);
    owner.observe(actual.midiClockState(),0,false);
    assert(player.submit(actual,"stop")==Reply::Stopped);
    owner.observe(actual.midiClockState(),0,false);
    assert(owner.finishBlock(256,true,emit));
    assert(events.size()==3 && events[0].message.status==0xFC && events[1].message.status==0xFB && events[2].message.status==0xFC);
    std::printf("USB owner: %u real sequencer clock boundaries, %u exact PCM frames at %u BPM.\n",tick,base,bpm);
}
void model() {
    Owner owner(22050);
    owner.beginBlock({2,ClockRole::None},{},0);
    owner.receive({Source::Usb,2,{0x90,60,100}});
    owner.receive({Source::Usb,1,{0x90,61,100}});
    assert(owner.status().keys==1 && owner.held(0,60));
    owner.receive({Source::Usb,2,{0x91,60,100}});
    owner.receive({Source::Usb,2,{0xB0,123,0}});
    assert(owner.held(1,60) && owner.status().keys==1);
    owner.receive({Source::Usb,2,{0x91,60,0}});
    assert(owner.status().keys==0);
    owner.receive({Source::Usb,2,{0x91,65,90}});
    owner.beginBlock({}, {},0);
    assert(!owner.active() && !owner.status().keys);
    owner.beginBlock({3,ClockRole::Local},{10,true,false},100);
    owner.observe({11,true,false},0,false);
    auto fail=[](TimedOutput){assert(false);return false;};
    assert(owner.finishBlock(256,true,fail)); // mid-song arm waits for fresh start
    owner.beginBlock({3,ClockRole::Local},{0,false,false},120);
    owner.observe({0,true,false},0,true);
    owner.receive({Source::Usb,3,{0x90,60,100}});
    assert(!owner.finishBlock(256,true,[](TimedOutput){return false;}));
    assert(owner.fault() && !owner.active() && !owner.held(0,60));
    owner.beginBlock({3,ClockRole::Local},{0,true,false},130);
    assert(!owner.active()); // no same-epoch rearm
    owner.beginBlock({4,ClockRole::Local},{0,false,false},140);
    assert(owner.active() && !owner.fault());
    assert(!owner.finishBlock(256,false,fail)); // speaker rejected block
    assert(owner.fault());
    owner.beginBlock({5,ClockRole::Local},{0,false,false},150);
    owner.observe({0,true,false},0,true);
    for(unsigned tick=1;tick<=Owner::stageCapacity;++tick)
        owner.observe({tick,true,false},tick,false);
    assert(owner.fault() && !owner.finishBlock(256,true,fail)); // stage full
    assert(delivery(50,49)==Delivery::Wait);
    assert(delivery(50,50)==Delivery::Ready);
    assert(delivery(50,101)==Delivery::Stale);
    assert(delivery(0xFFFFFFFFu,1)==Delivery::Ready);
}
void controllerEntry() {
    Controller controller(22050);
    assert(controller.begin());
    assert(!controller.command("play")); // ordinary command remains untouched
    assert(!std::strcmp(controller.command("usb arm leader"),"USB MIDI not ready"));
    mounted=true;
    incoming.push_back({9,0x90,60,100});controller.service(0);
    assert(outgoing.empty() && incoming.empty());
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    incoming.push_back({9,0x90,62,100});
    incoming.push_back({0xF,0xFA,0,0});
    controller.service(1);controller.ownerBegin({},1);
    assert(std::strstr(controller.command("usb status"),"keys 1"));
    controller.observe({0,true,false},0,true);controller.ownerFinish(256,true);
    controller.service(25);
    assert(outgoing.empty()); // monitor not a leader; incoming never echoes
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    controller.ownerBegin({},26);
    controller.service(26);
    assert(std::strstr(controller.command("usb status"),"off"));
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin({},100);
    controller.observe({0,true,false},0,true);controller.ownerFinish(256,true);
    controller.service(123);assert(outgoing.empty());
    controller.service(124);
    assert(outgoing.size()==2 && outgoing[0].status==0xFA && outgoing[1].status==0xF8);
    controller.ownerBegin({0,true,false},135);
    controller.observe({1,true,false},120,false);controller.ownerFinish(256,true);
    controller.service(141);assert(outgoing.size()==3 && outgoing.back().status==0xF8);
    incoming.push_back({9,0x90,63,90});controller.service(142);
    controller.ownerBegin({1,true,false},142);
    assert(std::strstr(controller.command("usb status"),"keys 1"));
    mounted=false;controller.service(143);controller.ownerBegin({},143);
    assert(!controller.ownerActive() && std::strstr(controller.command("usb status"),"unmounted"));
    const unsigned before=outgoing.size();
    mounted=true;controller.service(144);assert(outgoing.size()==before);
    // Queue overload, no auto-rearm and no playback mutation or echo.
    assert(!std::strcmp(controller.command("usb arm monitor"),"USB MIDI monitoring"));
    for(unsigned i=0;i<24;++i) incoming.push_back({9,0x90,uint8_t(i),100});
    controller.service(145);controller.service(146);controller.service(147);
    controller.ownerBegin({},147);
    assert(!controller.ownerActive() && std::strstr(controller.command("usb status"),"fault"));
    assert(outgoing.size()==before);
    controller.service(148);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin({},200);
    controller.observe({0,true,false},0,true);controller.ownerFinish(256,true);
    controller.service(300); // stale scheduled output, do not replay burst
    assert(outgoing.size()==before && std::strstr(controller.command("usb status"),"fault"));
    controller.ownerBegin({},300);
    assert(!controller.ownerActive());
    controller.service(301);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin({},400);
    controller.observe({0,true,false},0,true);controller.ownerFinish(256,true);
    controller.service(424);
    assert(outgoing.size()==before+2 && outgoing.back().status==0xF8);
    assert(!std::strcmp(controller.command("usb off"),"USB MIDI off"));
    assert(outgoing.size()==before+3 && outgoing.back().status==0xFC);
    controller.command("usb off");assert(outgoing.size()==before+3);
    controller.ownerBegin({},425);assert(!controller.ownerActive());
    controller.service(426);
    assert(!std::strcmp(controller.command("usb arm leader"),"USB leader: stop/play"));
    controller.ownerBegin({},500);
    controller.observe({0,true,false},0,true);controller.ownerFinish(256,true);
    controller.service(524);
    assert(outgoing.size()==before+5);
    writable=false;
    assert(!std::strcmp(controller.command("usb off"),"USB off; peer stop unconfirmed"));
    assert(outgoing.size()==before+5); // failed stop is never reported delivered
    writable=true;controller.ownerBegin({},525);assert(!controller.ownerActive());
}
}
int main() {actualEngine();model();controllerEntry();std::puts("USB owner and real UI/audio queue contract: pass.");}
