#pragma once
#ifndef __wasm__
#include "native_fifo.h"
#include "take_browser.h"

namespace seed {

struct LiveCutQuery {
    uint16_t start=0,end=0,radius=0;
    bool valid() const { return start<end && end<=Sampler::size && radius<=Sampler::CutPoints::maxRadius; }
    bool matches(LiveCutQuery q) const { return start==q.start && end==q.end && radius==q.radius; }
};
struct LiveCutInfo {
    LiveCutQuery query{};
    uint16_t start=0,end=0;
    int16_t startBefore=0,startAfter=0,endBefore=0,endAfter=0;
    uint16_t flags=0; // bit 0 start crossing, bit 1 end crossing; no bool payload
    static LiveCutInfo from(const Sampler::CutPoints& p) {
        return {{uint16_t(p.start.requested),uint16_t(p.end.requested),uint16_t(p.radius)},
                uint16_t(p.start.frame),uint16_t(p.end.frame),p.start.before,p.start.after,
                p.end.before,p.end.after,uint16_t((p.start.crossing?1:0)|(p.end.crossing?2:0))};
    }
    bool valid(LiveCutQuery expected) const {
        if (!query.valid() || !query.matches(expected) || flags>3 || start>=end || end>Sampler::size) return false;
        const unsigned middle=query.start+(query.end-query.start-1)/2;
        if (start>middle || end<=middle) return false;
        auto check=[&](unsigned frame,unsigned requested,int16_t before,int16_t after,bool crossed) {
            const unsigned distance=frame>requested ? frame-requested : requested-frame;
            if (distance>query.radius || (!crossed && frame!=requested)) return false;
            if ((!frame && before) || (frame==Sampler::size && after)) return false;
            const bool crossing=!frame ? !after : frame==Sampler::size ? !before :
                                !before || !after || ((before<0)!=(after<0));
            return crossed==crossing;
        };
        return check(start,query.start,startBefore,startAfter,flags&1) &&
               check(end,query.end,endBefore,endAfter,flags&2);
    }
};
static_assert(sizeof(LiveCutInfo)<=24,"Only boundary metadata");

// Separate by-value result, shared length-one ACK queue for view or cut.
// No PCM loan, pointer or direct owner/UI reads; same command FIFO ordering.
struct LiveTakeAck {
    uint32_t epoch=0;
    NativeEvent::Kind kind=NativeEvent::Kind::None;
    Terminal::TakeResult result=Terminal::TakeResult::Invalid;
    Sampler::TakeEnvelope envelope{};
    LiveCutInfo cut{};
    Terminal::SampleRoutes routes{};
    uint32_t serviceMicros=0; // owner inspection only, excludes ACK send
    uint32_t ownerSourceRevision=0; // route snapshot identity; filled by native owner
};
static_assert(std::is_trivially_copyable<LiveTakeAck>::value && sizeof(LiveTakeAck)<=244,
              "Live ACK must remain bounded metadata");

class LiveTakeUi {
public:
    enum class Code { Pass, Usage, Queued, Pending, Full, Ready, CutReady, RoutesReady, Busy, Incomplete, WrongRate, Invalid, Stale, Fault, Exhausted };
    bool active() const noexcept { return pending_!=0; }
    template<typename Enqueue>
    Code submit(const char* text,Enqueue&& enqueue) noexcept {
        if (!text) return Code::Pass;
        unsigned n=0;
        while (n<lineCapacity && text[n]) ++n;
        if (n==lineCapacity) return Code::Usage;
        const char* end=text+n;
        auto blank=[](char c){return c==' ' || c=='\t';};
        struct Token {
            const char* text;
            unsigned size;
            bool is(const char* value) const { return size==std::strlen(value) && !std::memcmp(text,value,size); }
        };
        auto next=[&]() {
            while (text<end && blank(*text)) ++text;
            const char* begin=text;
            while (text<end && !blank(*text)) ++text;
            return Token{begin,unsigned(text-begin)};
        };
        if (!next().is("sample") || !next().is("live")) return Code::Pass;
        const auto command=next();
        LiveCutQuery query{};
        auto kind=NativeEvent::Kind::TakeInspect;
        if (command.is("cut")) {
            uint16_t values[3]{};
            for (auto& v:values) {
                const auto t=next();
                if (!t.size) return Code::Usage;
                unsigned number=0;
                for (unsigned i=0;i<t.size;++i) {
                    if (t.text[i]<'0' || t.text[i]>'9') return Code::Usage;
                    number=number*10+unsigned(t.text[i]-'0');
                    if (number>Sampler::size) return Code::Usage;
                }
                v=uint16_t(number);
            }
            query={values[0],values[1],values[2]};
            if (!query.valid()) return Code::Usage;
            kind=NativeEvent::Kind::TakeCutInspect;
        } else if (command.is("routes")) kind=NativeEvent::Kind::TakeRouteInspect;
        else if (!command.is("view")) return Code::Usage;
        if (next().size) return Code::Usage;
        if (active()) return Code::Pending;
        if (next_==UINT32_MAX) return Code::Exhausted;
        NativeEvent event=NativeEvent::take(++next_);
        event.kind=kind;
        if (kind==NativeEvent::Kind::TakeCutInspect) std::memcpy(event.line,&query,sizeof query);
        pending_=event.epoch; kind_=kind; query_=query;
        if (enqueue(event)) return Code::Queued;
        pending_=0; kind_=NativeEvent::Kind::None;
        return Code::Full;
    }
    Code collect(const LiveTakeAck& ack,Sampler::TakeEnvelope& envelope,LiveCutInfo& cut,Terminal::SampleRoutes& routes) noexcept {
        if (!active() || ack.epoch!=pending_ || ack.kind!=kind_) return Code::Stale;
        Code result=Code::Fault;
        switch (ack.result) {
            case Terminal::TakeResult::Ok:
                if (kind_==NativeEvent::Kind::TakeCutInspect) {
                    if (!ack.cut.valid(query_)) return Code::Fault;
                    cut=ack.cut; result=Code::CutReady;
                } else if (kind_==NativeEvent::Kind::TakeRouteInspect) {
                    if (!ack.routes.valid()) return Code::Fault;
                    routes=ack.routes; result=Code::RoutesReady;
                } else {
                    if (!ack.envelope.valid()) return Code::Fault;
                    envelope=ack.envelope; result=Code::Ready;
                }
                break;
            case Terminal::TakeResult::Busy: result=Code::Busy; break;
            case Terminal::TakeResult::Incomplete: result=Code::Incomplete; break;
            case Terminal::TakeResult::WrongRate: result=Code::WrongRate; break;
            case Terminal::TakeResult::Invalid: result=Code::Invalid; break;
            default: return Code::Fault;
        }
        pending_=0; kind_=NativeEvent::Kind::None;
        return result;
    }
    Code collect(const LiveTakeAck& ack,Sampler::TakeEnvelope& envelope,LiveCutInfo& cut) noexcept {
        Terminal::SampleRoutes ignored{};
        return collect(ack,envelope,cut,ignored);
    }
    Code collect(const LiveTakeAck& ack,Sampler::TakeEnvelope& envelope) noexcept {
        LiveCutInfo ignored{};
        return collect(ack,envelope,ignored);
    }
    static const char* message(Code code) {
        switch(code) {
            case Code::Pass: return nullptr;
            case Code::Usage: return "Live view/routes/cut START END RADIUS";
            case Code::Queued: case Code::Pending: return "Waiting for live view";
            case Code::Full: return "Queue full. Retry live view";
            case Code::Ready: return "Live snapshot ready";
            case Code::CutReady: return "Live cut points ready";
            case Code::RoutesReady: return "Sample routing ready";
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
    NativeEvent::Kind kind_=NativeEvent::Kind::None;
    LiveCutQuery query_{};
};

class LiveTakeOwner {
public:
    enum class Result { Pass, Stale, Acked, AckFailed };
    template<typename Clock,typename Send>
    Result serviceTimed(const Terminal& engine,const NativeEvent& event,Clock&& clock,Send&& send,uint32_t ownerSourceRevision=0) noexcept {
        if (!event.isTakeInspect()) return Result::Pass;
        if (!event.epoch || event.epoch<=last_) return Result::Stale;
        last_=event.epoch;
        const uint32_t start=clock();
        LiveTakeAck ack{};
        ack.epoch=event.epoch; ack.kind=event.kind;ack.ownerSourceRevision=ownerSourceRevision;
        if (event.kind==NativeEvent::Kind::TakeCutInspect) {
            LiveCutQuery query{};
            std::memcpy(&query,event.line,sizeof query);
            if (query.valid()) {
                Sampler::CutPoints cuts{};
                ack.result=engine.inspectCutPoints(cuts,query.start,query.end,query.radius);
                if (ack.result==Terminal::TakeResult::Ok) ack.cut=LiveCutInfo::from(cuts);
            }
        } else if (event.kind==NativeEvent::Kind::TakeRouteInspect) {
            ack.result=engine.inspectSampleRoutes(ack.routes);
        } else {
            // One bounded scan on owner between blocks; no heap, I/O or wait.
            ack.result=engine.inspectTakeEnvelope(ack.envelope);
        }
        ack.serviceMicros=uint32_t(clock())-start;
        return send(ack) ? Result::Acked : Result::AckFailed;
    }
    template<typename Send>
    Result service(const Terminal& engine,const NativeEvent& event,Send&& send) noexcept {
        return serviceTimed(engine,event,[]() noexcept { return uint32_t(0); },static_cast<Send&&>(send));
    }
private:
    uint32_t last_=0;
};
} // namespace seed
#endif
