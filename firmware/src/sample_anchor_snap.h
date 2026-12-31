#pragma once
#ifndef __wasm__
#include "sample_anchor_audition.h"

namespace seed {

// Bounded read-only owner search. Width is the actual native integer grid;
// Grain's first audible read is its second overlap head at anchor+640.
class SampleAnchorSnap {
public:
    static constexpr unsigned radiusWidths=4,nearZero=512;
    enum class Result : uint8_t { Refused, NoCrossing, Found };
    struct Query {uint32_t sourceRevision=0;uint8_t osc=0,width=0;uint16_t reserved=0;};
    struct Ack {
        uint32_t ticket=0,completedRevision=0,sourceRevision=0;
        Result result=Result::Refused;
        uint8_t osc=0,requestedWidth=0,width=0;
        uint16_t anchor=0,probe=0;
        int16_t before=0,after=0;
    };
    static unsigned probeFrame(unsigned osc,unsigned width) {
        const unsigned anchor=SampleRouteView::anchor(osc,width);
        return anchor+(osc==6?640u:0u);
    }
    static unsigned magnitude(int16_t sample) {
        return unsigned(sample<0?-int(sample):int(sample));
    }
    static bool crossing(unsigned frame,int16_t before,int16_t after) {
        return frame==0 ? before==0 && after==0 :
            !before || !after || ((before<0)!=(after<0));
    }
    static unsigned distance(unsigned a,unsigned b) {return a>b?a-b:b-a;}
    static bool event(Query q,uint32_t revision,NativeEvent& out) {
        if ((q.osc!=6 && q.osc!=7) || q.width>100 || q.reserved)return false;
        NativeEvent e{};e.kind=NativeEvent::Kind::TakeAnchorSnap;e.epoch=revision;
        std::memcpy(e.line,&q,sizeof q);out=e;return true;
    }
    static Ack inspect(const Terminal& engine,const NativeEvent& event,uint32_t revision,uint32_t sourceRevision,unsigned rate) {
        Ack ack{};ack.ticket=event.epoch;ack.completedRevision=revision+1;ack.sourceRevision=sourceRevision;
        Query q{};std::memcpy(&q,event.line,sizeof q);
        ack.osc=q.osc;ack.requestedWidth=q.width;
        if (event.kind!=NativeEvent::Kind::TakeAnchorSnap || event.epoch!=revision ||
            q.sourceRevision!=sourceRevision || q.reserved || q.width>100 ||
            (q.osc!=6 && q.osc!=7) || !SampleAnchorAudition::eligible(engine,rate))return ack;
        for(unsigned i=sizeof q;i<sizeof event.line;++i)if(event.line[i])return ack;
        ack.result=Result::NoCrossing;
        const unsigned lo=q.width>radiusWidths?q.width-radiusWidths:0;
        const unsigned hi=q.width+radiusWidths<100?q.width+radiusWidths:100;
        unsigned best=nearZero+1,bestDistance=radiusWidths+1;
        for(unsigned width=lo;width<=hi;++width) {
            const unsigned probe=probeFrame(q.osc,width);
            Sampler::CutPoints points{};
            // Radius zero means exactly the representable frame; an arbitrary
            // crossing elsewhere cannot be rounded back to a width.
            if (probe>=Sampler::size ||
                engine.inspectCutPoints(points,probe,probe+1,0)!=Terminal::TakeResult::Ok ||
                points.start.frame!=probe)return Ack{ack.ticket,ack.completedRevision,ack.sourceRevision};
            const unsigned level=magnitude(points.start.after),delta=distance(width,q.width);
            if (!points.start.crossing || !crossing(probe,points.start.before,points.start.after) ||
                level>nearZero || level>best || (level==best && delta>=bestDistance))continue;
            best=level;bestDistance=delta;ack.result=Result::Found;ack.width=uint8_t(width);
            ack.anchor=uint16_t(SampleRouteView::anchor(q.osc,width));ack.probe=uint16_t(probe);
            ack.before=points.start.before;ack.after=points.start.after;
        }
        return ack;
    }
    static bool validFound(const Ack& a,unsigned osc,unsigned width) {
        return a.result==Result::Found && a.osc==osc && a.requestedWidth==width && a.width<=100 &&
            distance(a.width,width)<=radiusWidths && a.anchor==SampleRouteView::anchor(osc,a.width) &&
            a.probe==probeFrame(osc,a.width) && a.probe<Sampler::size &&
            crossing(a.probe,a.before,a.after) && magnitude(a.after)<=nearZero;
    }
};
static_assert(std::is_trivially_copyable<SampleAnchorSnap::Ack>::value &&
              sizeof(SampleAnchorSnap::Ack)<=24,"Anchor snap ACK metadata only");

class SampleAnchorSnapUi {
public:
    enum class State { Idle, Pending, Found, NoCrossing, Refused };
    bool pending() const {return pending_;}
    State state() const {return state_;}
    void dismiss() {wantApply_=false;state_=State::Idle;} // outstanding ACK still drained
    template<class Send>
    bool request(const SampleRouteView& view,const MixerStatus& mixer,bool ready,bool sourceMatches,
                 uint32_t revision,uint32_t sourceRevision,Send send) {
        if(pending_)return false;
        const auto row=view.row();
        if(!ready || !sourceMatches || !view.positioning() || view.reviewing() || view.stepBlocked() ||
           view.source()!=Terminal::SampleRoutes::Source::Take || !view.routeCurrent(mixer)) {
            state_=State::Refused;return false;
        }
        NativeEvent event{};
        if(!SampleAnchorSnap::event({sourceRevision,row.osc,uint8_t(view.position()),0},revision,event) || !send(event)){
            state_=State::Refused;return false;
        }
        source_=sourceRevision;ticket_=revision;channel_=uint8_t(view.channel());step_=uint8_t(view.step());
        osc_=row.osc;width_=uint8_t(view.position());
        pending_=wantApply_=true;state_=State::Pending;return true;
    }
    // Return true only when a foreground ACK actually owns the current
    // editor feedback. Draining stale/hidden replies must not clear a
    // later command's queue-busy message or modify a retained local view.
    bool collect(const SampleAnchorSnap::Ack& a,SampleRouteView& view,uint32_t revision,uint32_t sourceRevision,bool activeEditor) {
        if(!pending_ || a.ticket!=ticket_)return false;
        pending_=false;
        if(!wantApply_ || !activeEditor) {dismiss();return false;}
        wantApply_=false;
        if(a.sourceRevision!=source_ || sourceRevision!=source_ || revision!=a.completedRevision ||
           !view.positioning() || view.reviewing() || view.stepBlocked() || view.channel()!=channel_ ||
           view.step()!=step_ || view.row().osc!=osc_ || view.position()!=width_ ||
           a.osc!=osc_ || a.requestedWidth!=width_) {state_=State::Refused;return false;}
        if(a.result==SampleAnchorSnap::Result::NoCrossing) {state_=State::NoCrossing;return true;}
        if(!SampleAnchorSnap::validFound(a,osc_,width_) || !view.setDraftPosition(a.width)) {
            state_=State::Refused;return true;
        }
        state_=State::Found;return true;
    }
private:
    uint32_t source_=0,ticket_=0;
    State state_=State::Idle;
    uint8_t channel_=0,step_=0,osc_=0,width_=0;
    bool pending_=false,wantApply_=false;
};
static_assert(sizeof(SampleAnchorSnapUi)<=24,"Anchor snap UI metadata only");

// Shared UI lifecycle for deliberate nonkeyboard actions. Stop is itself
// an owner event: if the real Stop cannot be queued, do not claim it or
// consume another FIFO slot on a separate audition cancellation.
template<class SendStop>
bool stopSampleEditor(SampleAnchorSnapUi& snap,SampleRouteAuditionUi& audition,SendStop sendStop) {
    snap.dismiss();
    if(!sendStop())return false;
    audition.ownerCommandQueued();
    return true;
}
template<class SendCancel>
bool leaveSampleEditorForCommand(SampleAnchorSnapUi& snap,SampleRouteAuditionUi& audition,SendCancel sendCancel) {
    snap.dismiss();
    if(!audition.cancel(sendCancel))return false;
    audition.dismiss();
    return true;
}
}
#endif
