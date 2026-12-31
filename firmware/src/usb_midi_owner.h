// SPDX-License-Identifier: MIT
#pragma once
#include "usb_midi_transport.h"
#include "ble_midi.h" // shared sequencer clock and independent RX voice semantics

namespace seed::usb_midi {
struct Link { uint32_t epoch=0; ClockRole role=ClockRole::None; bool audible=false; };
struct TimedInput { Input input{}; uint32_t arrived=0; };
struct TimedOutput { uint32_t epoch=0, due=0; Message message{}; };
struct OwnerStatus {
    uint32_t epoch=0;
    unsigned keys=0, voices=0, dropped=0, bpm=0;
    uint8_t phase=0;
};

// Audio-side only. Exclusive local/remote clock roles use the common engine
// owner; RX note monitor voices never borrow or modify sequencer voices.
class Owner {
public:
    static constexpr unsigned stageCapacity=16;
    static constexpr uint32_t leadMilliseconds=24;
    explicit Owner(unsigned sampleRate) : sampleRate_(sampleRate) {}

    template<class Engine,class Player>
    void beginBlock(Link link, Engine& engine, Player& player, uint32_t now) {
        if (link.epoch!=link_.epoch || link.role!=link_.role || link.audible!=link_.audible) {
            if (following()) {follower_.disconnect(engine);player.clear();}
            link_=link;
            notes_.reset(link_.epoch && link_.audible);
            anchor_=now+leadMilliseconds;
            samples_=0;
            fault_=false;
            leader_.setLink(leading() ? link_.epoch : 0,engine.midiClockState());
            if (following()) {follower_.connect(engine);player.clear();}
        }
        stagedCount_=0;
        if (following() && follower_.timeout(now,engine)) notes_.reset(link_.audible);
        observe(engine.midiClockState(),0,false);
    }

    template<class Engine,class Player>
    void receive(TimedInput received, Engine& engine, Player& player, uint32_t now) {
        const auto input=received.input;
        if (!active() || input.source!=Source::Usb || input.epoch!=link_.epoch ||
            !valid(input.message)) return;
        const int32_t maxDelay=(following() && clock(input.message.status))?50:100;
        if (int32_t(now-received.arrived)>maxDelay) {fail(engine,player);return;}
        const auto m=input.message;
        // USB MIDI 1.0 has no native timestamp. Mark arrival on the UI task
        // in the same rolling ms format consumed by the BLE follower model.
        const ble_midi::Message message{uint16_t(received.arrived&8191),m.status,m.data1,m.data2};
        notes_.apply(message,sampleRate_);
        if (following()) follower_.receive(message,received.arrived,engine);
    }

    template<class Engine,class Player>
    void localStop(Engine& engine,Player& player) {
        if (!following()) return;
        follower_.localStop(engine);player.clear();notes_.reset(link_.audible);
    }

    template<class Engine,class Player>
    void reject(Engine& engine,Player& player) {if (active()) fail(engine,player);}

    template<unsigned N> void mixRemote(int16_t (&block)[N]) {
        if (active()) notes_.mix(block,sampleRate_);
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
        if (leader_.fault()) clearFault(); // only leading; no follower mode to reset
    }

    template<class Engine,class Player,class Send>
    bool finishBlock(unsigned frames, bool accepted, Engine& engine, Player& player, Send&& send) {
        if (!active()) return !fault_;
        if (!accepted) {fail(engine,player);return false;}
        for (unsigned i=0;i<stagedCount_;++i) {
            if (!send(staged_[i])) {fail(engine,player);return false;}
        }
        samples_+=frames;
        stagedCount_=0;
        return true;
    }

    bool active() const {return link_.epoch && !fault_;}
    bool leading() const {return active() && link_.role==ClockRole::Local;}
    bool following() const {return active() && link_.role==ClockRole::Remote;}
    bool fault() const {return fault_;}
    uint32_t connectionEpoch() const {return link_.epoch;}
    OwnerStatus status() const {
        return {active()?link_.epoch:0,notes_.keys(),notes_.voices(),notes_.dropped(),
                following()?follower_.estimatedBpm():0,uint8_t(follower_.state())};
    }
    bool held(unsigned channel,unsigned note) const {return notes_.held(channel,note);}

private:
    unsigned sampleRate_;
    uint32_t anchor_=0;
    uint64_t samples_=0;
    Link link_{};
    ble_midi::RemoteNotes notes_;
    ble_midi::Leader leader_;
    ble_midi::Follower follower_;
    TimedOutput staged_[stageCapacity]{};
    unsigned stagedCount_=0;
    bool fault_=false;

    void clearFault() {
        notes_.reset(false);
        stagedCount_=0;
        fault_=true;
        leader_.setLink(0,{});
    }
    template<class Engine,class Player>
    void fail(Engine& engine,Player& player) {
        if (following()) {follower_.disconnect(engine);player.clear();}
        clearFault();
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
