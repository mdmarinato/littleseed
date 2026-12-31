// SPDX-License-Identifier: MIT
#include "../firmware/src/usb_midi_transport.h"
#include <cassert>
#include <cstdio>
#include <deque>
#include <vector>

using namespace seed::usb_midi;

struct Fake {
    bool mounted=false, writable=true;
    unsigned writes=0;
    std::deque<Packet> incoming;
    std::vector<Packet> outgoing;
    bool ready() const { return mounted; }
    bool read(Packet& packet) {
        if (incoming.empty()) return false;
        packet=incoming.front(); incoming.pop_front(); return true;
    }
    bool write(Packet& packet) {
        ++writes;
        if (!writable) return false;
        outgoing.push_back(packet);
        return true;
    }
};

int main() {
    // Exhaustive channel/status headers and legal packet length classes.
    for (unsigned status=0;status<256;++status) {
        const Message original{uint8_t(status),0,0};
        Packet packet{};
        const bool allowed=(status>=0x80 && status<0xF0) || clock(uint8_t(status));
        assert(encode(original,packet)==allowed);
        if (!allowed) continue;
        Message parsed{};
        assert(decode(packet,parsed) && parsed.status==status);
        packet.header|=0x10; assert(!decode(packet,parsed));
        packet.header^=0x11; assert(!decode(packet,parsed));
    }
    Packet packet{};
    assert(!encode({0x90,128,0},packet));
    assert(!encode({0x90,60,128},packet));
    assert(!encode({0xC0,1,1},packet));
    assert(!encode({0xF8,1,0},packet));

    Fake fake;
    Transport<Fake> transport(fake);
    std::vector<Input> received;
    const auto poll=[&] { return transport.poll([&](Input input) { received.push_back(input); }); };
    assert(!transport.arm(0,ClockRole::Remote));
    assert(!transport.sendLocal(0,{0x90,60,100}));
    assert(!poll().linkChanged);
    fake.mounted=true;
    for (unsigned i=0;i<9;++i) fake.incoming.push_back({9,0x90,60,100});
    auto first=poll();
    const auto epoch=transport.epoch();
    assert(first.linkChanged && first.received==8 && first.discarded==8);
    assert(!transport.drained() && !transport.arm(epoch,ClockRole::Remote));
    assert(poll().discarded==1 && transport.drained());
    assert(!transport.arm(epoch-1,ClockRole::Remote));
    assert(transport.arm(epoch,ClockRole::Remote));
    assert(!transport.arm(epoch,ClockRole::Local));
    assert(!transport.sendLocal(epoch,{0xF8,0,0}));
    fake.incoming={{9,0x90,62,127},{0xF,0xFA,0,0},{0xF,0xF8,0,0},
                   {0x15,0xF6,0,0},{0xB,0xB0,1,50}};
    const auto routed=poll();
    assert(routed.received==5 && routed.delivered==4 && routed.discarded==1 && routed.rejected==1);
    assert(received[0].source==Source::Usb && received[0].epoch==epoch);
    assert(received[0].message.data1==62 && received[1].message.status==0xFA);
    assert(fake.writes==0); // no implicit echo or transport response
    assert(transport.sendLocal(epoch,{0x80,62,0}));
    assert(fake.outgoing.back().header==8 && fake.outgoing.back().status==0x80);
    fake.writable=false;
    assert(!transport.sendLocal(epoch,{0xB0,1,50}));
    fake.writable=true;
    assert(fake.writes==2 && fake.outgoing.size()==1);

    // Unplug and remount do not resume routing, and stale epoch cannot transmit.
    fake.mounted=false;
    assert(poll().linkChanged && !transport.armed());
    assert(!transport.sendLocal(epoch,{0x90,63,100}));
    fake.mounted=true;
    fake.incoming={{9,0x90,63,100}};
    assert(poll().discarded==1);
    assert(!transport.arm(epoch,ClockRole::Local));
    const auto epoch2=transport.epoch();
    assert(epoch2!=epoch && transport.arm(epoch2,ClockRole::Local));
    fake.incoming={{0xF,0xF8,0,0},{0xF,0xFC,0,0},{0xE,0xE0,0,64},{0x15,0xF6,0,0}};
    std::vector<Input> ignored;
    const auto localClock=transport.poll([&](Input input){received.push_back(input);},
        [&](Input input){ignored.push_back(input);});
    assert(localClock.delivered==1 && localClock.discarded==3 && localClock.rejected==1);
    assert(ignored.size()==2 && ignored[0].message.status==0xF8 && ignored[1].message.status==0xFC &&
           ignored[0].epoch==epoch2);
    assert(transport.sendLocal(epoch2,{0xFA,0,0}));
    assert(transport.sendLocal(epoch2,{0xF8,0,0}));
    transport.disarm();
    assert(!transport.sendLocal(epoch2,{0xFC,0,0}));
    assert(!transport.arm(transport.epoch(),ClockRole::None));
    poll();
    assert(transport.arm(transport.epoch(),ClockRole::None));
    assert(!transport.sendLocal(transport.epoch(),{0xFC,0,0}));
    fake.incoming={{0xF,0xF8,0,0}};
    assert(poll().discarded==1);
    std::puts("USB MIDI transport: cable/CIN validation, budget, arm, epoch, clock ownership, no echo.");
}
