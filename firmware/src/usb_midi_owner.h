// SPDX-License-Identifier: MIT
#pragma once
#include "usb_midi_transport.h"
#include "ble_midi.h" // shared sequencer clock and independent RX voice semantics

namespace seed::usb_midi {
struct Link { uint32_t epoch=0; ClockRole role=ClockRole::None; bool audible=false, transmit=false;uint16_t lanes=ble_midi::mdmaLaneMask; };
using RxFault=ble_midi::RxFault;
using PeerClockConflict=ble_midi::PeerClockConflict;
struct FaultInfo {uint32_t epoch=0;RxFault reason=RxFault::None;PeerClockConflict conflict=PeerClockConflict::None;};
struct TimedInput { Input input{}; uint32_t arrived=0;bool ignored=false; };
struct TimedOutput { uint32_t epoch=0, due=0; Message message{}; };
struct OwnerStatus {
    uint32_t epoch=0;
    unsigned keys=0, voices=0, dropped=0, bpm=0;
    uint8_t phase=0;bool txArmed=false,monitor=false;uint32_t monitorAck=0;
};

// Audio-side only. Exclusive local/remote clock roles use the common engine
// owner; RX note monitor voices never borrow or modify sequencer voices.
class Owner {
public:
    static constexpr unsigned stageCapacity=96;
    static constexpr uint32_t leadMilliseconds=ble_midi::RenderTimeline::lookaheadMs;
    explicit Owner(unsigned sampleRate) : sampleRate_(sampleRate) {}

    template<class Engine,class Player>
    void beginBlock(Link link, Engine& engine, Player& player, uint32_t now,RxFault previousFault=RxFault::Loss,PeerClockConflict previousConflict=PeerClockConflict::None) {
        const bool changedRole=link.role!=link_.role || link.audible!=link_.audible ||
            link.transmit!=link_.transmit || link.lanes!=link_.lanes;
        // Role and lane selection belong to the immutable connection epoch.
        // A stale/corrupt control snapshot must never drop held local refs by
        // treating an in-flight mask change as a fresh connection.
        if (link.epoch && link.epoch==link_.epoch && changedRole) {
            reject(engine,player);return;
        }
        if (link.epoch!=link_.epoch || changedRole) {
            if (active()) {
                if (previousFault==RxFault::Conflict) rxStats_.conflict(previousConflict);
                rxStats_.lost(previousFault);rxStats_.panic(notes_.keys(),notes_.voices());
            }
            if (following()) {follower_.disconnect(engine);player.clear();}
            engine.midiLocalNotesSet(false);
            link_=link;
            monitorOwner_.bind(link_.epoch);
            if (link_.epoch) {rxStats_.reset();receiveEpoch_=link_.epoch;}
            notes_.reset(link_.epoch && link_.audible);
            timeline_.reset(now);
            fault_=false;faultReason_=RxFault::None;
            const auto state=engine.midiClockState();
            txArmed_=leading() && link_.transmit && !state.active && !state.paused;
            if (!ble_midi::validMdmaLanes(link_.lanes) ||
                !engine.midiLocalNotesSet(txArmed_,link_.lanes)) {
                fail(engine,player);return;
            }
            leader_.setLink(leading() ? link_.epoch : 0,state);
            if (following()) {follower_.connect(engine);player.clear();}
        }
        stagedCount_=0;
        if (leading() && !timeline_.aligned(now)) {fail(engine,player);return;}
        if (following() && follower_.timeout(now,engine)) {
            rxStats_.timeout();rxStats_.panic(notes_.keys(),notes_.voices());notes_.reset(notes_.audible());
        }
        observe(engine.midiClockState(),0,false);
        collectLocal(engine,0);
    }

    template<class Engine,class Player>
    void receive(TimedInput received, Engine& engine, Player& player, uint32_t now) {
        const auto input=received.input;
        if (!active() || input.source!=Source::Usb || input.epoch!=link_.epoch ||
            !valid(input.message)) return;
        const int32_t age=int32_t(now-received.arrived);
        rxStats_.packet(4,age>0?unsigned(age):0); // one four-byte USB event packet
        const auto m=input.message;
        const ble_midi::Message message{0,m.status,m.data1,m.data2}; // no USB sender timestamp
        if (received.ignored) {
            rxStats_.message(message,received.arrived,false,0,false);
            return; // role-filtered clocks are diagnostics only
        }
        const int32_t maxDelay=(following() && clock(m.status))?50:100;
        if (age>maxDelay) {fail(engine,player,RxFault::Stale);return;}
        const unsigned previousDropped=notes_.dropped();
        notes_.apply(message,sampleRate_);
        const auto prior=follower_.state();
        using State=ble_midi::Follower::State;
        const bool accepted=following() && (prior==State::Armed || prior==State::Running || prior==State::Resume);
        if (following()) follower_.receive(message,received.arrived,engine,false);
        rxStats_.message(message,received.arrived,accepted,notes_.dropped()-previousDropped,false);
    }

    template<class Engine,class Player>
    void localStop(Engine& engine,Player& player) {
        if (!following()) return;
        follower_.localStop(engine);player.clear();
        rxStats_.localStop();rxStats_.panic(notes_.keys(),notes_.voices());notes_.reset(notes_.audible());
    }

    template<class Engine>
    void collectAfterCommand(Engine& engine) {
        if (!leading()) return;
        engine.midiLocalNotesReconcile();
        collectLocal(engine,0);
        const auto state=engine.midiClockState();
        if (leading() && link_.transmit && !txArmed_ && !state.active && !state.paused) {
            if (engine.midiLocalNotesSet(true,link_.lanes)) txArmed_=true;
            else {engine.midiLocalNotesSet(false);clearFault();}
        }
    }

    template<class Engine>
    void collectLocal(Engine& engine,unsigned frame) {
        if (!leading() || !txArmed_) return;
        if (!engine.midiLocalNotesDrain([&](ble_midi::Message message) {
            return stage({message.status,message.a,message.b},frame);
        })) {
            engine.midiLocalNotesSet(false);clearFault();
        }
    }

    template<class Engine,class Player>
    void reject(Engine& engine,Player& player,RxFault reason=RxFault::Other) {if (active()) fail(engine,player,reason);}

    bool applyMonitor(ble_midi::MonitorRequest request) {
        if (!active()) return false;
        const bool before=notes_.audible();const unsigned voices=notes_.voices();
        if (!monitorOwner_.apply(request,notes_)) return false;
        if (before!=notes_.audible()) rxStats_.monitorChange(voices-notes_.voices());
        return true; // ack even if already in requested state
    }

    template<unsigned N> void mixRemote(int16_t (&block)[N]) {
        if (active()) notes_.mix(block,sampleRate_);
    }

    void observe(ble_midi::ClockState state, unsigned frame, bool restart) {
        if (!leading()) return;
        // Leader's integer marker is a frame offset here. Convert to a due
        // time only at an actual event, not in the per-sample hot path.
        leader_.observe(state,frame,restart,[&](ble_midi::ClockEvent event) {
            return stage({event.status,event.a,event.b},event.milliseconds);
        });
        if (leader_.fault()) clearFault(); // only leading; no follower mode to reset
    }

    template<class Engine,class Player,class Send>
    bool finishBlock(unsigned frames, bool accepted, Engine& engine, Player& player, Send&& send) {
        if (!active()) {
            if (fault_) engine.midiLocalNotesSet(false);
            return !fault_;
        }
        if (!accepted) {fail(engine,player);return false;}
        for (unsigned i=0;i<stagedCount_;++i) {
            if (!send(staged_[i])) {fail(engine,player);return false;}
        }
        if (leading()) timeline_.advance(frames,sampleRate_);
        stagedCount_=0;
        return true;
    }

    bool active() const {return link_.epoch && !fault_;}
    bool leading() const {return active() && link_.role==ClockRole::Local;}
    bool following() const {return active() && link_.role==ClockRole::Remote;}
    bool fault() const {return fault_;}
    RxFault faultReason() const {return faultReason_;}
    void receiveDepth(unsigned depth) {if (active()) rxStats_.depth(depth);}
    const ble_midi::RxDiagnostics::Stats& receiveStats() const {return rxStats_.stats;}
    uint32_t receiveEpoch() const {return receiveEpoch_;}
    uint32_t connectionEpoch() const {return link_.epoch;}
    OwnerStatus status() const {
        return {active()?link_.epoch:0,notes_.keys(),notes_.voices(),notes_.dropped(),
                following()?follower_.estimatedBpm():0,uint8_t(follower_.state()),txArmed_,notes_.audible(),monitorOwner_.ack()};
    }
    bool held(unsigned channel,unsigned note) const {return notes_.held(channel,note);}

private:
    unsigned sampleRate_;
    ble_midi::RenderTimeline timeline_;
    Link link_{};
    ble_midi::RemoteNotes notes_;
    ble_midi::MonitorOwner monitorOwner_;
    ble_midi::Leader leader_;
    ble_midi::Follower follower_;
    ble_midi::RxDiagnostics rxStats_;
    uint32_t receiveEpoch_=0;
    RxFault faultReason_=RxFault::None;
    TimedOutput staged_[stageCapacity]{};
    unsigned stagedCount_=0;
    bool fault_=false,txArmed_=false;

    bool stage(Message message,unsigned frame) {
        if (!valid(message) || stagedCount_==stageCapacity) return false;
        const uint32_t due=timeline_.stamp(frame,sampleRate_);
        staged_[stagedCount_++]={link_.epoch,due,message};
        return true;
    }
    void clearFault(RxFault reason=RxFault::Other) {
        if (fault_) return;
        rxStats_.lost(reason);rxStats_.panic(notes_.keys(),notes_.voices());faultReason_=reason;
        notes_.reset(false);monitorOwner_.bind(0);txArmed_=false;
        stagedCount_=0;
        fault_=true;
        leader_.setLink(0,{});
    }
    template<class Engine,class Player>
    void fail(Engine& engine,Player& player,RxFault reason=RxFault::Other) {
        if (following()) {follower_.disconnect(engine);player.clear();}
        engine.midiLocalNotesSet(false);clearFault(reason);
    }
};

}
