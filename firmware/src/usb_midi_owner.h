// SPDX-License-Identifier: MIT
#pragma once
#include "usb_midi_transport.h"
#include "ble_midi.h" // shared sequencer clock and source-local key semantics

namespace seed::usb_midi {
struct Link { uint32_t epoch=0; ClockRole role=ClockRole::None; };
struct TimedOutput { uint32_t epoch=0, due=0; Message message{}; };
struct OwnerStatus { uint32_t epoch=0; unsigned keys=0; };

// Audio-side only. The ordinary sequencer remains the timing authority and
// no MIDI inputs mutate its transport or voices in this qualification phase.
class Owner {
public:
    static constexpr unsigned stageCapacity=16;
    static constexpr uint32_t leadMilliseconds=24;
    explicit Owner(unsigned sampleRate) : sampleRate_(sampleRate) {}

    void beginBlock(Link link, ble_midi::ClockState state, uint32_t now) {
        if (link.epoch!=link_.epoch || link.role!=link_.role) {
            link_=link;
            keys_.clear();
            anchor_=now+leadMilliseconds;
            samples_=0;
            fault_=false;
            leader_.setLink(leading() ? link_.epoch : 0,state);
        }
        stagedCount_=0;
        observe(state,0,false);
    }

    void receive(Input input) {
        if (!active() || input.source!=Source::Usb || input.epoch!=link_.epoch ||
            !valid(input.message)) return;
        const auto m=input.message;
        keys_.apply({0,m.status,m.data1,m.data2});
    }

    void observe(ble_midi::ClockState state, unsigned frame, bool restart) {
        if (!leading()) return;
        // Leader's integer marker is a frame offset here. Convert to a due
        // time only at an actual event, not in the per-sample hot path.
        leader_.observe(state,frame,restart,[&](ble_midi::ClockEvent event) {
            if (stagedCount_==stageCapacity) return false;
            const uint32_t due=anchor_+uint32_t((samples_+event.milliseconds)*1000u/sampleRate_);
            staged_[stagedCount_++]={link_.epoch,due,{event.status,0,0}};
            return true;
        });
        if (leader_.fault()) fail();
    }

    template<class Send> bool finishBlock(unsigned frames, bool accepted, Send&& send) {
        if (!active()) return !fault_;
        if (!accepted) {fail();return false;}
        for (unsigned i=0;i<stagedCount_;++i) {
            if (!send(staged_[i])) {fail();return false;}
        }
        samples_+=frames;
        stagedCount_=0;
        return true;
    }

    bool active() const {return link_.epoch && !fault_;}
    bool leading() const {return active() && link_.role==ClockRole::Local;}
    bool fault() const {return fault_;}
    uint32_t connectionEpoch() const {return link_.epoch;}
    OwnerStatus status() const {return {active()?link_.epoch:0,keys_.count()};}
    bool held(unsigned channel,unsigned note) const {return keys_.held(channel,note);}

private:
    unsigned sampleRate_;
    uint32_t anchor_=0;
    uint64_t samples_=0;
    Link link_{};
    ble_midi::Keys keys_;
    ble_midi::Leader leader_;
    TimedOutput staged_[stageCapacity]{};
    unsigned stagedCount_=0;
    bool fault_=false;

    void fail() {
        keys_.clear();
        stagedCount_=0;
        fault_=true;
        leader_.setLink(0,{});
    }
};

// UI-side clock delivery: deterministic decision, wrap-safe for durations
// <2^31 ms. A stale burst is rejected, not replayed at accelerated tempo.
enum class Delivery : uint8_t { Ready, Wait, Stale };
inline Delivery delivery(uint32_t due,uint32_t now) {
    const int32_t late=int32_t(now-due);
    if (late<0) return Delivery::Wait;
    return late>50 ? Delivery::Stale : Delivery::Ready;
}
}
