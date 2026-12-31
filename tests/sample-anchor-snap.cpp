#include "../firmware/src/sample_anchor_snap.h"
#include "../firmware/src/live_take_view.h"
#include "../firmware/src/library.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <array>
#include <tuple>
#include <algorithm>
#include <vector>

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
        ui.collect(noCross,view,revision,source,true);
        assert(ui.state()==UI::State::NoCrossing && view.position()==10 && view.stagedCount()==1);
        assert(view.setDraftPosition(50));
        assert(request() && ui.pending() && !request());
        assert(fifo.pop(e) && e.kind==NativeEvent::Kind::TakeAnchorSnap);
        auto ack=Snap::inspect(engine,e,revision++,source,rate);
        assert(ack.width==52 && ack.completedRevision==revision);
        ui.collect(ack,view,revision,source,true);
        assert(ui.state()==UI::State::Found && view.position()==52 && view.stagedCount()==1);
        assert(view.beginReview());
        unsigned step=99,width=99;
        assert(view.reviewEntry(0,step,width) && step==0 && width==50); // stage untouched
        assert(view.editReviewEntry(0) && view.position()==50);
        // Editing/dismissing while a read-only query is in flight discards it.
        assert(request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        ui.dismiss();assert(view.setDraftPosition(49));
        ui.collect(ack,view,revision,source,true);
        assert(!ui.pending() && view.position()==49 && ui.state()==UI::State::Idle);
        assert(view.setDraftPosition(50) && request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        ui.collect(ack,view,revision+1,source,true); // newer ordinary owner command
        assert(ui.state()==UI::State::Refused && view.position()==50);
        assert(request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        auto corrupt=ack;corrupt.probe++;
        ui.collect(corrupt,view,revision,source,true);
        assert(ui.state()==UI::State::Refused && view.position()==50);
        assert(request() && fifo.pop(e));
        ack=Snap::inspect(engine,e,revision++,source,rate);
        ui.collect(ack,view,revision,source,true);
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

void nonkeyboardLifecycle() {
    using A=SampleAnchorAudition;
    using AUI=SampleRouteAuditionUi;
    using S=AUI::State;
    auto wav=constant();crossing(wav,Snap::probeFrame(7,52),40);
    Terminal engine(rate);
    Player player;
    assert(engine.importTake(wav.data(),wav.size())==Terminal::TakeResult::Ok);
    assert(player.submit(engine,"study D3")==Reply::PresetStarted);
    assert(player.submit(engine,"stop")==Reply::Stopped);
    Terminal::SampleRoutes routes{};
    assert(engine.inspectSampleRoutes(routes)==Terminal::TakeResult::Ok);
    SampleRouteView view;
    assert(view.open(routes) && view.select(5) && view.beginPosition());
    assert(view.setDraftPosition(50) && view.stagePosition());
    uint32_t revision=73,source=16;
    UI snap;
    AUI audition;
    audition.open(source);
    NativeQueue<4> fifo;
    auto enqueue=[&](const NativeEvent& event){return fifo.push(event);};
    auto sendStop=[&](){NativeEvent event{};return NativeEvent::console(event,"stop") && fifo.push(event);};
    auto requestSnap=[&](){return snap.request(view,engine.mixerStatus(),true,true,revision,source,enqueue);};
    auto full=[&](){
        for(unsigned i=0;i<4;++i){NativeEvent item{};assert(NativeEvent::console(item,"mix") && fifo.push(item));}
    };
    auto drain=[&](){NativeEvent item{};while(fifo.pop(item)){};};
    auto exactDraft=[&](){
        assert(view.position()==50 && view.stagedCount()==1);
        verifySource(engine,wav);
    };

    // Owner already produced the read-only result, but UI has not consumed
    // it yet. A physical/emulated Stop with full FIFO must not apply the
    // now-dismissed snap or clear the Stop's unrelated busy indication.
    NativeEvent event{};
    assert(requestSnap() && fifo.pop(event));
    auto ack=Snap::inspect(engine,event,revision++,source,rate);
    assert(ack.width==52 && ack.completedRevision==revision);
    full();
    bool pageVisible=true;
    bool busy=!stopSampleEditor(snap,audition,sendStop);
    if(!busy)pageVisible=false;
    assert(pageVisible && busy && snap.pending() && snap.state()==UI::State::Idle);
    if(snap.collect(ack,view,revision,source,pageVisible))busy=false;
    assert(busy && pageVisible && !snap.pending());exactDraft();
    drain();

    // Real Stop admitted before the matching ACK reaches the UI. Even
    // before owner services Stop (same revision), hidden draft is untouched.
    assert(requestSnap() && fifo.pop(event));ack=Snap::inspect(engine,event,revision++,source,rate);
    pageVisible=true;busy=!stopSampleEditor(snap,audition,sendStop);
    if(!busy)pageVisible=false;
    assert(!busy && !pageVisible && !snap.collect(ack,view,revision,source,pageVisible));
    exactDraft();
    assert(fifo.pop(event) && !std::strcmp(event.line,"stop") && fifo.empty());
    assert(player.submit(engine,event.line)==Reply::Stopped);++revision;++source;
    audition.open(source);

    // Defensive visibility guard also catches a lifecycle caller which
    // forgot to dismiss. UART UI-only commands dismiss intent separately.
    assert(requestSnap() && fifo.pop(event));ack=Snap::inspect(engine,event,revision++,source,rate);
    assert(!snap.collect(ack,view,revision,source,false));exactDraft();
    assert(requestSnap() && fifo.pop(event));ack=Snap::inspect(engine,event,revision++,source,rate);
    busy=true;
    if(snap.collect(ack,view,revision+1,source,true))busy=false;
    assert(busy && snap.state()==UI::State::Refused);exactDraft();
    assert(requestSnap() && fifo.pop(event));ack=Snap::inspect(engine,event,revision++,source,rate);
    assert(leaveSampleEditorForCommand(snap,audition,enqueue) && fifo.empty());
    assert(!snap.collect(ack,view,revision,source,true));exactDraft();

    // A failed real Stop cannot claim the pending audition was cancelled.
    A owner;
    assert(audition.request(view,engine.mixerStatus(),true,revision,source,enqueue));
    assert(fifo.pop(event));
    const uint32_t ticket=revision++;
    assert(owner.ownerEvent(engine,event,ticket,rate)==A::Service::Armed);
    audition.observe(source,ticket,S::Rendering);
    int16_t block[256]{};
    assert(owner.render(engine,block,rate) && owner.active());
    full();
    assert(!stopSampleEditor(snap,audition,sendStop));
    assert(audition.pending() && audition.state()==S::Rendering && owner.active());
    // UART non-Stop cannot make a local edit if targeted cancel won't queue.
    assert(!leaveSampleEditorForCommand(snap,audition,enqueue) && audition.state()==S::Rendering);
    drain(); // test fixture releases unprocessed filler, not a hidden Stop
    assert(stopSampleEditor(snap,audition,sendStop) && audition.state()==S::CancelQueued);
    assert(fifo.pop(event) && !std::strcmp(event.line,"stop") && fifo.empty()); // only actual Stop, no extra cancel
    assert(owner.ownerEvent(engine,event,revision,rate)==A::Service::Pass && !owner.active());
    assert(player.submit(engine,event.line)==Reply::Stopped);++revision;++source;
    audition.observe(source,ticket,S::Idle);assert(audition.state()==S::Cancelled && !audition.pending());
    exactDraft();

    // A real non-Stop UART edit queues targeted cancel before any edit.
    audition.open(source);
    assert(audition.request(view,engine.mixerStatus(),true,revision,source,enqueue));
    assert(fifo.pop(event));
    const uint32_t uartTicket=revision++;
    assert(owner.ownerEvent(engine,event,uartTicket,rate)==A::Service::Armed);
    assert(leaveSampleEditorForCommand(snap,audition,enqueue));
    assert(fifo.pop(event) && event.kind==NativeEvent::Kind::TakeAuditionCancel && event.epoch==uartTicket);
    assert(owner.ownerEvent(engine,event,revision,rate)==A::Service::Cancelled && !owner.active());
    audition.observe(source,uartTicket,S::Cancelled);
    assert(audition.state()==S::Cancelled && !audition.pending());exactDraft();
    std::puts("Nonkeyboard Stop/UART lifecycle: full FIFO retains page/busy; accepted Stop only cancels owner, hidden/dismissed ACKs never mutate draft or clear unrelated busy.");
}

// Independent grid/PCM reference: do not call Snap::probeFrame,
// SampleRouteView::anchor, Snap::crossing or the owner cutpoint selector.
constexpr unsigned countFrames=8192;
unsigned referenceAnchor(unsigned osc,unsigned width) {
    return (osc==6?7039u:7168u)*width/100u;
}
unsigned referenceProbe(unsigned osc,unsigned width) {
    return referenceAnchor(osc,width)+(osc==6?640u:0u);
}
int16_t referenceRead(const TakeBuffer& bytes,unsigned frame) {
    assert(frame<countFrames);
    const int raw=int(bytes[44+2*frame])+256*int(bytes[45+2*frame]);
    return int16_t(raw>=32768?raw-65536:raw);
}
struct Expected {
    bool found=false;
    unsigned width=0,anchor=0,probe=0,level=0,distance=0;
    int16_t before=0,after=0;
};
Expected reference(const TakeBuffer& bytes,unsigned osc,unsigned requested) {
    Expected best{};
    for(unsigned w=0;w<=100;++w){
        const auto delta=unsigned(std::abs(int(w)-int(requested)));
        if(delta>4)continue;
        const unsigned probe=referenceProbe(osc,w);
        assert(probe<countFrames);
        const int16_t before=probe?referenceRead(bytes,probe-1):0,after=referenceRead(bytes,probe);
        const unsigned level=unsigned(std::abs(int(after)));
        const bool realCrossing=probe==0?after==0:
            (before==0 || after==0 || ((before<0)!=(after<0)));
        if(!realCrossing || level>512)continue;
        if(!best.found || std::make_tuple(level,delta,w)<std::make_tuple(best.level,best.distance,best.width))
            best={true,w,referenceAnchor(osc,w),probe,level,delta,before,after};
    }
    return best;
}
struct Totals {unsigned queries=0,found=0,none=0,zero=0,edge=0,refused=0,stale=0;};
void denseCase(const char* label,const TakeBuffer& input,Sampler::TakePlan plan,Totals& totals,bool expectNone=false) {
    unsigned scenarioFound=0;
    for(unsigned osc:{6u,7u}){
        Terminal engine(rate),control(rate);
        Player player,controlPlayer;
        assert(engine.importTakePlan(input.data(),input.size(),plan)==Terminal::TakeResult::Ok);
        assert(control.importTakePlan(input.data(),input.size(),plan)==Terminal::TakeResult::Ok);
        auto scene=osc==6?"study D1":"study D3";
        assert(player.submit(engine,scene)==Reply::PresetStarted);
        assert(controlPlayer.submit(control,scene)==Reply::PresetStarted);
        assert(player.submit(engine,"stop")==Reply::Stopped);
        assert(controlPlayer.submit(control,"stop")==Reply::Stopped);
        // Real owner snapshot includes a protected existing width lock.
        assert(player.submit(engine,"lock 5 4 width 20")==Reply::Updated);
        assert(controlPlayer.submit(control,"lock 5 4 width 20")==Reply::Updated);
        TakeBuffer ownerSource{};
        assert(engine.exportTake(ownerSource.data(),ownerSource.size())==Terminal::TakeResult::Ok);
        unsigned char studio[sizeof(StudioData)]{};
        std::memcpy(studio,&engine.studio(),sizeof studio);
        const auto status=engine.status();
        uint32_t sourceRevision=33,revision=100;
        NativeQueue<4> fifo;
        auto enqueue=[&](const NativeEvent& event){return fifo.push(event);};
        LiveTakeUi liveUi;LiveTakeOwner liveOwner;
        assert(liveUi.submit("sample live routes",enqueue)==LiveTakeUi::Code::Queued);
        NativeEvent query{};LiveTakeAck routeAck{};
        assert(fifo.pop(query));
        assert(liveOwner.serviceTimed(engine,query,[]{return uint32_t(0);},
            [&](LiveTakeAck ack){routeAck=ack;return true;},sourceRevision)==LiveTakeOwner::Result::Acked);
        Sampler::TakeEnvelope envelope{};LiveCutInfo cut{};Terminal::SampleRoutes routes{};
        assert(liveUi.collect(routeAck,envelope,cut,routes)==LiveTakeUi::Code::RoutesReady);
        assert(routeAck.ownerSourceRevision==sourceRevision);
        const auto mixer=engine.mixerStatus();
        for(unsigned w=0;w<=100;++w){
            const Expected expected=reference(ownerSource,osc,w);
            SampleRouteView view;
            assert(view.open(routes) && view.select(5) && view.beginPosition() && view.row().osc==osc);
            assert(view.setDraftPosition(w) && view.stagePosition());
            UI ui;
            assert(ui.request(view,mixer,true,true,revision,sourceRevision,enqueue));
            assert(fifo.pop(query));
            auto ack=Snap::inspect(engine,query,revision++,sourceRevision,rate);
            assert(ack.completedRevision==revision && ack.sourceRevision==sourceRevision && ack.osc==osc && ack.requestedWidth==w);
            ++totals.queries;
            if(expected.found){
                ++scenarioFound;++totals.found;totals.zero+=expected.level==0;
                totals.edge+=expected.width==0 || expected.width==100;
                assert(ack.result==Snap::Result::Found && ack.width==expected.width &&
                    ack.anchor==expected.anchor && ack.probe==expected.probe &&
                    ack.before==expected.before && ack.after==expected.after);
                // Actual oscillator output at its initial cursor must equal
                // the actual retained source sample, not an inferred crossing.
                float cursor=0;
                const float first=engine.sampler().play(osc==6,ack.width,cursor,
                                                        130.81278f/float(rate),rate);
                assert(first==float(expected.after)/32768.0f);
            } else {
                ++totals.none;assert(ack.result==Snap::Result::NoCrossing);
            }
            ui.collect(ack,view,revision,sourceRevision,true);
            assert(ui.state()==(expected.found?UI::State::Found:UI::State::NoCrossing));
            assert(view.position()==(expected.found?expected.width:w) && view.stagedCount()==1);
            // Every successful snap remains a local draft adjustment; the
            // original staged width is still exactly the staged user value.
            assert(view.beginReview());
            unsigned step=99,width=255;
            assert(view.reviewEntry(0,step,width) && step==0 && width==w);
            assert(view.editReviewEntry(0) && view.position()==w);

            if(w%17==0){
                // Actual owner refuses stale source/command revision and
                // malformed typed query, irrespective of PCM content.
                assert(Snap::event({sourceRevision,uint8_t(osc),uint8_t(w),0},revision,query));
                assert(Snap::inspect(engine,query,revision+1,sourceRevision,rate).result==Snap::Result::Refused);
                assert(Snap::inspect(engine,query,revision,sourceRevision+1,rate).result==Snap::Result::Refused);
                query.line[255]=1;
                assert(Snap::inspect(engine,query,revision,sourceRevision,rate).result==Snap::Result::Refused);
                totals.refused+=3;
                // Later owner revision rejects even an otherwise valid ACK;
                // a dismissed UI intent may not apply the old width.
                assert(ui.request(view,mixer,true,true,revision,sourceRevision,enqueue));
                assert(fifo.pop(query));
                ack=Snap::inspect(engine,query,revision++,sourceRevision,rate);
                ui.collect(ack,view,revision+1,sourceRevision,true);
                assert(ui.state()==UI::State::Refused && view.position()==w);
                assert(ui.request(view,mixer,true,true,revision,sourceRevision,enqueue));
                assert(fifo.pop(query));
                ack=Snap::inspect(engine,query,revision++,sourceRevision,rate);
                ui.dismiss();ui.collect(ack,view,revision,sourceRevision,true);
                assert(ui.state()==UI::State::Idle && view.position()==w);
                totals.stale+=2;
                if(expected.found){
                    assert(ui.request(view,mixer,true,true,revision,sourceRevision,enqueue));
                    assert(fifo.pop(query));
                    ack=Snap::inspect(engine,query,revision++,sourceRevision,rate);
                    ack.after=513; // cannot claim near-zero retained sample
                    ui.collect(ack,view,revision,sourceRevision,true);
                    assert(ui.state()==UI::State::Refused && view.position()==w);
                    ++totals.stale;
                }
                while(view.step()<4)view.nudgeStep(true);
                assert(view.stepBlocked() && !ui.request(view,mixer,true,true,revision,sourceRevision,enqueue) && fifo.empty());
                ++totals.refused;
            }
        }
        assert(!std::memcmp(studio,&engine.studio(),sizeof studio));
        verifySource(engine,ownerSource);
        const auto after=engine.status();
        assert(after.stopped==status.stopped && after.running==status.running && after.paused==status.paused &&
               after.queued==status.queued && after.bar==status.bar && after.beat==status.beat && after.hits==status.hits);
        assert(player.submit(engine,"play")==Reply::Resumed);
        assert(controlPlayer.submit(control,"play")==Reply::Resumed);
        for(unsigned i=0;i<8;++i){
            int16_t a[256]{},b[256]{};
            player.render(engine,a);controlPlayer.render(control,b);assert(!std::memcmp(a,b,sizeof a));
        }
    }
    if(expectNone)assert(scenarioFound==0);
    std::printf("%s: 202 grid requests, %u qualifying, source/staged and resumed PCM exact\n",label,scenarioFound);
}
TakeBuffer waveform(unsigned kind) {
    auto wav=constant();
    for(unsigned i=0;i<countFrames;++i) {
        int16_t value=0;
        switch(kind){
        case 0:value=32767;break;
        case 1:value=-32768;break;
        case 2:value=0;break;
        case 3:value=1;break;
        case 4:value=-1;break;
        case 5:value=(i&1)?32767:-32768;break;
        case 6:value=(i&1)?512:-512;break;
        case 7:value=(i&1)?513:-513;break;
        case 8:value=(i&1)?1:-1;break;
        default:value=int16_t(int((i*157u+i*i*13u)%65521u)-32760);break;
        }
        write(wav,i,value);
    }
    return wav;
}
TakeBuffer offGridOnly() {
    auto wav=waveform(0);std::array<bool,countFrames> grid{};
    for(unsigned osc:{6u,7u})for(unsigned w=0;w<=100;++w)grid[referenceProbe(osc,w)]=true;
    unsigned crossings=0;
    for(unsigned frame=3;frame+1<countFrames;frame+=37) {
        if(grid[frame-1] || grid[frame] || grid[frame+1])continue;
        write(wav,frame-1,-20);write(wav,frame,0);++crossings;
    }
    assert(crossings>100);return wav;
}
TakeBuffer gridFixture(unsigned osc) {
    auto wav=constant();
    const int16_t levels[]={0,1,511,512,513,32767};
    for(unsigned w=0;w<=100;++w) {
        const unsigned frame=referenceProbe(osc,w);
        const int16_t level=levels[w%6];
        const int16_t after=(w&1)?level:int16_t(-level);
        if(frame)write(wav,frame-1,(w%7==0)?after:(after<0?2000:-2000));
        write(wav,frame,after);
    }
    return wav;
}
void reliabilityMatrix() {
    Totals totals{};
    const char* names[]={"constant/+32767","constant/-32768","silent","constant/+1","constant/-1",
        "alternating/extremes","alternating/512","alternating/513","alternating/1","deterministic/dense"};
    for(unsigned kind=0;kind<10;++kind)
        denseCase(names[kind],waveform(kind),{},totals,kind==0||kind==1||kind==3||kind==4||kind==5||kind==7);
    denseCase("off-grid only",offGridOnly(),{},totals,true);
    denseCase("dense Slice grid",gridFixture(7),{},totals);
    denseCase("dense Grain grid",gridFixture(6),{},totals);
    const auto varied=waveform(9);
    using Plan=Sampler::TakePlan;
    for(unsigned len:{1u,31u,1025u}) {
        char label[40]{};
        std::snprintf(label,sizeof label,"logical crop/%u",len);
        denseCase(label,varied,{uint16_t(countFrames-len),uint16_t(countFrames),0,Plan::Mode::Crop,0},totals);
    }
    for(unsigned len:{3u,129u,1025u}) {
        char label[40]{};
        std::snprintf(label,sizeof label,"logical loop/%u",len);
        denseCase(label,varied,{uint16_t(countFrames-len),uint16_t(countFrames),uint16_t(len>3?7:0),Plan::Mode::Loop,0},totals);
    }
    assert(totals.queries==19u*202u && totals.found+totals.none==totals.queries);
    assert(totals.found && totals.none && totals.zero && totals.edge && totals.refused && totals.stale);
    std::printf("Snap reliability matrix PASS: %u requests, %u found (%u zero, %u edge), %u none, %u refused owner/locked, %u stale/dismissed/corrupt ACKs; independent source reference and resumed PCM exact.\n",
        totals.queries,totals.found,totals.zero,totals.edge,totals.none,totals.refused,totals.stale);
}
}
int main(){
    matrix();actualDraft();nonkeyboardLifecycle();reliabilityMatrix();
    std::puts("Anchor snap: exact representable Slice/Grain first-audible crossings, threshold/ties/edges/no-crossing guards, actual read-only owner and draft-only ACK, source and resumed PCM parity.");
}
