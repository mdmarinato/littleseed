#pragma once
#ifndef __wasm__
#include "queued_take.h"
#include "live_take_view.h"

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
        if (event.isQueuedTake()) recordAttempt(event,accepted,now);
    }
    void attemptLive(const NativeEvent& event,bool accepted,uint32_t now) {
        if (event.isTakeInspect()) recordAttempt(event,accepted,now);
    }
    bool acknowledge(const QueuedTakeAck& ack,bool released,uint32_t now) {
        return recordAck(ack.epoch,ack.kind,ack.serviceMicros,released,now);
    }
    bool acknowledgeLive(const LiveTakeAck& ack,bool released,uint32_t now) {
        return recordAck(ack.epoch,ack.kind,ack.serviceMicros,released,now);
    }
    uint32_t pendingAge(uint32_t now) const { return pendingEpoch ? now-pendingSince : 0; }
private:
    void recordAttempt(const NativeEvent& event,bool accepted,uint32_t now) {
        if (!event.epoch) return;
        if (!accepted) { bump(full); return; }
        // One-flight protocol: never overwrite diagnostic ownership.
        if (pendingEpoch) { bump(stale); return; }
        bump(sent); pendingEpoch=event.epoch; pendingKind=event.kind; pendingSince=now;
    }
    bool recordAck(uint32_t epoch,NativeEvent::Kind kind,uint32_t serviceMicros,bool released,uint32_t now) {
        if (!released || !pendingEpoch || epoch!=pendingEpoch || kind!=pendingKind) {
            bump(stale); return false;
        }
        bump(acked);
        lastOwnerUs=serviceMicros;
        lastRoundtripUs=now-pendingSince;
        if (lastOwnerUs>maxOwnerUs) maxOwnerUs=lastOwnerUs;
        if (lastRoundtripUs>maxRoundtripUs) maxRoundtripUs=lastRoundtripUs;
        pendingEpoch=0; pendingKind=NativeEvent::Kind::None;
        return true;
    }
};

// Live metadata diagnostics are separate from the RAM PCM loan. Counts
// include completed guard rejections (never false success); malformed or
// stale ACK does not count as completion. All counters saturate.
struct LiveInspectDiag {
    struct Service {
        uint32_t completed=0,ok=0,lastUs=0,maxUs=0;
        void observe(const LiveTakeAck& ack) {
            TakeQueueDiag::bump(completed);
            if (ack.result==Terminal::TakeResult::Ok) TakeQueueDiag::bump(ok);
            lastUs=ack.serviceMicros;
            if (lastUs>maxUs) maxUs=lastUs;
        }
    };
    TakeQueueDiag queue;
    Service view,cut,route;
    uint32_t rejected=0;
    void attempt(const NativeEvent& event,bool accepted,uint32_t now) {
        queue.attemptLive(event,accepted,now);
    }
    bool acknowledge(const LiveTakeAck& ack,bool released,uint32_t now) {
        if (!queue.acknowledgeLive(ack,released,now)) return false;
        (ack.kind==NativeEvent::Kind::TakeCutInspect ? cut : ack.kind==NativeEvent::Kind::TakeRouteInspect ? route : view).observe(ack);
        if (ack.result!=Terminal::TakeResult::Ok) TakeQueueDiag::bump(rejected);
        return true;
    }
};
static_assert(sizeof(LiveInspectDiag)<=112,"Measurement metadata only");

struct TakeHeapSample {
    uint32_t free=0,largest=0,minimum=0;
};
struct TakeIoDiag {
    enum class Action { None, Check, List, Load, Plan };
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
            case Action::Plan: return "plan";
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
            case R::Conflict: return "occupied";
            case R::Pending: return "staging";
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
