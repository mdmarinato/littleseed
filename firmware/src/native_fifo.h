#pragma once

#ifndef __wasm__
#include "session.h"
#include <cstdint>
#include <array>
#include <atomic>
#include <cstring>
#include <type_traits>

namespace seed {

// Fixed-size, byte-copyable event for one native UI → audio-owner FIFO.
// No PCM or session bytes, dynamic pointer or storage operation in the event.
struct NativeEvent {
    enum class Kind : uint32_t { None, Save, Load, Take, TakeImport, TakeExport, TakeInspect, TakeCutInspect, TakeRouteInspect, TakeAudition, TakeAuditionCancel, TakeAnchorSnap
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO)
        ,SessionInspect, SessionInspectReserve, SessionInspectCancel
#endif
    };
    Kind kind = Kind::None;
    uint32_t epoch = 0;
    char line[lineCapacity]{};

    static bool console(NativeEvent& out, const char* text) noexcept {
        if (!text) return false;
        unsigned length = 0;
        while (length < lineCapacity && text[length]) ++length;
        if (length == lineCapacity) return false;
        NativeEvent event{};
        std::memcpy(event.line, text, length);
        out = event;
        return true;
    }
    static NativeEvent session(Kind kind) noexcept {
        NativeEvent event{};
        event.kind = kind;
        return event;
    }
    static NativeEvent take(uint32_t epoch) noexcept {
        NativeEvent event{};
        event.kind = Kind::Take;
        event.epoch = epoch;
        return event;
    }
    bool isSession() const noexcept { return kind == Kind::Save || kind == Kind::Load; }
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO)
    Session::InfoResult serviceSessionInfo(Terminal& terminal,const Session& session,Session::Info& info) const {
        if(kind!=Kind::SessionInspect) return Session::InfoResult::Invalid;
        return Session::inspectStopped(terminal,session.bytes,session.size,info);
    }
#endif
    bool isTakeInspect() const noexcept { return kind == Kind::TakeInspect || kind == Kind::TakeCutInspect || kind == Kind::TakeRouteInspect; }
    bool isQueuedTake() const noexcept { return kind == Kind::TakeImport || kind == Kind::TakeExport; }

    // Owner only. UI owns the session stream before enqueue / after ACK.
    // Session save/load is deliberately separate from take transfer bytes.
    template<typename Player>
    bool serviceSession(Terminal& terminal, Session& session, Player& player) const {
        if (!isSession()) return false;
        const bool success = kind == Kind::Save ? session.save(terminal) : session.load(terminal);
        if (success && kind == Kind::Load) player.clear();
        return success;
    }
};
static_assert(std::is_trivially_copyable<NativeEvent>::value, "Native FIFO must copy events by value");
static_assert(sizeof(NativeEvent) <= lineCapacity + 8, "Native FIFO must not carry PCM or session payload");

#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO)
// UI-task-only foreground intent. The one-flight session loan is released
// independently of presentation: an older inspection ACK must never clear
// a newer command's busy indicator or replace its feedback.
class SessionInfoForeground {
public:
    void admit() noexcept { foreground_=true; }
    void dismiss() noexcept { foreground_=false; }
    bool active() const noexcept { return foreground_; }
    bool complete(const char* finished,bool& busy,const char*& feedback) noexcept {
        const bool present=foreground_;
        dismiss();
        if(present) {feedback=finished;busy=false;}
        return present;
    }
private:
    bool foreground_=false;
};
// Owner-only lease. Reserve grants only actual stopped state. Once granted,
// all other events are rejected until the matching one-flight close; no
// elapsed-time release can race a UI flash read. Owner keeps rendering silence.
class SessionInfoReservation {
public:
    enum class Service : uint8_t { Pass, Rejected, Grant, Refuse, Complete, Cancelled };
    Service service(const NativeEvent& event,Terminal& terminal,const Session& session,
                    Session::Info& info,Session::InfoResult& result) noexcept {
        using K=NativeEvent::Kind;
        if(!held_) {
            if(event.kind==K::SessionInspectReserve) {
                const auto status=terminal.status();
                if(status.running || status.paused || !status.stopped) return Service::Refuse;
                held_=true;return Service::Grant;
            }
            if(event.kind==K::SessionInspect || event.kind==K::SessionInspectCancel) return Service::Rejected;
            return Service::Pass;
        }
        if(event.kind==K::SessionInspectCancel) {held_=false;return Service::Cancelled;}
        if(event.kind!=K::SessionInspect) return Service::Rejected;
        result=event.serviceSessionInfo(terminal,session,info);
        held_=false;return Service::Complete;
    }
    bool held() const noexcept { return held_; }
private:
    bool held_=false;
};

// UI-only state. Failed close enqueue retains the exact close operation and
// ownership until retry succeeds; no timeout or optimistic grant/return.
class SessionInfoExchange {
public:
    enum class Grant : uint8_t { Ignore, Refused, Read, Cancel };
    bool admit() noexcept { if(active()) return false;phase_=Phase::AwaitGrant;foreground_.admit();return true; }
    void dismiss() noexcept { foreground_.dismiss(); }
    Grant grant(bool accepted) noexcept {
        if(phase_!=Phase::AwaitGrant) return Grant::Ignore;
        phase_=accepted?Phase::Granted:Phase::Refused;
        return !accepted?Grant::Refused:foreground_.active()?Grant::Read:Grant::Cancel;
    }
    bool close(bool validBytes) noexcept {
        if(phase_!=Phase::Granted) return false;
        close_=validBytes?NativeEvent::Kind::SessionInspect:NativeEvent::Kind::SessionInspectCancel;
        phase_=Phase::Closing;return true;
    }
    template<class Push> bool retryClose(Push push) noexcept {
        if(phase_!=Phase::Closing || !push(NativeEvent::session(close_))) return false;
        phase_=Phase::AwaitClose;return true;
    }
    bool awaitingGrant() const noexcept {return phase_==Phase::AwaitGrant;}
    bool awaitingClose() const noexcept {return phase_==Phase::AwaitClose;}
    bool active() const noexcept {return phase_!=Phase::Idle;}
    bool complete(const char* finished,bool& busy,const char*& feedback) noexcept {
        if(phase_!=Phase::AwaitClose && phase_!=Phase::Refused) return false;
        phase_=Phase::Idle;
        return foreground_.complete(finished,busy,feedback);
    }
private:
    enum class Phase : uint8_t { Idle,AwaitGrant,Refused,Granted,Closing,AwaitClose };
    Phase phase_=Phase::Idle;
    NativeEvent::Kind close_=NativeEvent::Kind::SessionInspectCancel;
    SessionInfoForeground foreground_;
};
// UI-only explicit plain Stop intent. Match the console's case-sensitive
// whitespace grammar, not legacy destructive stop() or compound commands.
class SessionInfoStopIntent {
public:
    static constexpr char pendingMessage[]="Stop pending slot close";
    static constexpr char queuedMessage[]="Stop queued";
    static bool plainStop(const char* text) noexcept {
        while(*text==' ' || *text=='\t') ++text;
        if(std::strncmp(text,"stop",4)) return false;
        text+=4;
        while(*text==' ' || *text=='\t') ++text;
        return !*text;
    }
    void request() noexcept { pending_=true;foreground_=true; }
    void dismiss() noexcept { foreground_=false; }
    bool pending() const noexcept { return pending_; }
    bool queued(bool& busy,const char*& feedback) noexcept {
        pending_=false;
        const bool present=foreground_ && feedback==pendingMessage;
        dismiss();
        if(!present) return false;
        feedback=queuedMessage;busy=false;return true;
    }
private:
    bool pending_=false,foreground_=false;
};
#endif

// Portable SPSC rehearsal adapter. Exactly Capacity usable events; one
// extra ring slot distinguishes full from empty. One producer owns push,
// one consumer owns pop/empty; release/acquire publishes bytes and returns
// slot ownership without a mutex, allocation or unbounded wait. Not a
// replacement for the physical FreeRTOS queue until target qualification.
template<unsigned Capacity>
class NativeQueue {
    static_assert(Capacity > 0 && Capacity < 1024, "Bounded native queue capacity");
    static_assert(std::atomic<uint32_t>::is_always_lock_free, "Native queue indices must be lock-free");
public:
    NativeQueue() = default;
    NativeQueue(const NativeQueue&) = delete;
    NativeQueue& operator=(const NativeQueue&) = delete;
    bool push(const NativeEvent& event) noexcept {
        const auto write = write_.load(std::memory_order_relaxed);
        const auto next = advance(write);
        if (next == read_.load(std::memory_order_acquire)) return false;
        events_[write] = event;
        write_.store(next,std::memory_order_release);
        return true;
    }
    bool pop(NativeEvent& event) noexcept {
        const auto read = read_.load(std::memory_order_relaxed);
        if (read == write_.load(std::memory_order_acquire)) return false;
        event = events_[read];
        read_.store(advance(read),std::memory_order_release);
        return true;
    }
    bool empty() const noexcept {
        return read_.load(std::memory_order_relaxed) == write_.load(std::memory_order_acquire);
    }
private:
    static uint32_t advance(uint32_t index) noexcept {
        return index == Capacity ? 0 : index+1;
    }
    std::array<NativeEvent,Capacity+1> events_{};
    std::atomic<uint32_t> read_{0}, write_{0};
};

} // namespace seed
#endif
