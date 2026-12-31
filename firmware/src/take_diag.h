#pragma once
#ifndef __wasm__
#include "queued_take.h"

namespace seed {

// UI-owned diagnostic counters only. Owner supplies elapsed copy/validation
// time in the ACK; it never queries heap or touches this object.
struct TakeQueueDiag {
    uint32_t sent=0,full=0,acked=0,stale=0;
    uint32_t lastOwnerUs=0,maxOwnerUs=0,lastRoundtripUs=0,maxRoundtripUs=0;
    uint32_t pendingEpoch=0,pendingSince=0;
    NativeEvent::Kind pendingKind=NativeEvent::Kind::None;

    static void bump(uint32_t& n) { if (n!=UINT32_MAX) ++n; }
    void attempt(const NativeEvent& event,bool accepted,uint32_t now) {
        if (!event.isQueuedTake() || !event.epoch) return;
        if (!accepted) { bump(full); return; }
        // The owner's one-flight protocol guarantees no second accepted
        // event while pending. Never overwrite diagnostic ownership.
        if (pendingEpoch) { bump(stale); return; }
        bump(sent); pendingEpoch=event.epoch; pendingKind=event.kind; pendingSince=now;
    }
    bool acknowledge(const QueuedTakeAck& ack,bool released,uint32_t now) {
        if (!released || !pendingEpoch || ack.epoch!=pendingEpoch || ack.kind!=pendingKind) {
            bump(stale); return false;
        }
        bump(acked);
        lastOwnerUs=ack.serviceMicros;
        lastRoundtripUs=now-pendingSince;
        if (lastOwnerUs>maxOwnerUs) maxOwnerUs=lastOwnerUs;
        if (lastRoundtripUs>maxRoundtripUs) maxRoundtripUs=lastRoundtripUs;
        pendingEpoch=0; pendingKind=NativeEvent::Kind::None;
        return true;
    }
    uint32_t pendingAge(uint32_t now) const { return pendingEpoch ? now-pendingSince : 0; }
};

struct TakeHeapSample {
    uint32_t free=0,largest=0,minimum=0;
};
struct TakeIoDiag {
    enum class Action { None, Check, List, Load };
    Action action=Action::None;
    TakeStorage::Result result=TakeStorage::Result::NotAttempted;
    uint32_t operations=0,lastUs=0,maxUs=0;
    TakeHeapSample before{},after{};

    // Explicit UI operation only; time excludes the heap sampling itself.
    // Reader returns real result (list success means scan completed, not
    // every slot valid). Never call an SD operation from the owner.
    template<typename Clock,typename Heap,typename Work>
    TakeStorage::Result measure(Action what,Clock&& clock,Heap&& heap,Work&& work) {
        before=heap();
        const uint32_t start=clock();
        const auto outcome=work();
        lastUs=uint32_t(clock())-start;
        after=heap();
        action=what; result=outcome;
        TakeQueueDiag::bump(operations);
        if (lastUs>maxUs) maxUs=lastUs;
        return outcome;
    }
    static const char* label(Action value) {
        switch (value) {
            case Action::Check: return "check";
            case Action::List: return "list";
            case Action::Load: return "load";
            default: return "none";
        }
    }
    static const char* label(TakeStorage::Result value) {
        using R=TakeStorage::Result;
        switch (value) {
            case R::Ok: return "OK";
            case R::Missing: return "missing";
            case R::Invalid: return "invalid";
            case R::Unavailable: return "unavailable";
            case R::IoError: return "read error";
            case R::NotAttempted: return "not tried";
            default: return "failed";
        }
    }
};
struct TakeDiag {
    TakeQueueDiag queue;
    TakeIoDiag io;
    TakeHeapSample current{};
    uint32_t capturedAt=0;
};
static_assert(sizeof(TakeDiag)<=160,"Diagnostic metadata only");
} // namespace seed
#endif
