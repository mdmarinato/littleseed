#pragma once
#ifndef __wasm__
#include "native_fifo.h"
#include "take_browser.h"

namespace seed {

// Separate by-value metadata result. No PCM loan, pointer or shared owner/UI
// object; same command FIFO ordering as console and RAM import/export.
struct LiveTakeAck {
    uint32_t epoch=0;
    NativeEvent::Kind kind=NativeEvent::Kind::None;
    Terminal::TakeResult result=Terminal::TakeResult::Invalid;
    Sampler::TakeEnvelope envelope{};
};
static_assert(std::is_trivially_copyable<LiveTakeAck>::value && sizeof(LiveTakeAck)<=84,
              "Live view ACK must remain bounded metadata");

class LiveTakeUi {
public:
    enum class Code { Pass, Usage, Queued, Pending, Full, Ready, Busy, Incomplete, WrongRate, Invalid, Stale, Fault, Exhausted };
    bool active() const noexcept { return pending_!=0; }
    template<typename Enqueue>
    Code submit(const char* text,Enqueue&& enqueue) noexcept {
        if (!text) return Code::Pass;
        unsigned n=0;
        while (n<lineCapacity && text[n]) ++n;
        if (n==lineCapacity) return Code::Usage;
        const char* end=text+n;
        auto blank=[](char c){return c==' ' || c=='\t';};
        auto matchToken=[&](const char* expected) {
            while (text<end && blank(*text)) ++text;
            const char* begin=text;
            while (text<end && !blank(*text)) ++text;
            return unsigned(text-begin)==std::strlen(expected) && !std::memcmp(begin,expected,text-begin);
        };
        if (!matchToken("sample") || !matchToken("live")) return Code::Pass;
        if (!matchToken("view")) return Code::Usage;
        while (text<end && blank(*text)) ++text;
        if (text!=end) return Code::Usage;
        if (active()) return Code::Pending;
        if (next_==UINT32_MAX) return Code::Exhausted;
        NativeEvent event=NativeEvent::take(++next_);
        event.kind=NativeEvent::Kind::TakeInspect;
        pending_=event.epoch;
        if (enqueue(event)) return Code::Queued;
        pending_=0;
        return Code::Full;
    }
    Code collect(const LiveTakeAck& ack,Sampler::TakeEnvelope& envelope) noexcept {
        if (!active() || ack.epoch!=pending_ || ack.kind!=NativeEvent::Kind::TakeInspect) return Code::Stale;
        Code result=Code::Fault;
        switch (ack.result) {
            case Terminal::TakeResult::Ok:
                if (!ack.envelope.valid()) return Code::Fault;
                envelope=ack.envelope; result=Code::Ready; break;
            case Terminal::TakeResult::Busy: result=Code::Busy; break;
            case Terminal::TakeResult::Incomplete: result=Code::Incomplete; break;
            case Terminal::TakeResult::WrongRate: result=Code::WrongRate; break;
            case Terminal::TakeResult::Invalid: result=Code::Invalid; break;
            default: return Code::Fault;
        }
        pending_=0;
        return result;
    }
    static const char* message(Code code) {
        switch(code) {
            case Code::Pass: return nullptr;
            case Code::Usage: return "Use sample live view";
            case Code::Queued: case Code::Pending: return "Waiting for live view";
            case Code::Full: return "Queue full. Retry live view";
            case Code::Ready: return "Live snapshot ready";
            case Code::Busy: return "Stop before live view";
            case Code::Incomplete: return "No completed live take";
            case Code::WrongRate: return "Wrong take sample rate";
            case Code::Invalid: return "Invalid live take";
            case Code::Stale: return "Stale live ACK ignored";
            case Code::Exhausted: return "Live tickets exhausted";
            default: return "Live view protocol fault";
        }
    }
private:
    uint32_t next_=0,pending_=0;
};

class LiveTakeOwner {
public:
    enum class Result { Pass, Stale, Acked, AckFailed };
    template<typename Send>
    Result service(const Terminal& engine,const NativeEvent& event,Send&& send) noexcept {
        if (!event.isTakeInspect()) return Result::Pass;
        if (!event.epoch || event.epoch<=last_) return Result::Stale;
        last_=event.epoch;
        LiveTakeAck ack{};
        ack.epoch=event.epoch; ack.kind=event.kind;
        // One bounded scan on owner between blocks; no heap, I/O or wait.
        ack.result=engine.inspectTakeEnvelope(ack.envelope);
        return send(ack) ? Result::Acked : Result::AckFailed;
    }
private:
    uint32_t last_=0;
};
} // namespace seed
#endif
