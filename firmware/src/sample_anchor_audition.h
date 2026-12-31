#pragma once
#ifndef __wasm__
#include "native_fifo.h"
#include "sample_route_view.h"

namespace seed {

// The native audio owner may preview a completed live take only while fully
// stopped. Source bytes stay owner-local; this cursor is unrelated to tracks.
class SampleAnchorAudition {
public:
    enum class Parse { Pass, Invalid, Ready };
    struct Request {bool grain=false;uint8_t width=0;};
    static constexpr unsigned frames=2048,fade=64;
    static constexpr float gain=0.25f; // about -12 dB, before the existing speaker volume

    static Parse parse(const char* text,Request& out) {
        if (!text || std::strncmp(text,"sample audition",15)) return Parse::Pass;
        text+=15;
        if (*text!=' ') return Parse::Invalid;
        ++text;
        bool grain;
        if (!std::strncmp(text,"grain ",6)) {grain=true;text+=6;}
        else if (!std::strncmp(text,"slice ",6)) {grain=false;text+=6;}
        else return Parse::Invalid;
        if (*text<'0'||*text>'9') return Parse::Invalid;
        unsigned width=0;
        do {
            width=width*10u+unsigned(*text++-'0');
            if (width>100) return Parse::Invalid;
        } while (*text>='0'&&*text<='9');
        if (*text) return Parse::Invalid;
        out={grain,uint8_t(width)};return Parse::Ready;
    }
    static bool eligible(const Terminal& engine,unsigned rate) {
        const auto status=engine.status();
        return rate==Sampler::wavRate && status.stopped && !status.running && !status.paused && !status.queued &&
               engine.sampler().usingTake() && !engine.sampler().recording();
    }
    static bool event(Request request,uint32_t expectedRevision,NativeEvent& out) {
        if (request.width>100) return false;
        NativeEvent e{};
        e.kind=NativeEvent::Kind::TakeAudition;
        e.epoch=expectedRevision;
        e.line[0]=request.grain?'G':'S';
        e.line[1]=char(request.width);
        out=e;return true;
    }
    static NativeEvent cancelEvent(uint32_t ticket) {
        NativeEvent e{};e.kind=NativeEvent::Kind::TakeAuditionCancel;e.epoch=ticket;return e;
    }
    bool active() const {return remaining_!=0;}
    void cancel() {remaining_=0;cursor_=0;}
    enum class Service { Pass, Armed, Refused, Cancelled, Ignored };
    Service ownerEvent(const Terminal& engine,const NativeEvent& e,uint32_t revision,unsigned rate) {
        if (e.kind==NativeEvent::Kind::TakeAuditionCancel) {
            if (!active() || e.epoch!=ticket_)return Service::Ignored;
            cancel();return Service::Cancelled;
        }
        cancel();
        if (e.kind!=NativeEvent::Kind::TakeAudition) return Service::Pass;
        return arm(engine,e,revision,rate)?Service::Armed:Service::Refused;
    }
    bool arm(const Terminal& engine,const NativeEvent& e,uint32_t revision,unsigned rate) {
        cancel();
        if (e.kind!=NativeEvent::Kind::TakeAudition || e.epoch!=revision ||
            (e.line[0]!='G' && e.line[0]!='S') || uint8_t(e.line[1])>100 ||
            !eligible(engine,rate)) return false;
        for (unsigned i=2;i<sizeof e.line;++i) if (e.line[i]) return false;
        request_={e.line[0]=='G',uint8_t(e.line[1])};ticket_=e.epoch;
        remaining_=frames;return true;
    }
    // Render into the audio owner's existing block, not a secondary voice,
    // sampler or buffer. Do not call Player/Terminal rendering on this block.
    template<unsigned N>
    bool render(const Terminal& engine,int16_t (&block)[N],unsigned rate) {
        if (!active()) return false;
        if (!eligible(engine,rate)) {cancel();return false;}
        for (unsigned i=0;i<N;++i) {
            if (!remaining_) {block[i]=0;continue;}
            const unsigned elapsed=frames-remaining_;
            const unsigned tail=remaining_-1;
            const unsigned edge=elapsed<tail?elapsed:tail;
            const float envelope=edge<fade?float(edge)/fade:1.0f;
            const float sample=engine.sampler().play(request_.grain,request_.width,cursor_,130.81278f/float(rate),rate);
            block[i]=int16_t(sample*gain*envelope*32767.0f);
            --remaining_;
        }
        return true;
    }
private:
    Request request_{};
    unsigned remaining_=0;
    float cursor_=0;
    uint32_t ticket_=0;
};
static_assert(sizeof(SampleAnchorAudition)<=16,"Anchor audition metadata only");

// UI-only revision/ack logic for a selected staged-map position. Does not
// retain or mutate the route view, PCM, owner engine or its staged pairs.
class SampleRouteAuditionUi {
public:
    enum class State { Idle, Pending, Rendering, Rendered, Refused, CancelQueued, Cancelled };
    enum class Side : uint8_t { Draft, Original };
    void open(uint32_t sourceRevision) {source_=sourceRevision;bound_=true;pending_=false;state_=State::Idle;side_=Side::Draft;width_=255;}
    State state() const {return state_;}
    Side side() const {return side_;}
    unsigned width() const {return width_;} // 255 = unknown/refused
    bool pending() const {return pending_;}
    bool sourceMatches(uint32_t source) const {return bound_ && source==source_;}
    template<class Send>
    bool request(const SampleRouteView& view,const MixerStatus& mixer,bool ready,
                 uint32_t revision,uint32_t sourceRevision,Send send,Side side=Side::Draft) {
        if (pending_) return false;
        side_=side;width_=255;
        const auto row=view.row();
        if (!sourceMatches(sourceRevision) || !ready || !view.positioning() || view.reviewing() ||
            view.source()!=Terminal::SampleRoutes::Source::Take || !view.routeCurrent(mixer) ||
            (row.osc!=6 && row.osc!=7)) {state_=State::Refused;return false;}
        unsigned position=view.position();
        if (side_==Side::Original && !view.originalAnchorWidth(position)) {
            state_=State::Refused;return false;
        }
        width_=uint8_t(position);
        NativeEvent e{};
        if (!SampleAnchorAudition::event({row.osc==6,width_},revision,e) || !send(e)) {
            state_=State::Refused;return false;
        }
        ticket_=revision;pending_=true;state_=State::Pending;return true;
    }
    template<class Send>
    bool cancel(Send send) {
        if (!pending_ || state_==State::CancelQueued)return true;
        if (!send(SampleAnchorAudition::cancelEvent(ticket_)))return false;
        state_=State::CancelQueued;return true;
    }
    void observe(uint32_t sourceRevision,uint32_t ticket,State reply) {
        if (!sourceMatches(sourceRevision)) {
            // Route ACK may arrive before the corresponding ScreenState.
            // Ignore older display snapshots, including uint32 revision wrap.
            if (bound_ && int32_t(sourceRevision-source_)>0) {
                pending_=false;state_=state_==State::CancelQueued || state_==State::Cancelled?State::Cancelled:State::Refused;
            }
            return;
        }
        if (!pending_) return;
        if (ticket!=ticket_)return;
        if (reply==State::Rendering && state_!=State::CancelQueued)state_=reply;
        if (reply==State::Rendered || reply==State::Refused || reply==State::Cancelled) {
            const bool cancelling=state_==State::CancelQueued;
            pending_=false;state_=cancelling?State::Cancelled:reply;
        }
    }
    // A successfully queued ordinary owner command (e.g. Stop) is itself
    // the preview cancellation. Never reserve an extra FIFO slot for it.
    void ownerCommandQueued() {state_=pending_?State::CancelQueued:State::Idle;}
    void dismiss() {if (!pending_)state_=State::Idle;}
private:
    uint32_t source_=0,ticket_=0;
    State state_=State::Idle;
    bool bound_=false,pending_=false;
    Side side_=Side::Draft;
    uint8_t width_=255;
};
static_assert(sizeof(SampleRouteAuditionUi)<=16,"Audition UI metadata only");
}
#endif
