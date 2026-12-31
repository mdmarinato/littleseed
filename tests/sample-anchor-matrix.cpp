#include "../firmware/src/sample_anchor_audition.h"
#include "../firmware/src/queued_take.h"
#include "../firmware/src/library.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using namespace seed;
using A=SampleAnchorAudition;
using Event=NativeEvent;
using Plan=Sampler::TakePlan;
using R=Terminal::TakeResult;
constexpr unsigned rate=Sampler::wavRate;
constexpr unsigned size=Sampler::size;

TakeBuffer synthetic(unsigned kind) {
    Sampler sampler;
    sampler.record();
    for(unsigned i=0;i<size;++i)sampler.capture(0);
    TakeBuffer result{};
    assert(sampler.writeTakeWav(result.data(),result.size()));
    for(unsigned i=0;i<size;++i) {
        int sample=0;
        if(kind==0) {
            switch(i%11) {
            case 0:sample=-32768;break;
            case 1:sample=32767;break;
            case 2:sample=-1;break;
            case 3:sample=1;break;
            default:sample=int((i*157u+i*i*13u)%65521u)-32760;
            }
        } else if(kind==1)sample=-32768;
        else if(kind==2)sample=32767;
        const auto bits=uint16_t(sample);
        result[44+2*i]=uint8_t(bits);result[45+2*i]=uint8_t(bits>>8);
    }
    assert(Sampler::canonicalTakeWav(result.data(),result.size()));
    return result;
}
Plan crop(unsigned start,unsigned length,unsigned fade=0) {
    return {uint16_t(start),uint16_t(start+length),uint16_t(fade),Plan::Mode::Crop,0};
}
Plan loop(unsigned start,unsigned length,unsigned fade=0) {
    return {uint16_t(start),uint16_t(start+length),uint16_t(fade),Plan::Mode::Loop,0};
}
Plan normalize(unsigned percent) { return {0,0,0,Plan::Mode::Normalize,uint16_t(percent)}; }

// Independently evaluate the documented dry native oscillator from the
// exported owner bytes, with explicit index and finite-value checks. The
// actual comparison below invokes the real SampleAnchorAudition -> Sampler.
struct Reference {
    const TakeBuffer& pcm;
    bool grain;
    unsigned width;
    float cursor=0;
    float read(float index) const {
        assert(std::isfinite(index) && index>=0 && index<float(size-1));
        const unsigned first=unsigned(index);
        assert(first+1<size);
        const int16_t a=Sampler::takeWavFrame(pcm.data(),first);
        const int16_t b=Sampler::takeWavFrame(pcm.data(),first+1);
        const float result=(a+(b-a)*(index-first))/32768.0f;
        assert(std::isfinite(result) && result>=-1 && result<=1);
        return result;
    }
    int16_t next(unsigned elapsed) {
        if(elapsed>=A::frames)return 0;
        const float speed=(130.81278f/float(rate))*(float(rate)/130.81278f);
        float value=0;
        if(grain) {
            constexpr unsigned window=1024,half=512;
            const float start=(size-window-129)*width/100;
            if(cursor>=window)cursor-=unsigned(cursor/window)*window;
            assert(cursor>=0 && cursor<window);
            const float other=cursor<half?cursor+half:cursor-half;
            const float weight=cursor<half?cursor/half:2-cursor/half;
            assert(weight>=0 && weight<=1 && other>=0 && other<window);
            value=read(start+cursor)*weight+read(start+128+other)*(1-weight);
            cursor+=speed;
        } else {
            const float start=(size-1024)*width/100;
            const float index=start+cursor;
            if(index<size-1) {
                const float left=size-1-index;
                value=read(index)*(left<64?left/64:1.0f);
                cursor+=speed;
            }
        }
        assert(std::isfinite(cursor) && std::isfinite(value) && std::abs(value)<=1.000001f);
        const unsigned edge=std::min(elapsed,A::frames-1-elapsed);
        const float fade=edge<A::fade?float(edge)/A::fade:1.0f;
        const float scaled=value*0.25f*fade*32767.0f;
        assert(std::isfinite(scaled) && std::abs(scaled)<=8192.0f);
        return int16_t(scaled);
    }
};
struct Counts {uint64_t cases=0,frames=0,silent=0,blocks=0; unsigned peak=0;};
template<unsigned N>
void vector(Terminal& engine,A& owner,Reference& ref,Counts& stats) {
    unsigned elapsed=0,nonzero=0;
    while(owner.active()){
        int16_t block[N]{};
        std::fill_n(block,N,int16_t(12345));
        assert(owner.render(engine,block,rate));
        ++stats.blocks;
        for(auto actual:block) {
            assert(actual==ref.next(elapsed));
            const unsigned magnitude=unsigned(std::abs(int(actual)));
            assert(magnitude<=8192);
            stats.peak=std::max(stats.peak,magnitude);
            if(elapsed==0 || elapsed>=A::frames-1)assert(actual==0);
            if(elapsed<A::frames){++stats.frames;nonzero+=actual!=0;}
            ++elapsed;
        }
    }
    assert(elapsed>=A::frames && elapsed<A::frames+N);
    int16_t untouched[3]={1,2,3};
    assert(!owner.render(engine,untouched,rate) && untouched[0]==1 && untouched[1]==2 && untouched[2]==3);
    ++stats.cases;stats.silent+=nonzero==0;
}
void statusEqual(const Status& a,const Status& b) {
    assert(a.bpm==b.bpm && a.bar==b.bar && a.beat==b.beat && a.hits==b.hits &&
           a.running==b.running && a.paused==b.paused && a.stopped==b.stopped &&
           a.queued==b.queued && a.chord==b.chord && a.chordIndex==b.chordIndex);
}
void runScenario(const char* label,const TakeBuffer& original,Plan plan,Counts& stats) {
    Terminal engine(rate),control(rate);
    Player player,controlPlayer;
    assert(engine.importTakePlan(original.data(),original.size(),plan)==R::Ok);
    assert(control.importTakePlan(original.data(),original.size(),plan)==R::Ok);
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    assert(controlPlayer.submit(control,"study D1")==Reply::PresetStarted);
    assert(player.submit(engine,"stop")==Reply::Stopped);
    assert(controlPlayer.submit(control,"stop")==Reply::Stopped);
    TakeBuffer before{},after{};
    assert(engine.exportTake(before.data(),before.size())==R::Ok);
    const auto status=engine.status();
    unsigned char studio[sizeof(StudioData)]{};
    std::memcpy(studio,&engine.studio(),sizeof studio);
    A owner;
    NativeQueue<4> fifo;
    uint32_t revision=100;
    for(bool grain:{false,true})for(unsigned width=0;width<=100;++width) {
        Event e{},received{};
        assert(A::event({grain,uint8_t(width)},revision,e) && fifo.push(e) && fifo.pop(received));
        assert(owner.ownerEvent(engine,received,revision++,rate)==A::Service::Armed);
        Reference ref{before,grain,width};
        switch(width%7){
        case 0:vector<1>(engine,owner,ref,stats);break;
        case 1:vector<63>(engine,owner,ref,stats);break;
        case 2:vector<127>(engine,owner,ref,stats);break;
        case 3:vector<255>(engine,owner,ref,stats);break;
        case 4:vector<256>(engine,owner,ref,stats);break;
        case 5:vector<257>(engine,owner,ref,stats);break;
        case 6:vector<511>(engine,owner,ref,stats);break;
        }
        statusEqual(status,engine.status());
        assert(!std::memcmp(studio,&engine.studio(),sizeof studio));
    }
    assert(engine.exportTake(after.data(),after.size())==R::Ok && before==after);
    assert(player.submit(engine,"play")==Reply::Resumed);
    assert(controlPlayer.submit(control,"play")==Reply::Resumed);
    for(unsigned i=0;i<8;++i) {
        int16_t a[256]{},b[256]{};
        player.render(engine,a);controlPlayer.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));
    }
    std::printf("%s: 202 anchors; owner source/status/Studio and 2048 resumed PCM frames exact\n",label);
}

void admissionAndReplacement(const TakeBuffer& source,const TakeBuffer& replacement) {
    Terminal engine(rate);
    Player player;
    assert(engine.importTake(source.data(),source.size())==R::Ok);
    assert(player.submit(engine,"study D1")==Reply::PresetStarted);
    assert(player.submit(engine,"stop")==Reply::Stopped);
    TakeBuffer out{};
    assert(engine.exportTake(out.data(),out.size())==R::Ok && out==source);
    // The wire format is fixed canonical 8192 PCM frames. No truncated,
    // odd-sized or extended source gets silently imported.
    std::array<uint8_t,Sampler::wavSize+1> malformed{};
    std::copy(source.begin(),source.end(),malformed.begin());
    for(unsigned length:{1u,43u,44u,45u,Sampler::wavSize-1,Sampler::wavSize+1})
        assert(engine.importTake(malformed.data(),length)==R::Invalid);
    malformed[40]^=1;assert(engine.importTake(malformed.data(),Sampler::wavSize)==R::Invalid);
    assert(engine.exportTake(out.data(),out.size())==R::Ok && out==source);
    A owner;NativeQueue<4> fifo;Event e{},received{};
    uint32_t revision=7;
    assert(A::event({true,100},revision,e));
    assert(owner.ownerEvent(engine,e,revision+1,rate)==A::Service::Refused);
    assert(owner.ownerEvent(engine,e,revision,rate+1)==A::Service::Refused);
    e.line[1]=char(101);assert(owner.ownerEvent(engine,e,revision,rate)==A::Service::Refused);
    assert(A::event({true,100},revision,e));e.line[255]=1;
    assert(owner.ownerEvent(engine,e,revision,rate)==A::Service::Refused);
    assert(A::event({true,100},revision,e) && fifo.push(e) && fifo.pop(received));
    const uint32_t oldTicket=revision++;
    assert(owner.ownerEvent(engine,received,oldTicket,rate)==A::Service::Armed);
    int16_t first[257]{};
    assert(owner.render(engine,first,rate) && owner.active());
    // Actual queued take owner replaces source only after audition disarms.
    TakeBuffer loan{};
    QueuedTakeUi ui(loan);QueuedTakeOwner takeOwner(loan);
    assert(ui.loadReadOnly(1,[&](unsigned,TakeBuffer& dst){dst=replacement;return TakeStorage::Result::Ok;},
        [&](const Event& event){return fifo.push(event);})==QueuedTakeUi::Code::Queued);
    assert(fifo.pop(received) && received.kind==Event::Kind::TakeImport);
    assert(owner.ownerEvent(engine,received,revision++,rate)==A::Service::Pass && !owner.active());
    QueuedTakeAck ack{};
    assert(takeOwner.service(engine,received,[&](QueuedTakeAck reply){ack=reply;return true;})==QueuedTakeOwner::Result::Acked);
    assert(ui.collect(ack)==QueuedTakeUi::Code::Loaded);
    assert(engine.exportTake(out.data(),out.size())==R::Ok && out==replacement);
    assert(A::event({false,0},oldTicket,e));
    assert(owner.ownerEvent(engine,e,revision,rate)==A::Service::Refused && !owner.active());
    assert(A::event({false,0},revision,e));
    const uint32_t newTicket=revision++;
    assert(owner.ownerEvent(engine,e,newTicket,rate)==A::Service::Armed);
    assert(owner.ownerEvent(engine,A::cancelEvent(oldTicket),revision,rate)==A::Service::Ignored && owner.active());
    assert(owner.render(engine,first,rate));
    Reference ref{replacement,false,0};
    for(unsigned i=0;i<257;++i)assert(first[i]==ref.next(i));
    assert(owner.ownerEvent(engine,A::cancelEvent(newTicket),revision,rate)==A::Service::Cancelled && !owner.active());
    int16_t unchanged[1]={123};
    assert(!owner.render(engine,unchanged,rate) && unchanged[0]==123);
    assert(engine.exportTake(out.data(),out.size())==R::Ok && out==replacement);
    std::puts("Malformed canonical lengths rejected, real queued source replacement cancels, stale/targeted revision guards and replacement PCM exact.");
}
}
int main() {
    const auto source=synthetic(0),negative=synthetic(1),positive=synthetic(2),silence=synthetic(3);
    Counts stats{};
    runScenario("original/extremes",source,{},stats);
    runScenario("original/-32768",negative,{},stats);
    runScenario("original/+32767",positive,{},stats);
    runScenario("original/silence",silence,{},stats);
    for(unsigned length:{1u,3u,31u,127u,1023u,1025u,8191u}) {
        char label[40]{};
        const unsigned start=size-length;
        std::snprintf(label,sizeof label,"crop/%u/zero-fade",length);
        runScenario(label,source,crop(start,length),stats);
        std::snprintf(label,sizeof label,"loop/%u/zero-fade",length);
        runScenario(label,source,loop(start,length),stats);
        if(length>=5) {
            const unsigned fade=std::min(7u,length/2);
            std::snprintf(label,sizeof label,"crop/%u/fade%u",length,fade);
            runScenario(label,source,crop(start,length,fade),stats);
            std::snprintf(label,sizeof label,"loop/%u/fade%u",length,fade);
            runScenario(label,source,loop(start,length,fade),stats);
        }
    }
    runScenario("normalize/1",source,normalize(1),stats);
    runScenario("normalize/100",source,normalize(100),stats);
    admissionAndReplacement(source,positive);
    assert(stats.cases==30u*202u && stats.frames==stats.cases*A::frames && stats.silent>=202 && stats.peak>=8191);
    std::printf("Anchor matrix PASS: %llu vectors, %llu exact PCM frames, %llu blocks, %llu silent vectors, peak %u/32768.\n",
        (unsigned long long)stats.cases,(unsigned long long)stats.frames,(unsigned long long)stats.blocks,
        (unsigned long long)stats.silent,stats.peak);
}
