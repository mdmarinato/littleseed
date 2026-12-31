// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace seed::usb_midi {

struct Packet {
    uint8_t header, status, data1, data2;
};

struct Message {
    uint8_t status=0, data1=0, data2=0;
};

constexpr bool clock(uint8_t status) {
    return status==0xF8 || status==0xFA || status==0xFB || status==0xFC;
}

// Cable zero, channel voice and four clock/transport realtime messages only.
// No SysEx, running-status fragments or system-common messages are accepted.
inline bool valid(Message message) {
    if (clock(message.status)) return message.data1==0 && message.data2==0;
    if (message.status<0x80 || message.status>=0xF0 || message.data1>=0x80 ||
        message.data2>=0x80) return false;
    const auto kind=message.status>>4;
    return (kind!=0xC && kind!=0xD) || message.data2==0;
}

inline bool encode(Message message, Packet& packet) {
    if (!valid(message)) return false;
    packet={uint8_t(clock(message.status) ? 0xF : message.status>>4),
            message.status,message.data1,message.data2};
    return true;
}

inline bool decode(Packet packet, Message& message) {
    const Message candidate{packet.status,packet.data1,packet.data2};
    Packet canonical{};
    if (!encode(candidate,canonical) || packet.header!=canonical.header) return false;
    message=candidate;
    return true;
}

enum class ClockRole : uint8_t { None, Local, Remote };
enum class Source : uint8_t { Usb };
struct Input {
    Source source;
    uint32_t epoch;
    Message message;
};

struct Poll {
    unsigned received=0, delivered=0, discarded=0, rejected=0;
    bool linkChanged=false;
};

// Port must implement ready(), read(Packet&) and write(Packet&), all nonblocking.
// Only one control owner may call the transport. Neither RX nor state changes
// implicitly send MIDI, modify the engine or arm another transport.
template<class Port> class Transport {
public:
    static constexpr unsigned packetBudget=8;
    explicit Transport(Port& port) : port_(port) {}

    uint32_t epoch() const { return epoch_; }
    bool ready() const { return ready_; }
    bool armed() const { return armed_; }
    bool drained() const { return drained_; }

    bool arm(uint32_t epoch, ClockRole role) {
        refresh();
        if (!ready_ || !drained_ || armed_ || epoch!=epoch_) return false;
        armed_=true;
        role_=role;
        return true;
    }

    void disarm() {
        if (armed_) invalidate();
    }

    template<class Receive> Poll poll(Receive&& receive) {
        return poll(receive,[](Input){});
    }
    // Role-filtered valid clocks may be observed only for diagnostics.
    // Invalid/unsupported packets stay discarded, with a separate count.
    template<class Receive,class Ignored> Poll poll(Receive&& receive,Ignored&& ignored) {
        Poll result{};
        result.linkChanged=refresh();
        if (!ready_) return result;
        for (unsigned i=0;i<packetBudget;++i) {
            Packet packet{};
            if (!port_.read(packet)) {
                drained_=true;
                break;
            }
            ++result.received;
            Message message{};
            if (!armed_) {++result.discarded;continue;}
            if (!decode(packet,message)) {++result.discarded;++result.rejected;continue;}
            if (clock(message.status) && role_!=ClockRole::Remote) {
                ignored(Input{Source::Usb,epoch_,message});
                ++result.discarded;continue;
            }
            // The owner receives the tagged source/epoch, not a reflexive TX.
            receive(Input{Source::Usb,epoch_,message});
            ++result.delivered;
        }
        // An exhausted budget does not establish that stale input is drained.
        if (result.received==packetBudget) drained_=false;
        return result;
    }

    bool sendLocal(uint32_t epoch, Message message) {
        refresh();
        if (!armed_ || epoch!=epoch_ || !ready_ ||
            (clock(message.status) && role_!=ClockRole::Local)) return false;
        Packet packet{};
        return encode(message,packet) && port_.write(packet);
    }

private:
    Port& port_;
    uint32_t epoch_=0;
    bool ready_=false, armed_=false, drained_=false;
    ClockRole role_=ClockRole::None;

    void invalidate() {
        // Zero is reserved for uninitialized caller state.
        if (++epoch_==0) ++epoch_;
        armed_=false;
        drained_=false;
        role_=ClockRole::None;
    }
    bool refresh() {
        const bool newReady=port_.ready();
        if (newReady==ready_) return false;
        ready_=newReady;
        invalidate();
        return true;
    }
};
}
