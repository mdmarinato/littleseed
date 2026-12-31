#include "../firmware/src/sample_anchor_snap.h"
#include "../firmware/src/live_take_view.h"
#include "../firmware/src/library.h"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace {
using namespace seed;
using Snap=SampleAnchorSnap;
using UI=SampleAnchorSnapUi;
constexpr unsigned rate=Sampler::wavRate;

void write(TakeBuffer& wav,unsigned i,int16_t sample) {
    assert(i<Sampler::size);
    const auto raw=uint16_t(sample);wav[44+2*i]=uint8_t(raw);wav[45+2*i]=uint8_t(raw>>8);
}
TakeBuffer constant() {
    Sampler sampler;
    sampler.record();
    for(unsigned i=0;i<Sampler::size;++i)sampler.capture(0.6f);
    TakeBuffer wav{};
    assert(sampler.writeTakeWav(wav.data(),wav.size()));
    return wav;
}
void crossing(TakeBuffer& wav,unsigned frame,int16_t after) {
    assert(frame<Sampler::size);
    if(frame)write(wav,frame-1,-2000);
    write(wav,frame,after);
}
Snap::Ack inspect(Terminal& engine,unsigned osc,unsigned width,uint32_t revision=70,uint32_t source=12) {
    NativeEvent e{};
    assert(Snap::event({source,uint8_t(osc),uint8_t(width),0},revision,e));
    return Snap::inspect(engine,e,revision,source,rate);
}
void verifySource(Terminal& engine,const TakeBuffer& expected) {
    TakeBuffer after{};assert(engine.exportTake(after.data(),after.size())==Terminal::TakeResult::Ok && after==expected);
}
void matrix() {
    for(unsigned osc:{6u,7u}) {
        auto wav=constant();
        crossing(wav,Snap::probeFrame(osc,48),200);
        crossing(wav,Snap::probeFrame(osc,52),40);
        // This arbitrary near-zero crossing cannot be represented by a width.
        crossing(wav,Snap::probeFrame(osc,50)+2,0);
        if(osc==6)crossing(wav,SampleRouteView::anchor(osc,50),0);
        Terminal engine(rate);
        assert(engine.importTake(wav.data(),wav.size())==Terminal::TakeResult::Ok);
        assert(engine.submit("stop")==Reply::Stopped);
        auto ack=inspect(engine,osc,50);
        assert(Snap::validFound(ack,osc,50) && ack.width==52 && ack.after==40);
        assert(ack.anchor==SampleRouteView::anchor(osc,52));
        assert(ack.probe==ack.anchor+(osc==6?640:0));
        verifySource(engine,wav);
        // Equal retained level and distance select lower representable width.
        crossing(wav,Snap::probeFrame(osc,48),40);
        assert(engine.importTake(wav.data(),wav.size())==Terminal::TakeResult::Ok);
        ack=inspect(engine,osc,50);assert(ack.width==48 && Snap::validFound(ack,osc,50));
        verifySource(engine,wav);

        wav=constant();
        crossing(wav,Snap::probeFrame(osc,50)+2,0);
        crossing(wav,Snap::probeFrame(osc,51),20000); // real crossing, loud retained side
        assert(engine.importTake(wav.data(),wav.size())==Terminal::TakeResult::Ok);
        assert(inspect(engine,osc,50).result==Snap::Result::NoCrossing);
        verifySource(engine,wav);

        wav=constant();
        crossing(wav,Snap::probeFrame(osc,0),0);
        crossing(wav,Snap::probeFrame(osc,100),0);
        assert(engine.importTake(wav.data(),wav.size())==Terminal::TakeResult::Ok);
        ack=inspect(engine,osc,0);assert(ack.width==0 && Snap::validFound(ack,osc,0));
        ack=inspect(engine,osc,100);assert(ack.width==100 && Snap::validFound(ack,osc,100));
        verifySource(engine,wav);
        NativeEvent e{};
        assert(Snap::event({12,uint8_t(osc),100,0},70,e));
        assert(Snap::inspect(engine,e,71,12,rate).result==Snap::Result::Refused);
        assert(Snap::inspect(engine,e,70,13,rate).result==Snap::Result::Refused);
        assert(Snap::inspect(engine,e,70,12,rate+1).result==Snap::Result::Refused);
        e.line[255]=1;assert(Snap::inspect(engine,e,70,12,rate).result==Snap::Result::Refused);
        assert(!Snap::event({12,5,100,0},70,e) && !Snap::event({12,7,101,0},70,e));
    }
}
void actualDraft() {
    for(unsigned osc:{6u,7u}) {
        const char* scene=osc==6?"study D1":"study D3";
        auto wav=constant();crossing(wav,Snap::probeFrame(osc,52),40);
        Terminal engine(rate),control(rate);
        Player player,controlPlayer;
        assert(engine.importTake(wav.data(),wav.size())==Terminal::TakeResult::Ok);
        assert(control.importTake(wav.data(),wav.size())==Terminal::TakeResult::Ok);
        assert(player.submit(engine,scene)==Reply::PresetStarted);
        assert(controlPlayer.submit(control,scene)==Reply::PresetStarted);
        assert(inspect(engine,osc,50).result==Snap::Result::Refused); // playing
        assert(player.submit(engine,"pause")==Reply::Paused);
        assert(controlPlayer.submit(control,"pause")==Reply::Paused);
        assert(inspect(engine,osc,50).result==Snap::Result::Refused); // paused
        assert(player.submit(engine,"stop")==Reply::Stopped);
        assert(controlPlayer.submit(control,"stop")==Reply::Stopped);
        assert(player.submit(engine,"lock 5 4 width 20")==Reply::Updated);
        assert(controlPlayer.submit(control,"lock 5 4 width 20")==Reply::Updated);
        NativeQueue<4> fifo;
        auto enqueue=[&](const NativeEvent& e){return fifo.push(e);};
        uint32_t revision=50,source=13;
        LiveTakeUi liveUi;LiveTakeOwner liveOwner;
        assert(liveUi.submit("sample live routes",enqueue)==LiveTakeUi::Code::Queued);
        NativeEvent e{};LiveTakeAck liveAck{};
        assert(fifo.pop(e));
        assert(liveOwner.serviceTimed(engine,e,[]{return uint32_t(0);},
            [&](LiveTakeAck value){liveAck=value;return true;},source)==LiveTakeOwner::Result::Acked);
        Sampler::TakeEnvelope envelope{};LiveCutInfo cut{};Terminal::SampleRoutes routes{};
        assert(liveUi.collect(liveAck,envelope,cut,routes)==LiveTakeUi::Code::RoutesReady);
        SampleRouteView view;
        assert(view.open(routes) && view.select(5) && view.beginPosition() && view.row().osc==osc);
        assert(view.setDraftPosition(50) && view.stagePosition());
        unsigned char before[sizeof(StudioData)]{};
        std::memcpy(before,&engine.studio(),sizeof before);
        UI ui;
        auto request=[&](bool match=true) {
            return ui.request(view,engine.mixerStatus(),true,match,revision,source,enqueue);
        };
        assert(!request(false) && fifo.empty());
        while (view.step()<4)view.nudgeStep(true);
        assert(view.stepBlocked() && !request() && fifo.empty());
        while (view.step()>0)view.nudgeStep(false);
        assert(view.position()==50 && view.stagedHere());
        assert(view.setDraftPosition(10) && request() && fifo.pop(e));
        auto noCross=Snap::inspect(engine,e,revision++,source,rate);
        ui.collect(noCross,view,revision,source);
        assert(ui.state()==UI::State::NoCrossing && view.position()==10 && view.stagedCount()==1);
        assert(view.setDraftPosition(50));
        assert(request() && ui.pending() && !request());
        assert(fifo.pop(e) && e.kind==NativeEvent::Kind::TakeAnchorSnap);
        auto ack=Snap::inspect(engine,e,revision++,source,rate);
        assert(ack.width==52 && ack.completedRevision==revision);
        ui.collect(ack,view,revision,source);
        assert(ui.state()==UI::State::Found && view.position()==52 && view.stagedCount()==1);
        assert(view.beginReview());
        unsigned step=99,width=99;
        assert(view.reviewEntry(0,step,width) && step==0 && width==50); // stage untouched
        assert(view.editReviewEntry(0) && view.position()==50);
        // Editing/dismissing while a read-only query is in flight discards it.
        assert(request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        ui.dismiss();assert(view.setDraftPosition(49));
        ui.collect(ack,view,revision,source);
        assert(!ui.pending() && view.position()==49 && ui.state()==UI::State::Idle);
        assert(view.setDraftPosition(50) && request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        ui.collect(ack,view,revision+1,source); // newer ordinary owner command
        assert(ui.state()==UI::State::Refused && view.position()==50);
        assert(request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        auto corrupt=ack;corrupt.probe++;
        ui.collect(corrupt,view,revision,source);
        assert(ui.state()==UI::State::Refused && view.position()==50);
        assert(request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        ui.collect(ack,view,revision,source);
        assert(view.position()==52 && view.stagedCount()==1 && ui.state()==UI::State::Found);
        verifySource(engine,wav);
        assert(!std::memcmp(before,&engine.studio(),sizeof before));
        // The chosen width is exactly the dry audition oscillator index.
        SampleAnchorAudition owner;
        assert(SampleAnchorAudition::event({osc==6,uint8_t(view.position())},revision,e));
        assert(owner.ownerEvent(engine,e,revision++,rate)==SampleAnchorAudition::Service::Armed);
        float cursor=0;unsigned elapsed=0;
        while(owner.active()){
            int16_t block[256]{};assert(owner.render(engine,block,rate));
            for(auto sample:block){
                const unsigned edge=elapsed<SampleAnchorAudition::frames-1-elapsed?elapsed:SampleAnchorAudition::frames-1-elapsed;
                const float fade=edge<SampleAnchorAudition::fade?float(edge)/SampleAnchorAudition::fade:1.0f;
                const auto expected=int16_t(engine.sampler().play(osc==6,52,cursor,130.81278f/float(rate),rate)*0.25f*fade*32767);
                assert(sample==expected);++elapsed;
            }
        }
        verifySource(engine,wav);
        assert(player.submit(engine,"play")==Reply::Resumed);
        assert(controlPlayer.submit(control,"play")==Reply::Resumed);
        for(unsigned i=0;i<8;++i){
            int16_t a[256]{},b[256]{};
            player.render(engine,a);controlPlayer.render(control,b);assert(!std::memcmp(a,b,sizeof a));
        }
    }
}
}
int main(){
    matrix();actualDraft();
    std::puts("Anchor snap: exact representable Slice/Grain first-audible crossings, threshold/ties/edges/no-crossing guards, actual read-only owner and draft-only ACK, source and resumed PCM parity.");
}
