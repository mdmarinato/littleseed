#include "../firmware/src/queued_take.h"
#include "../firmware/src/live_take_view.h"
#include "../firmware/src/native_take_feedback.h"
#include "../firmware/src/sample_route_view.h"
#include "../firmware/src/sample_anchor_audition.h"
#include "../firmware/src/ram_cut_selection.h"
#include "../firmware/src/take_diag.h"
#include "../firmware/src/library.h"
#include <atomic>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

namespace {
using Event=seed::NativeEvent;
using UI=seed::QueuedTakeUi;
using Owner=seed::QueuedTakeOwner;
using Ack=seed::QueuedTakeAck;
using Code=UI::Code;
using Result=Owner::Result;
using R=seed::Terminal::TakeResult;
constexpr unsigned rate=seed::Sampler::wavRate;

seed::TakeBuffer fixture() {
    seed::Sampler sampler;
    sampler.record();
    for (unsigned i=0;i<seed::Sampler::size;++i)
        sampler.capture(i%64<32 ? 0.25f : -0.5f);
    seed::TakeBuffer bytes{};
    assert(sampler.writeTakeWav(bytes.data(),bytes.size()));
    return bytes;
}
template<typename F>
void until(F&& condition) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    while (!condition()) {
        assert(std::chrono::steady_clock::now()<deadline);
        std::this_thread::yield();
    }
}
void grammar() {
    using K=seed::RamTakeCommand::Kind;
    assert(seed::RamTakeCommand::parse(" sample\t ram save ").kind==K::Save);
    assert(seed::RamTakeCommand::parse("sample ram load").kind==K::Load);
    assert(seed::RamTakeCommand::parse("sample ram status").kind==K::Status);
    assert(seed::RamTakeCommand::parse("sample ram cancel").kind==K::Cancel);
    assert(seed::RamTakeCommand::parse("sample ram discard").kind==K::Discard);
    assert(seed::RamTakeCommand::parse("sample ram view").kind==K::View);
    const auto crop=seed::RamTakeCommand::parse(" sample ram crop 3 8192 2 ");
    assert(crop.kind==K::Crop && crop.plan.start==3 && crop.plan.end==8192 && crop.plan.fade==2);
    assert(seed::RamTakeCommand::parse("sample ram original").kind==K::Original);
    assert(seed::RamTakeCommand::parse("sample ram compare").kind==K::Compare);
    assert(seed::RamTakeCommand::parse("sample ram compare extra").kind==K::Usage);
    const auto gain=seed::RamTakeCommand::parse("sample ram normalize 100");
    assert(gain.kind==K::Normalize && gain.plan.normalize() && gain.plan.percent==100);
    for (auto* line:{"sample ram normalize","sample ram normalize 0","sample ram normalize 101",
                    "sample ram normalize -1","sample ram normalize 1.0","sample ram normalize 80 extra",
                    "sample ram normalize 999999999"})
        assert(seed::RamTakeCommand::parse(line).kind==K::Usage);
    const auto loopPlan=seed::RamTakeCommand::parse("sample ram loop 3 8192 2");
    assert(loopPlan.kind==K::Loop && loopPlan.plan.loop() && loopPlan.plan.period()==8187);
    for (auto* line:{"sample ram loop 0 0 0","sample ram loop 0 8 1","sample ram loop 0 8 5",
                    "sample ram loop 8 9 1","sample ram loop 0 8193 0","sample ram loop 0 8 0 extra",
                    "sample ram loop 0 8","sample ram loop -1 8 0","sample ram loop 999999999 8192 0"})
        assert(seed::RamTakeCommand::parse(line).kind==K::Usage);
    for (auto* line:{"sample ram crop 0 0 0","sample ram crop 0 8193 0","sample ram crop 3 4 1",
                    "sample ram crop 9 8 0","sample ram crop -1 8 0","sample ram crop 0 9 5",
                    "sample ram crop 0 8","sample ram crop 0 8 0 extra","sample ram crop 99999999 8 0",
                    "sample ram original extra"})
        assert(seed::RamTakeCommand::parse(line).kind==K::Usage);
    for (auto* line : {"sample ram","sample ram save 1","sample ram load;stop","sample ram save extra",
                       "sample ram ../","sample ram unknown"})
        assert(seed::RamTakeCommand::parse(line).kind==K::Usage);
    for (auto* line : {"sample save 1","sample load 1","sample capture","sample sdcheck 1","stop"})
        assert(seed::RamTakeCommand::parse(line).kind==K::Pass);
}
void sequential() {
    seed::TakeBuffer buffer{}, restored{};
    UI ui(buffer);
    Owner owner(buffer);
    seed::Terminal engine(rate);
    Event pending{};
    Ack ack{};
    auto enqueue=[&](const Event& event) noexcept { pending=event; return true; };
    auto submit=[&](const char* line) { return ui.submit(line,enqueue); };
    auto service=[&] {
        assert(owner.service(engine,pending,[&](Ack result) noexcept { ack=result; return true; })==Result::Acked);
    };
    assert(submit("sample ram status")==Code::Empty && submit("sample ram load")==Code::Empty);
    seed::TakePreview preview{};
    preview.peak=123;
    assert(submit("sample ram view")==Code::Empty && ui.preview(preview)==Code::Empty && preview.peak==123);
    assert(submit("sample ram save")==Code::Queued && ui.active());
    service();
    assert(ui.collect(ack)==Code::Incomplete && !ui.active() && !ui.hasSnapshot());
    const auto expected=fixture();
    assert(engine.importTake(expected.data(),expected.size())==R::Ok);
    auto reject=[&](const Event& event) noexcept { pending=event; return false; };
    assert(ui.submit("sample ram save",reject)==Code::QueueFull && !ui.active());
    const auto rejected=pending;
    assert(submit("sample ram save")==Code::Queued && pending.epoch>rejected.epoch);
    // Do not simulate a rejected queue event as delivered: the adapter
    // contract says false means no event. Duplicate older accepted events
    // are rejected after owner processing, below.
    assert(submit("sample ram save")==Code::Busy && submit("sample ram discard")==Code::Busy);
    assert(submit("sample ram view")==Code::Busy && ui.preview(preview)==Code::Busy && preview.peak==123);
    assert(ui.collect({pending.epoch+1,pending.kind,R::Ok})==Code::StaleAck && ui.active());
    assert(ui.collect({pending.epoch,Event::Kind::TakeImport,R::Ok})==Code::StaleAck && ui.active());
    assert(ui.collect({pending.epoch,pending.kind,static_cast<R>(99)})==Code::Fault && ui.active());
    service();
    const auto savedEvent=pending;
    assert(ui.collect(ack)==Code::Saved && !ui.active() && ui.hasSnapshot() && buffer==expected);
    assert(submit("sample ram view")==Code::View && ui.preview(preview)==Code::View);
    seed::TakePreview expectedPreview{};
    assert(seed::summarizeTake(expected,expectedPreview));
    assert(preview.peak==expectedPreview.peak && preview.nonzero==expectedPreview.nonzero && buffer==expected);
    for (unsigned i=0;i<seed::TakePreview::bins;++i)
        assert(preview.waveform[i].minimum==expectedPreview.waveform[i].minimum &&
               preview.waveform[i].maximum==expectedPreview.waveform[i].maximum);
    assert(ui.collect(ack)==Code::StaleAck && submit("sample ram save")==Code::Exists);
    assert(engine.submit("sample reverse")==seed::Reply::Updated);
    assert(owner.service(engine,savedEvent,[](Ack) noexcept { assert(false); return false; })==Result::Stale);
    assert(submit("sample ram load")==Code::Queued);
    assert(submit("sample ram cancel")==Code::CancelTooLate && ui.active());
    service();
    assert(ui.collect(ack)==Code::LoadedAfterCancel && ui.hasSnapshot());
    assert(engine.exportTake(restored.data(),restored.size())==R::Ok && restored==expected && buffer==expected);
    assert(submit("sample ram discard")==Code::Discarded && !ui.hasSnapshot());
    assert(submit("sample ram save")==Code::Queued);
    assert(submit("sample ram cancel")==Code::CancelPending && ui.active());
    service();
    assert(ui.collect(ack)==Code::Cancelled && !ui.hasSnapshot() && !ui.active());
    assert(submit("sample ram load")==Code::Empty);
    assert(engine.submit("kick1 808 house1")==seed::Reply::Started);
    assert(submit("sample ram save")==Code::Queued);
    service();
    assert(ui.collect(ack)==Code::StopFirst && !ui.hasSnapshot());
    assert(engine.submit("stop")==seed::Reply::Stopped);
    assert(submit("sample ram save")==Code::Queued);
    assert(owner.service(engine,pending,[](Ack) noexcept { return false; })==Result::AckFailed);
    assert(ui.active() && submit("sample ram discard")==Code::Busy && submit("sample ram save")==Code::Busy);
    assert(owner.service(engine,pending,[](Ack) noexcept { assert(false); return false; })==Result::Stale);
    // No ACK: buffer stays loaned for lifetime of the objects, no recovery
    // attempt, no reuse based on timeout.
    assert(ui.status()==Code::Waiting);
}

// Actual native transfer and legacy engine crop independently agree for
// every frame; owner import does not mutate the original snapshot.
void planWorkflow() {
    seed::TakeBuffer buffer{},result{},original=fixture();
    original[44]=0; original[45]=128; // signed minimum
    original[46]=255; original[47]=127; // signed maximum
    UI ui(buffer); Owner owner(buffer);
    seed::Terminal engine(rate), reference(rate);
    Event pending{}; Ack ack{};
    unsigned sent=0;
    auto enqueue=[&](const Event& event){pending=event; ++sent; return true;};
    auto submit=[&](const char* text){return ui.submit(text,enqueue);};
    auto service=[&]{assert(owner.service(engine,pending,[&](Ack value){ack=value;return true;})==Result::Acked);
                     return ui.collect(ack);};
    seed::TakeComparison untouched{};
    untouched.difference.peak=123;
    assert(submit("sample ram crop 0 8 0")==Code::Empty && !sent);
    assert(submit("sample ram compare")==Code::Empty && ui.compare(untouched)==Code::Empty && untouched.difference.peak==123);
    assert(engine.importTake(original.data(),original.size())==R::Ok);
    assert(submit("sample ram save")==Code::Queued && ui.compare(untouched)==Code::Busy);
    assert(service()==Code::Saved && buffer==original);
    assert(submit("sample ram compare")==Code::ComparePlan && ui.compare(untouched)==Code::ComparePlan && untouched.difference.peak==123);
    constexpr const char* plans[]={
        "sample ram crop 0 8192 0","sample ram crop 0 3 1","sample ram crop 0 2 1",
        "sample ram crop 0 8192 4096","sample ram crop 1 4097 67","sample ram crop 8191 8192 0",
        "sample ram crop 63 2048 0","sample ram crop 0 4 2",
        "sample ram loop 0 8192 0","sample ram loop 0 1 0","sample ram loop 1 2 0",
        "sample ram loop 8191 8192 0","sample ram loop 0 4 2","sample ram loop 0 8192 4096",
        "sample ram loop 3 101 7","sample ram loop 63 2048 0","sample ram loop 1 8192 191",
        "sample ram loop 0 17 8",
        "sample ram normalize 1","sample ram normalize 50","sample ram normalize 80","sample ram normalize 100"
    };
    for (const char* plan:plans) {
        const auto before=sent;
        const bool loop=std::strstr(plan," loop ")!=nullptr;
        const bool normalize=std::strstr(plan," normalize ")!=nullptr;
        const auto selection=normalize?Code::NormalizePlanned:loop?Code::LoopPlanned:Code::CropPlanned;
        assert(submit(plan)==selection && ui.loopPlanned()==loop && ui.normalizePlanned()==normalize &&
               ui.cropPlanned()==(!normalize&&!loop) &&
               ui.status()==selection && before==sent);
        assert(buffer==original && engine.exportTake(result.data(),result.size())==R::Ok && result==original);
        assert(submit("sample ram crop 1 1 0")==Code::Usage && ui.status()==selection);
        seed::TakePreview preview{},expectedPreview{};
        assert(ui.preview(preview)==Code::View);
        seed::TakeBrowser browser;
        assert(browser.ram(preview,ui.previewSource()) && browser.source==(normalize?seed::TakeBrowser::Source::RamNormalize:loop?seed::TakeBrowser::Source::RamLoop:seed::TakeBrowser::Source::RamCrop));
        char command[seed::lineCapacity]{};
        assert(browser.loadCommand(0,false,command) && !std::strcmp(command,"sample ram load"));
        char legacy[64]{};
        std::snprintf(legacy,sizeof legacy,"sample %s",plan+11); // remove "sample ram "
        assert(reference.importTake(original.data(),original.size())==R::Ok);
        assert(reference.submit(legacy)==seed::Reply::Updated);
        seed::TakeBuffer expected{};
        assert(reference.exportTake(expected.data(),expected.size())==R::Ok);
        assert(seed::summarizeTake(expected,expectedPreview));
        seed::TakeComparison analysis{};
        assert(submit("sample ram compare")==Code::Compare && ui.compare(analysis)==Code::Compare && sent==before);
        seed::TakePreview originalPreview{};
        assert(seed::summarizeTake(original,originalPreview));
        assert(analysis.original.peak==originalPreview.peak && analysis.original.nonzero==originalPreview.nonzero);
        assert(analysis.planned.peak==expectedPreview.peak && analysis.planned.nonzero==expectedPreview.nonzero);
        for (unsigned i=0;i<seed::TakePreview::bins;++i) {
            assert(analysis.original.waveform[i].minimum==originalPreview.waveform[i].minimum &&
                   analysis.original.waveform[i].maximum==originalPreview.waveform[i].maximum);
            assert(analysis.planned.waveform[i].minimum==expectedPreview.waveform[i].minimum &&
                   analysis.planned.waveform[i].maximum==expectedPreview.waveform[i].maximum);
        }
        // Independent signed PCM decoding and comparison of actual legacy
        // engine export, not the production A/B accumulator.
        auto pcm=[](const seed::TakeBuffer& bytes,unsigned i) {
            const int raw=int(bytes[44+2*i])+256*int(bytes[45+2*i]);
            return raw>=32768 ? raw-65536 : raw;
        };
        unsigned changed=0,peak=0;uint32_t sum=0;
        for (unsigned i=0;i<seed::Sampler::size;++i) {
            const int delta=pcm(expected,i)-pcm(original,i);
            const unsigned magnitude=delta<0?unsigned(-delta):unsigned(delta);
            changed+=magnitude!=0;
            if (magnitude>peak) peak=magnitude;
            sum+=magnitude;
        }
        assert(analysis.difference.changed==changed && analysis.difference.peak==peak &&
               analysis.difference.sumAbs==sum && analysis.difference.mean()==(sum+seed::Sampler::size/2)/seed::Sampler::size);
        if (!std::strcmp(plan,"sample ram loop 1 2 0")) assert(peak==65535);
        if (!std::strcmp(plan,"sample ram crop 0 8192 0")) assert(changed==0 && peak==0 && sum==0);
        seed::TakeBrowser comparisonBrowser;
        assert(comparisonBrowser.compare(analysis) && comparisonBrowser.count==3 &&
               comparisonBrowser.source==seed::TakeBrowser::Source::RamCompare);
        char noDraft[seed::lineCapacity]="keep";
        for (unsigned page=0;page<3;++page)
            assert(!comparisonBrowser.loadCommand(page,true,noDraft) && !std::strcmp(noDraft,"keep"));
        auto invalidAnalysis=analysis;invalidAnalysis.difference.changed=8193;
        assert(!comparisonBrowser.compare(invalidAnalysis) && comparisonBrowser.difference.changed==changed);
        assert(buffer==original && engine.exportTake(result.data(),result.size())==R::Ok && result==original);
        assert(preview.peak==expectedPreview.peak && preview.nonzero==expectedPreview.nonzero);
        for (unsigned i=0;i<seed::TakePreview::bins;++i)
            assert(preview.waveform[i].minimum==expectedPreview.waveform[i].minimum &&
                   preview.waveform[i].maximum==expectedPreview.waveform[i].maximum);
        assert(ui.submit(command,[](const Event&){return false;})==Code::QueueFull && ui.status()==selection);
        assert(submit(command)==Code::Queued && ui.active());
        assert(submit("sample ram original")==Code::Busy && submit(plan)==Code::Busy);
        assert(ui.preview(preview)==Code::Busy);
        assert(submit("sample ram compare")==Code::Busy && ui.compare(untouched)==Code::Busy && untouched.difference.peak==123);
        assert(ui.collect({pending.epoch+1,pending.kind,R::Ok})==Code::StaleAck && ui.active());
        assert(service()==Code::Loaded && buffer==original);
        assert(engine.exportTake(result.data(),result.size())==R::Ok && result==expected);
        assert(submit("sample ram original")==Code::Original && !ui.cropPlanned() && !ui.loopPlanned() && !ui.normalizePlanned());
        assert(submit("sample ram load")==Code::Queued && service()==Code::Loaded);
        assert(engine.exportTake(result.data(),result.size())==R::Ok && result==original);
    }
    // Running owner denies before mutation, exact selected plan remains.
    assert(submit("sample ram crop 0 8 2")==Code::CropPlanned);
    assert(submit("sample ram loop 0 8 2")==Code::LoopPlanned && !ui.cropPlanned());
    assert(engine.submit("kick1 808 house1")==seed::Reply::Started);
    assert(submit("sample ram load")==Code::Queued && service()==Code::StopFirst && ui.loopPlanned());
    assert(engine.submit("stop")==seed::Reply::Stopped);
    assert(engine.exportTake(result.data(),result.size())==R::Ok && result==original);
    assert(submit("sample ram load")==Code::Queued);
    // Malformed by-value payload must not change engine or source.
    seed::Sampler::TakePlan invalid{0,8,2,static_cast<seed::Sampler::TakePlan::Mode>(255)};
    std::memcpy(pending.line,&invalid,sizeof invalid);
    assert(service()==Code::Invalid && ui.loopPlanned() && buffer==original);
    assert(submit("sample ram load")==Code::Queued);
    invalid={0,8,1,seed::Sampler::TakePlan::Mode::Loop};
    std::memcpy(pending.line,&invalid,sizeof invalid);
    assert(service()==Code::Invalid && ui.loopPlanned() && buffer==original);
    assert(engine.exportTake(result.data(),result.size())==R::Ok && result==original);
    assert(submit("sample ram discard")==Code::Discarded && !ui.cropPlanned() && !ui.loopPlanned() && !ui.normalizePlanned());
    assert(submit("sample ram save")==Code::Queued && service()==Code::Saved && !ui.cropPlanned() && !ui.loopPlanned() && !ui.normalizePlanned());
    assert(buffer==original);
    auto malformed=original;malformed[0]^=1;
    assert(!seed::compareTake(malformed,{},untouched) && untouched.difference.peak==123);
    puts("RAM plans: 22 exact legacy-engine crop/loop/normalize A/B comparisons, full signed delta, immutable source, retry and owner guards");
}

void normalizeLimits() {
    using Plan=seed::Sampler::TakePlan;
    seed::TakeBuffer buffer{},result{},source=fixture();
    UI ui(buffer); Owner owner(buffer);
    seed::Terminal engine(rate),reference(rate);
    Event pending{}; Ack ack{};
    unsigned sent=0;
    auto enqueue=[&](const Event& event){pending=event; ++sent; return true;};
    auto submit=[&](const char* text){return ui.submit(text,enqueue);};
    auto service=[&]{assert(owner.service(engine,pending,[&](Ack value){ack=value;return true;})==Result::Acked);
                     return ui.collect(ack);};
    for (unsigned level:{0u,1023u,1024u,32767u}) {
        // Exact synthetic PCM header retained; include signed samples, zeros.
        std::fill(source.begin()+44,source.end(),0);
        auto set=[&](unsigned i,int16_t sample) {
            const unsigned raw=uint16_t(sample);
            source[44+2*i]=uint8_t(raw); source[45+2*i]=uint8_t(raw>>8);
        };
        set(0,int16_t(level)); set(1,-int16_t(level)); set(2,int16_t(level/2));
        assert(ui.loadReadOnly(1,[&](unsigned,seed::TakeBuffer& dst){dst=source;return seed::TakeStorage::Result::Ok;},enqueue)==Code::Queued);
        assert(service()==Code::Loaded && buffer==source);
        assert(submit("sample ram loop 0 8 2")==Code::LoopPlanned);
        const auto before=sent;
        const auto select=submit("sample ram normalize 50");
        assert(before==sent && buffer==source);
        assert(engine.exportTake(result.data(),result.size())==R::Ok && result==source);
        if (level<1024) {
            assert(select==Code::NormalizeRejected && ui.loopPlanned() && !ui.normalizePlanned());
            seed::TakePreview untouched{}; untouched.peak=99;
            Plan rejected{0,0,0,Plan::Mode::Normalize,50};
            assert(!seed::summarizeTake(source,untouched,rejected) && untouched.peak==99);
            assert(submit("sample ram load")==Code::Queued);
            std::memcpy(pending.line,&rejected,sizeof rejected);
            assert(service()==Code::Invalid && ui.loopPlanned());
            assert(engine.exportTake(result.data(),result.size())==R::Ok && result==source);
        } else {
            assert(select==Code::NormalizePlanned && !ui.loopPlanned());
            seed::TakePreview preview{};
            assert(ui.preview(preview)==Code::View && preview.peak==16384);
            assert(reference.importTake(source.data(),source.size())==R::Ok);
            assert(reference.submit("sample normalize 50")==seed::Reply::Updated);
            seed::TakeBuffer expected{};
            assert(reference.exportTake(expected.data(),expected.size())==R::Ok);
            assert(submit("sample ram load")==Code::Queued && service()==Code::Loaded);
            assert(engine.exportTake(result.data(),result.size())==R::Ok && result==expected && buffer==source);
            assert(submit("sample ram load")==Code::Queued);
            Plan malformed{1,0,0,Plan::Mode::Normalize,50}; // mode fields must be canonical
            std::memcpy(pending.line,&malformed,sizeof malformed);
            assert(service()==Code::Invalid && ui.normalizePlanned());
            assert(engine.exportTake(result.data(),result.size())==R::Ok && result==expected);
        }
        assert(submit("sample ram discard")==Code::Discarded && !ui.normalizePlanned());
    }
    puts("RAM gain: silence, over-cap 16x, exact 16x, attenuation, corrupt plan, unchanged SD mock");
}

void ramCutSelection() {
    using Select=seed::RamCutSelection;
    using Move=Select::Move;
    seed::TakeBuffer buffer{},source=fixture(),result{};
    auto set=[&](unsigned i,int16_t v) {source[44+2*i]=uint8_t(uint16_t(v)); source[45+2*i]=uint8_t(uint16_t(v)>>8);};
    for (unsigned i=0;i<seed::Sampler::size;++i) set(i,100);
    set(512,0); set(513,-5); set(1535,0); set(1536,-5); set(2000,-32768);
    UI ui(buffer);Owner owner(buffer);
    seed::Terminal engine(rate),reference(rate);
    Select selection;
    Event pending{};Ack ack{};
    unsigned sent=0;
    auto enqueue=[&](const Event& e){pending=e;++sent;return true;};
    auto submit=[&](const char* text){return ui.submit(text,enqueue);};
    auto service=[&]{assert(owner.service(engine,pending,[&](Ack value){ack=value;return true;})==Result::Acked);
                     return ui.collect(ack);};
    seed::TakePreview preview{};
    assert(submit("sample ram select")==Code::Empty && !selection.open(ui,preview) && !sent);
    assert(seed::RamTakeCommand::parse("sample ram select extra").kind==seed::RamTakeCommand::Kind::Usage);
    assert(engine.importTake(source.data(),source.size())==R::Ok);
    assert(submit("sample ram save")==Code::Queued && !selection.open(ui,preview));
    assert(service()==Code::Saved && buffer==source);
    assert(submit("sample ram select")==Code::Select && selection.open(ui,preview) && sent==1);
    assert(selection.current(ui) && selection.startBin()==0 && selection.endBin()==Select::bins);
    seed::TakeBrowser browser;
    assert(browser.ram(preview,seed::TakeBrowser::Source::RamSelect));
    char line[seed::lineCapacity]="unchanged";
    assert(!browser.loadCommand(0,true,line) && !std::strcmp(line,"unchanged"));
    assert(selection.move(ui,Move::StartLeft) && selection.startBin()==0);
    assert(selection.move(ui,Move::StartRight) && selection.startBin()==1);
    for (unsigned i=Select::bins;i>3;--i) assert(selection.move(ui,Move::EndLeft));
    assert(selection.endBin()==3 && selection.cuts().start.frame==512 && selection.cuts().start.crossing);
    assert(selection.cuts().end.frame==1536 && selection.cuts().end.crossing);
    seed::Sampler::CutPoints legacy{};
    assert(engine.inspectCutPoints(legacy,512,1536,64)==R::Ok);
    const auto& cut=selection.cuts();
    assert(cut.start.frame==legacy.start.frame && cut.end.frame==legacy.end.frame &&
           cut.start.after==legacy.start.after && cut.end.before==legacy.end.before);
    assert(selection.draft(ui,line) && !std::strcmp(line,"sample ram crop 512 1536 8"));
    assert(sent==1 && buffer==source && ui.status()==Code::Saved);
    assert(engine.exportTake(result.data(),result.size())==R::Ok && result==source);
    // Enter drafts only; explicit submission creates a virtual crop, another
    // explicit load mutates the actual engine, never the source WAV.
    assert(submit(line)==Code::CropPlanned && sent==1 && !selection.current(ui));
    assert(submit("sample ram select")==Code::SelectOriginal && !selection.open(ui,preview));
    assert(submit("sample ram load")==Code::Queued && service()==Code::Loaded);
    assert(reference.importTake(source.data(),source.size())==R::Ok);
    assert(reference.submit("sample crop 512 1536 8")==seed::Reply::Updated);
    seed::TakeBuffer expected{};
    assert(reference.exportTake(expected.data(),expected.size())==R::Ok);
    assert(engine.exportTake(result.data(),result.size())==R::Ok && result==expected && buffer==source);
    assert(submit("sample ram original")==Code::Original && selection.open(ui,preview));
    // Actual model zoom/action path: preserve stationary endpoint, focus
    // around last moved boundary, compare every visible bin to owner legacy.
    assert(submit("sample ram load")==Code::Queued && service()==Code::Loaded);
    assert(selection.open(ui,preview));
    assert(selection.move(ui,Move::StartRight));
    for (unsigned i=Select::bins;i>3;--i) assert(selection.move(ui,Move::EndLeft));
    const unsigned beforeZoom=sent, fixedEnd=selection.cuts().end.frame;
    assert(selection.setResolution(ui,Select::Resolution::Detail) && selection.step()==64);
    assert(selection.cuts().start.frame==512 && selection.cuts().end.frame==fixedEnd);
    assert(selection.window().end-selection.window().start==1024 && !selection.focusedStart());
    assert(selection.move(ui,Move::StartRight) && selection.focusedStart());
    assert(selection.cuts().start.frame==576 && selection.cuts().end.frame==fixedEnd);
    auto compareWindow=[&] {
        const auto& window=selection.window();
        seed::Sampler::Waveform referenceWindow{};
        assert(engine.inspectWaveform(referenceWindow,window.start,window.end)==R::Ok);
        assert(window.count==referenceWindow.count);
        for (unsigned b=0;b<window.count;++b) {
            assert(window.bins[b].minimum==referenceWindow.bins[b].minimum);
            assert(window.bins[b].maximum==referenceWindow.bins[b].maximum);
        }
    };
    compareWindow();
    assert(selection.setResolution(ui,Select::Resolution::Exact) && selection.step()==1);
    assert(selection.cuts().start.frame==576 && selection.cuts().end.frame==fixedEnd);
    assert(selection.move(ui,Move::StartRight) && selection.cuts().start.frame==577);
    assert(selection.cuts().end.frame==fixedEnd && selection.window().end-selection.window().start==128);
    compareWindow();
    assert(selection.move(ui,Move::EndLeft) && !selection.focusedStart());
    assert(selection.cuts().start.frame==577 && selection.cuts().end.frame==fixedEnd-1);
    compareWindow();
    assert(selection.draft(ui,line,Select::Draft::Loop) && !std::strcmp(line,"sample ram loop 577 1535 8"));
    assert(sent==beforeZoom && buffer==source && ui.status()==Code::Saved);
    assert(engine.exportTake(result.data(),result.size())==R::Ok && result==source);
    assert(submit(line)==Code::LoopPlanned && sent==beforeZoom && !selection.current(ui));
    assert(submit("sample ram load")==Code::Queued && service()==Code::Loaded);
    assert(reference.importTake(source.data(),source.size())==R::Ok);
    assert(reference.submit("sample loop 577 1535 8")==seed::Reply::Updated);
    assert(reference.exportTake(expected.data(),expected.size())==R::Ok);
    assert(engine.exportTake(result.data(),result.size())==R::Ok && result==expected && buffer==source);
    assert(submit("sample ram original")==Code::Original && selection.open(ui,preview));
    assert(ui.submit("sample ram load",[](const Event&){return false;})==Code::QueueFull);
    assert(!selection.current(ui) && !selection.draft(ui,line)); // even rejected transfer invalidates older selection
    assert(selection.open(ui,preview));
    for (unsigned i=0;i<20;++i) assert(selection.move(ui,Move::StartRight));
    assert(selection.startBin()==Select::bins-1 && selection.endBin()==Select::bins);
    assert(selection.move(ui,Move::EndLeft) && selection.endBin()==Select::bins);
    assert(selection.setResolution(ui,Select::Resolution::Exact));
    for (unsigned i=0;i<512;++i) assert(selection.move(ui,Move::StartRight));
    assert(selection.cuts().start.frame==8191 && selection.cuts().end.frame==8192);
    assert(selection.window().start==8192-128 && selection.window().end==8192);
    assert(selection.move(ui,Move::EndLeft) && selection.cuts().end.frame==8192);
    assert(selection.draft(ui,line,Select::Draft::Loop) && !std::strcmp(line,"sample ram loop 8191 8192 0"));
    assert(!selection.setResolution(ui,static_cast<Select::Resolution>(255)));
    assert(submit("sample ram load")==Code::Queued && !selection.current(ui) && !selection.move(ui,Move::EndRight));
    assert(!selection.setResolution(ui,Select::Resolution::Detail));
    assert(service()==Code::Loaded);
    assert(submit("sample ram discard")==Code::Discarded && !selection.current(ui));
    assert(submit("sample ram save")==Code::Queued && service()==Code::Saved && !selection.current(ui));
    // Direct exact WAV accessor: no crossing fallback, full radius tie/range,
    // malformed canonical input and invalid boundary leave output unchanged.
    seed::Sampler::CutPoints wax{};
    for (const auto& range: {std::array<unsigned,3>{0,8192,64},{512,1536,64},{104,105,512},{7000,7500,0},{1999,2001,512}}) {
        assert(seed::Sampler::inspectWavCutPoints(source.data(),source.size(),wax,range[0],range[1],range[2]));
        assert(engine.inspectCutPoints(legacy,range[0],range[1],range[2])==R::Ok);
        assert(wax.start.frame==legacy.start.frame && wax.end.frame==legacy.end.frame &&
               wax.start.crossing==legacy.start.crossing && wax.end.crossing==legacy.end.crossing &&
               wax.start.frame<wax.end.frame);
    }
    const auto prior=wax.start.frame;
    assert(!seed::Sampler::inspectWavCutPoints(source.data(),source.size(),wax,1,1,64) && wax.start.frame==prior);
    source[0]^=1;
    assert(!seed::Sampler::inspectWavCutPoints(source.data(),source.size(),wax,0,8192,64) && wax.start.frame==prior);
    puts("RAM visual selection: precise crossings, detail/exact zoom, 1-frame loop and exact owner PCM, draft-only, stale ticket guards");
}

void equalEnvelope(const seed::Sampler::TakeEnvelope& a,const seed::Sampler::TakeEnvelope& b) {
    assert(a.peak==b.peak && a.nonzero==b.nonzero);
    for (unsigned i=0;i<seed::Sampler::TakeEnvelope::bins;++i) {
        assert(a.waveform[i].minimum==b.waveform[i].minimum);
        assert(a.waveform[i].maximum==b.waveform[i].maximum);
    }
}
void liveSequential() {
    using L=seed::LiveTakeUi::Code;
    using O=seed::LiveTakeOwner::Result;
    seed::LiveTakeUi view;
    seed::LiveTakeOwner owner;
    seed::Terminal engine(rate),wrong(44100);
    Event pending{};
    seed::LiveTakeAck ack{};
    seed::Sampler::TakeEnvelope actual{};
    actual.peak=123;
    auto enqueue=[&](const Event& event){pending=event;return true;};
    auto submit=[&](const char* text){return view.submit(text,enqueue);};
    auto service=[&](const seed::Terminal& t){
        assert(owner.service(t,pending,[&](seed::LiveTakeAck value){ack=value;return true;})==O::Acked);
        return view.collect(ack,actual);
    };
    for (auto* text:{"sample live","sample live view extra","sample live wrong",
                     "sample live cut","sample live cut 0 8192","sample live cut 1 1 64",
                     "sample live cut 0 8193 64","sample live cut 0 8192 513",
                     "sample live cut -1 2 0","sample live cut 0 2 0 extra","sample live cut 999999999 8192 0"})
        assert(submit(text)==L::Usage);
    for (auto* text:{"sample ram view","sample liveview","stop"}) assert(submit(text)==L::Pass);
    assert(view.submit("sample live view",[](const Event&){return false;})==L::Full && !view.active());
    assert(submit("sample	 live view ")==L::Queued && pending.isTakeInspect() && !pending.isQueuedTake());
    assert(submit("sample live view")==L::Pending && view.active());
    assert(service(engine)==L::Incomplete && actual.peak==123 && !view.active());
    assert(submit("sample live view")==L::Queued && service(wrong)==L::WrongRate && actual.peak==123);
    auto source=fixture();
    source[44]=0;source[45]=128;
    source[44+2*1023]=255;source[45+2*1023]=127;
    assert(engine.importTake(source.data(),source.size())==R::Ok);
    assert(submit("sample live view")==L::Queued);
    assert(owner.service(engine,pending,[&](seed::LiveTakeAck value){ack=value;return true;})==O::Acked);
    auto malformed=ack;
    ++malformed.epoch;
    assert(view.collect(malformed,actual)==L::Stale && view.active() && actual.peak==123);
    malformed=ack;malformed.kind=Event::Kind::TakeExport;
    assert(view.collect(malformed,actual)==L::Stale && view.active());
    malformed=ack;malformed.envelope.peak=1;
    assert(view.collect(malformed,actual)==L::Fault && view.active() && actual.peak==123);
    malformed=ack;malformed.result=static_cast<R>(255);
    assert(view.collect(malformed,actual)==L::Fault && view.active());
    assert(view.collect(ack,actual)==L::Ready && !view.active());
    assert(view.collect(ack,actual)==L::Stale);
    assert(owner.service(engine,pending,[](seed::LiveTakeAck){return false;})==O::Stale);
    // Independent owner legacy 32-bin waveform + statistics agrees.
    seed::Sampler::Waveform waveform{};
    seed::Sampler::TakeStats stats{};
    assert(engine.inspectWaveform(waveform)==R::Ok && engine.inspectTake(stats)==R::Ok);
    assert(actual.peak==stats.peak && actual.nonzero==stats.nonzero && actual.peak==32768);
    for (unsigned i=0;i<seed::Sampler::TakeEnvelope::bins;++i) {
        assert(actual.waveform[i].minimum==std::min(waveform.bins[2*i].minimum,waveform.bins[2*i+1].minimum));
        assert(actual.waveform[i].maximum==std::max(waveform.bins[2*i].maximum,waveform.bins[2*i+1].maximum));
    }
    seed::TakeBrowser browser;
    assert(browser.live(actual) && browser.source==seed::TakeBrowser::Source::Live);
    char line[seed::lineCapacity]="unchanged";
    assert(!browser.loadCommand(0,true,line) && !std::strcmp(line,"unchanged"));
    seed::TakeBuffer exported{};
    assert(engine.exportTake(exported.data(),exported.size())==R::Ok && exported==source);
    seed::LiveCutInfo cut{};
    cut.start=999;
    for (const auto& query:{seed::LiveCutQuery{0,8192,0},{100,200,8},{104,105,512},{2000,3200,64}}) {
        char text[64]{};
        std::snprintf(text,sizeof text,"sample live cut %u %u %u",unsigned(query.start),unsigned(query.end),unsigned(query.radius));
        assert(submit(text)==L::Queued && pending.kind==Event::Kind::TakeCutInspect);
        assert(submit("sample live view")==L::Pending);
        assert(owner.service(engine,pending,[&](seed::LiveTakeAck value){ack=value;return true;})==O::Acked);
        const unsigned old=cut.start;
        auto wrongAck=ack;wrongAck.kind=Event::Kind::TakeInspect;
        assert(view.collect(wrongAck,actual,cut)==L::Stale && view.active() && cut.start==old);
        wrongAck=ack;wrongAck.cut.query.radius^=1;
        assert(view.collect(wrongAck,actual,cut)==L::Fault && view.active() && cut.start==old);
        wrongAck=ack;wrongAck.cut.flags=4;
        assert(view.collect(wrongAck,actual,cut)==L::Fault && view.active() && cut.start==old);
        wrongAck=ack;wrongAck.cut.start=wrongAck.cut.end;
        assert(view.collect(wrongAck,actual,cut)==L::Fault && view.active());
        assert(view.collect(ack,actual,cut)==L::CutReady && !view.active() && cut.valid(query));
        seed::Sampler::CutPoints expected{};
        assert(engine.inspectCutPoints(expected,query.start,query.end,query.radius)==R::Ok);
        const auto legacy=seed::LiveCutInfo::from(expected);
        assert(cut.start==legacy.start && cut.end==legacy.end && cut.flags==legacy.flags &&
               cut.startBefore==legacy.startBefore && cut.startAfter==legacy.startAfter &&
               cut.endBefore==legacy.endBefore && cut.endAfter==legacy.endAfter);
        assert(engine.exportTake(exported.data(),exported.size())==R::Ok && exported==source);
    }
    assert(submit("sample live cut 0 8 0")==L::Queued);
    seed::LiveCutQuery bad{2,1,0};
    std::memcpy(pending.line,&bad,sizeof bad);
    assert(owner.service(engine,pending,[&](seed::LiveTakeAck value){ack=value;return true;})==O::Acked);
    const auto previousCut=cut.start;
    assert(view.collect(ack,actual,cut)==L::Invalid && cut.start==previousCut);
    assert(submit("sample live cut 0 8 0")==L::Queued && service(wrong)==L::WrongRate);
    assert(engine.submit("kick1 808 house1")==seed::Reply::Started);
    assert(submit("sample live view")==L::Queued && service(engine)==L::Busy);
    assert(submit("sample live cut 0 8192 64")==L::Queued && service(engine)==L::Busy);
    assert(engine.submit("pause")==seed::Reply::Paused);
    assert(submit("sample live view")==L::Queued && service(engine)==L::Busy);
    assert(engine.submit("stop")==seed::Reply::Stopped);
    assert(engine.exportTake(exported.data(),exported.size())==R::Ok && exported==source);
    assert(engine.submit("play")==seed::Reply::Resumed);
    assert(engine.submit("sample capture")==seed::Reply::Updated);
    assert(engine.submit("stop")==seed::Reply::Stopped);
    assert(submit("sample live view")==L::Queued && service(engine)==L::Incomplete);
    assert(submit("sample live cut 0 8192 64")==L::Queued && service(engine)==L::Incomplete);
    assert(submit("sample live view")==L::Queued);
    assert(owner.service(engine,pending,[](seed::LiveTakeAck){return false;})==O::AckFailed && view.active());
    assert(submit("sample live view")==L::Pending); // fail closed, no second ticket
    puts("Live view/cuts: exact legacy waveform/stats and 4 boundary queries, no PCM transfer, stale/malformed/queue/transport guards");
}

void sampleRouteWorkflow() {
    using L=seed::LiveTakeUi::Code;
    using O=seed::LiveTakeOwner::Result;
    using Routes=seed::Terminal::SampleRoutes;
    seed::LiveTakeUi live;
    seed::LiveTakeOwner owner;
    seed::Terminal engine(rate),wrong(44100);
    seed::Player player;
    Event pending{};
    seed::LiveTakeAck ack{};
    seed::Sampler::TakeEnvelope envelope{};
    seed::LiveCutInfo cut{};
    Routes routes{};
    auto enqueue=[&](const Event& e){pending=e;return true;};
    auto submit=[&](const char* text){return live.submit(text,enqueue);};
    auto service=[&](const seed::Terminal& target){
        assert(owner.service(target,pending,[&](seed::LiveTakeAck a){ack=a;return true;})==O::Acked);
    };
    auto collect=[&](const seed::LiveTakeAck& a){return live.collect(a,envelope,cut,routes);};
    assert(submit("sample live routes extra")==L::Usage);
    assert(submit("sample live routes")==L::Queued && pending.kind==Event::Kind::TakeRouteInspect);
    service(wrong);assert(collect(ack)==L::WrongRate);
    assert(submit("sample live routes")==L::Queued);service(engine);
    assert(collect(ack)==L::RoutesReady && routes.source==Routes::Source::Builtin && routes.valid());
    seed::SampleRouteView view;
    assert(view.open(routes));
    char line[seed::lineCapacity]="unchanged";
    assert(!view.draft(engine.mixerStatus(),seed::SampleRouteView::Mode::Grain,line) && !std::strcmp(line,"unchanged"));
    const auto source=fixture();
    assert(engine.importTake(source.data(),source.size())==R::Ok);
    assert(player.submit(engine,"study D2")==seed::Reply::PresetStarted);
    assert(engine.status().running);
    auto mixer=engine.mixerStatus();
    unsigned melodic=0,drum=0;
    for (unsigned i=0;i<seed::mixerChannels;++i) {
        const auto instrument=mixer.channels[i].instrument;
        if (!instrument) continue;
        if (Routes::Row{uint8_t(instrument)}.melodic()) { if (!melodic) melodic=i+1; }
        else if (!drum) drum=i+1;
    }
    assert(melodic);
    // Explicit real drum fixture even if this particular factory study has
    // only melodic channels: no sampler oscillator draft for a drum pad.
    seed::Terminal drums(rate);
    assert(drums.submit("kick1 808 house1")==seed::Reply::Started);
    Routes drumRoutes{};
    assert(drums.inspectSampleRoutes(drumRoutes)==R::Ok);
    seed::SampleRouteView drumView;
    assert(drumView.open(drumRoutes));
    unsigned drumChannel=0;
    for (unsigned i=0;i<seed::mixerChannels;++i)
        if (drumRoutes.rows[i].instrument && !drumRoutes.rows[i].melodic()) drumChannel=i+1;
    assert(drumChannel && drumView.select(drumChannel));
    assert(!drumView.draft(drums.mixerStatus(),seed::SampleRouteView::Mode::Grain,line));
    char command[64]{};
    std::snprintf(command,sizeof command,"patch %u osc 5",melodic);
    assert(engine.submit(command)==seed::Reply::Updated);
    std::snprintf(command,sizeof command,"patch %u width 27",melodic);
    assert(engine.submit(command)==seed::Reply::Updated);
    std::snprintf(command,sizeof command,"lock %u 1 osc 6",melodic);
    assert(engine.submit(command)==seed::Reply::Updated);
    std::snprintf(command,sizeof command,"lock %u 1 width 33",melodic);
    assert(engine.submit(command)==seed::Reply::Updated);
    assert(submit("sample live routes")==L::Queued);service(engine);
    auto bad=ack;bad.routes.rows[melodic-1].width=101;
    assert(collect(bad)==L::Fault && live.active() && routes.source==Routes::Source::Builtin);
    bad=ack;bad.kind=Event::Kind::TakeInspect;
    assert(collect(bad)==L::Stale && live.active());
    assert(collect(ack)==L::RoutesReady && !live.active() && routes.valid() && routes.source==Routes::Source::Take);
    const auto r=routes.rows[melodic-1];
    assert(r.melodic() && r.osc==5 && r.width==27 && r.oscLocks>=1 && r.positionLocks>=1);
    mixer=engine.mixerStatus();
    for (unsigned i=0;i<seed::mixerChannels;++i) {
        assert(routes.rows[i].matches(mixer.channels[i]));
        if (!routes.rows[i].instrument) continue;
        const auto& patch=engine.studio().lanes[i].patch;
        assert(routes.rows[i].osc==patch[seed::Osc] && routes.rows[i].width==patch[seed::Width]);
        unsigned osc=0,position=0;
        uint64_t blocked=0;
        for (unsigned j=0;j<engine.studio().count;++j) {
            const auto& lock=engine.studio().locks[j];
            if (lock.channel!=i+1) continue;
            osc+=lock.param==seed::Osc; position+=lock.param==seed::Width;
            if (lock.param==seed::Osc || lock.param==seed::Width) blocked|=uint64_t(1)<<lock.step;
        }
        assert(routes.rows[i].oscLocks==osc && routes.rows[i].positionLocks==position &&
               routes.rows[i].cycle==mixer.channels[i].cycle);
        for (unsigned step=1;step<=64;++step)
            assert(routes.rows[i].blocked(step)==bool(blocked&(uint64_t(1)<<(step-1))));
    }
    assert(view.open(routes) && view.select(melodic));
    if (drum) {
        assert(view.select(drum) && !view.draft(mixer,seed::SampleRouteView::Mode::Grain,line));
        assert(view.select(melodic));
    }
    auto stale=mixer;stale.channels[melodic-1].trackId^=1;
    assert(!view.draft(stale,seed::SampleRouteView::Mode::Slice,line) && !std::strcmp(line,"unchanged"));
    assert(!view.select(0) && !view.select(9));
    const unsigned count=engine.studio().count;
    assert(view.draft(mixer,seed::SampleRouteView::Mode::Slice,line));
    std::snprintf(command,sizeof command,"patch %u osc 7",melodic);
    assert(!std::strcmp(line,command));
    assert(engine.studio().lanes[melodic-1].patch[seed::Osc]==5 && engine.studio().count==count);
    // Separate explicit existing patch command; no transport/sample edit.
    assert(engine.submit(line)==seed::Reply::Updated);
    assert(engine.studio().lanes[melodic-1].patch[seed::Osc]==7 &&
           engine.studio().lanes[melodic-1].patch[seed::Width]==27 && engine.studio().count==count);
    assert(view.draft(engine.mixerStatus(),seed::SampleRouteView::Mode::Grain,line));
    std::snprintf(command,sizeof command,"patch %u osc 6",melodic);
    assert(!std::strcmp(line,command) && engine.submit(line)==seed::Reply::Updated);
    // Refresh after oscillator edit. Draft exact normalized positions, then
    // explicit guarded owner command applies only the requested field.
    assert(submit("sample live routes")==L::Queued);service(engine);
    assert(collect(ack)==L::RoutesReady && view.open(routes) && view.select(melodic));
    const auto current=routes.rows[melodic-1];
    assert(current.osc==6 && current.width==27 && current.blocked(1));
    assert(view.beginPosition() && view.position()==27 && view.step()==0);
    assert(view.frame()==(seed::Sampler::size-1024-129)*27/100);
    view.nudgePosition(true);
    assert(view.position()==28 && view.frame()==(seed::Sampler::size-1024-129)*28/100);
    assert(view.draftPosition(engine.mixerStatus(),line));
    std::snprintf(command,sizeof command,"sample routepos %u 0 28 6 %u %u",melodic,unsigned(current.id),unsigned(current.instrument));
    assert(!std::strcmp(line,command) && engine.studio().lanes[melodic-1].patch[seed::Width]==27);
    assert(engine.submit(line)==seed::Reply::Updated && engine.studio().lanes[melodic-1].patch[seed::Width]==28 &&
           engine.studio().count==count);
    view.nudgeStep(true);assert(view.step()==1 && view.stepBlocked());
    std::strcpy(line,"unchanged");
    assert(!view.draftPosition(engine.mixerStatus(),line) && !std::strcmp(line,"unchanged"));
    std::snprintf(command,sizeof command,"sample routepos %u 1 99 6 %u %u",melodic,unsigned(current.id),unsigned(current.instrument));
    assert(engine.submit(command)==seed::Reply::StudioArguments && engine.studio().count==count);
    unsigned firstFree=2;
    while (firstFree<=current.cycle && current.blocked(firstFree)) ++firstFree;
    assert(firstFree<=current.cycle);
    for (unsigned step=1;step<firstFree;++step) view.nudgeStep(true);
    assert(view.step()==firstFree && !view.stepBlocked());
    assert(view.draftPosition(engine.mixerStatus(),line));
    assert(engine.studio().count==count);
    assert(engine.submit(line)==seed::Reply::Updated && engine.studio().count==count+1);
    // Same stale text cannot overwrite the now-existing Width lock.
    assert(engine.submit(line)==seed::Reply::StudioArguments && engine.studio().count==count+1);
    bool found=false;
    for (unsigned i=0;i<engine.studio().count;++i) {
        const auto& l=engine.studio().locks[i];
        if (l.channel==melodic && l.step==firstFree-1 && l.param==seed::Width) {
            assert(l.value==28);found=true;
        }
    }
    assert(found);
    std::snprintf(command,sizeof command,"sample routepos %u 0 99 7 %u %u",melodic,unsigned(current.id),unsigned(current.instrument));
    assert(engine.submit(command)==seed::Reply::StudioArguments);
    std::snprintf(command,sizeof command,"sample routepos %u 0 99 6 %u %u",melodic,unsigned((current.id+1)%9),unsigned(current.instrument));
    assert(engine.submit(command)==seed::Reply::StudioArguments && engine.studio().lanes[melodic-1].patch[seed::Width]==28);
    std::snprintf(command,sizeof command,"sample routepos %u %u 99 6 %u %u",melodic,unsigned(current.cycle)+1,unsigned(current.id),unsigned(current.instrument));
    assert(engine.submit(command)==seed::Reply::StudioArguments && engine.studio().count==count+1);
    std::snprintf(command,sizeof command,"sample routepos %u 0 101 6 %u %u",melodic,unsigned(current.id),unsigned(current.instrument));
    assert(engine.submit(command)==seed::Reply::StudioArguments && engine.studio().lanes[melodic-1].patch[seed::Width]==28);
    // Re-query after edit detects the added lock, while prior source is unchanged.
    assert(submit("sample live routes")==L::Queued);service(engine);
    assert(collect(ack)==L::RoutesReady && routes.rows[melodic-1].blocked(firstFree));
    assert(engine.submit("stop")==seed::Reply::Stopped);
    seed::TakeBuffer after{};
    assert(engine.exportTake(after.data(),after.size())==R::Ok && after==source);
    assert(engine.submit("play")==seed::Reply::Resumed);
    assert(engine.submit("sample capture")==seed::Reply::Updated);
    assert(submit("sample live routes")==L::Queued);service(engine);
    assert(collect(ack)==L::RoutesReady && routes.source==Routes::Source::Capture);
    assert(engine.submit("stop")==seed::Reply::Stopped);
    // Exact anchor computation is verified against actual Sampler::play
    // on a synthetic signed ramp, all 101 normalized positions/mode.
    seed::TakeBuffer ramp=fixture();
    for (unsigned i=0;i<seed::Sampler::size;++i) {
        const uint16_t v=uint16_t(int16_t(int(i)-4096));
        ramp[44+2*i]=uint8_t(v);ramp[45+2*i]=uint8_t(v>>8);
    }
    seed::Sampler sampler;
    assert(sampler.readTakeWav(ramp.data(),ramp.size()));
    for (unsigned osc:{6u,7u}) for (unsigned position=0;position<=100;++position) {
        float cursor=0;
        const auto anchor=seed::SampleRouteView::anchor(osc,position);
        // Slice starts at anchor, grain at cursor=0 weights second head
        // (anchor+128+512) exactly one. No physical playback.
        const unsigned frame=anchor+(osc==6?640:0);
        const float expected=float(int(frame)-4096)/32768.0f;
        assert(sampler.play(osc==6,position,cursor,1.0f,rate)==expected);
    }
    puts("Sample routing/position: exact anchors 202 cases, guarded base/step drafts, no overwrite, source preserved");
}

void maximumRouteMapFormatting() {
    const auto source=fixture();
    for(const char* scene:{"study D1","study D3"}) {
        seed::Terminal engine(rate);seed::Player player;
        assert(engine.importTake(source.data(),source.size())==R::Ok);
        assert(player.submit(engine,scene)==seed::Reply::PresetStarted);
        assert(player.submit(engine,"rhythm 5 64 56 57 58 59 60 61 62 63 64")==seed::Reply::Updated);
        seed::Terminal::SampleRoutes routes{};
        assert(engine.inspectSampleRoutes(routes)==R::Ok);
        const auto row=routes.rows[4];assert(row.cycle==64 && row.width==16);
        seed::SampleRouteView view;
        assert(view.open(routes) && view.select(5) && view.beginPosition());
        for(unsigned step=56;step<=64;++step) {
            while(view.step()!=step) view.nudgeStep(view.step()<step);
            while(view.position()!=100) view.nudgePosition(true);
            assert(view.stagePosition());
        }
        assert(view.stagedCount()==seed::Terminal::SampleRoutes::mapCapacity && view.beginReview());
        const auto mixer=engine.mixerStatus();
        // Nine two-digit steps with three-digit widths exercise the maximal
        // pair formatting. The valid 92-byte command fits exactly with NUL.
        char full[seed::lineCapacity]{},exact[93]{};
        char shortHeader[8]="keep",shortPair[40]="unchanged",shortFinal[92]="unchanged";
        unsigned char beforeHeader[sizeof shortHeader],beforePair[sizeof shortPair],beforeFinal[sizeof shortFinal];
        std::memcpy(beforeHeader,shortHeader,sizeof shortHeader);
        std::memcpy(beforePair,shortPair,sizeof shortPair);
        std::memcpy(beforeFinal,shortFinal,sizeof shortFinal);
        assert(!view.draftMap(mixer,shortHeader) && !std::memcmp(beforeHeader,shortHeader,sizeof shortHeader));
        assert(!view.draftMap(mixer,shortPair) && !std::memcmp(beforePair,shortPair,sizeof shortPair));
        assert(!view.draftMap(mixer,shortFinal) && !std::memcmp(beforeFinal,shortFinal,sizeof shortFinal));
        assert(view.draftMap(mixer,full) && view.draftMap(mixer,exact));
        assert(std::strlen(full)==92 && !std::strcmp(full,exact));
        assert(!std::strcmp(full,row.osc==6?
            "sample routemap 5 6 0 9 64 16 56 100 57 100 58 100 59 100 60 100 61 100 62 100 63 100 64 100":
            "sample routemap 5 7 0 9 64 16 56 100 57 100 58 100 59 100 60 100 61 100 62 100 63 100 64 100"));
        const unsigned count=engine.studio().count;
        seed::NativeQueue<2> fifo;Event in{},out{};
        assert(Event::console(in,exact) && fifo.push(in) && fifo.pop(out));
        assert(player.submit(engine,out.line)==seed::Reply::Updated);
        assert(engine.studio().count==count+9);
        for(unsigned i=0;i<9;++i) {
            const auto& lock=engine.studio().locks[count+i];
            assert(lock.channel==5 && lock.step==55+i && lock.param==seed::Width && lock.value==100);
        }
        assert(player.submit(engine,"stop")==seed::Reply::Stopped);
        seed::TakeBuffer after{};assert(engine.exportTake(after.data(),after.size())==R::Ok && after==source);
    }
    std::puts("Route map format: maximal nine pairs, exact NUL boundary, header/pair/final truncation unchanged, owner FIFO and source exact.");
}

void atomicRouteMap() {
    const auto source=fixture();
    for (const char* scene:{"study D1","study D3"}) {
        seed::Terminal engine(rate);
        seed::Player player;
        assert(engine.importTake(source.data(),source.size())==R::Ok);
        assert(player.submit(engine,scene)==seed::Reply::PresetStarted);
        seed::Terminal::SampleRoutes routes{};
        assert(engine.inspectSampleRoutes(routes)==R::Ok);
        const unsigned ch=5;
        const auto row=routes.rows[ch-1];
        assert(row.melodic() && (row.osc==6 || row.osc==7) && row.cycle==16 && row.width==16);
        seed::NativeQueue<4> fifo;
        auto execute=[&](const char* line) {
            Event in{},out{};
            assert(Event::console(in,line) && fifo.push(in) && fifo.pop(out) && fifo.empty());
            return player.submit(engine,out.line);
        };
        char prefix[96]{};
        std::snprintf(prefix,sizeof prefix,"sample routemap %u %u %u %u %u %u",
                      ch,unsigned(row.osc),unsigned(row.id),unsigned(row.instrument),unsigned(row.cycle),unsigned(row.width));
        auto command=[&](const char* pairs, char (&line)[seed::lineCapacity]) {
            std::snprintf(line,sizeof line,"%s%s",prefix,pairs);
        };
        seed::SampleRouteView view;
        assert(view.open(routes) && view.select(ch) && view.beginPosition());
        assert(!view.beginReview() && !view.reviewing() && view.reviewPages()==0);
        auto adjust=[&](unsigned width) {while (view.position()!=width) view.nudgePosition(view.position()<width);};
        auto step=[&](unsigned wanted) {while (view.step()!=wanted) view.nudgeStep(view.step()<wanted);};
        adjust(20);assert(view.stagePosition() && view.stagedHere() && view.stagedCount()==1);
        assert(view.stagePosition() && !view.stagedHere() && view.stagedCount()==0);
        assert(view.stagePosition());
        adjust(21);assert(view.stagePosition() && view.stagedCount()==1);
        step(1);adjust(100);assert(view.stagePosition() && view.stagedCount()==2);
        step(4);adjust(50);assert(view.stagePosition() && view.stagedCount()==3);
        step(1);assert(view.stagedHere() && view.position()==100);
        step(0);assert(view.position()==21);
        char line[seed::lineCapacity]{},expected[seed::lineCapacity]{};
        command(" 0 21 1 100 4 50",expected);
        std::strcpy(line,"unchanged");
        assert(!view.draftMap(engine.mixerStatus(),line) && !std::strcmp(line,"unchanged"));
        assert(!view.draftPosition(engine.mixerStatus(),line) && !std::strcmp(line,"unchanged"));
        // Review does not change staged content or the underlying owner.
        adjust(22);assert(view.beginReview() && view.reviewing() && view.reviewPages()==1);
        unsigned reviewStep=99,reviewWidth=99;
        assert(view.reviewEntry(0,reviewStep,reviewWidth) && reviewStep==0 && reviewWidth==21);
        assert(view.reviewEntry(1,reviewStep,reviewWidth) && reviewStep==1 && reviewWidth==100);
        assert(view.reviewEntry(2,reviewStep,reviewWidth) && reviewStep==4 && reviewWidth==50);
        assert(!view.reviewEntry(3,reviewStep,reviewWidth) && reviewStep==4 && reviewWidth==50);
        view.moveReview(false);view.moveReview(true);assert(view.reviewPage()==0);
        view.nudgePosition(true);view.nudgeStep(true);assert(!view.stagePosition());
        assert(view.position()==22 && view.step()==0 && view.stagedCount()==3);
        view.leaveReview();
        assert(!view.reviewing() && view.position()==22 && view.step()==0 && view.stagedCount()==3);
        assert(!view.draftMap(engine.mixerStatus(),line));
        step(6);adjust(60);assert(view.stagePosition() && view.stagedCount()==4);
        assert(view.beginReview() && view.reviewPages()==2);
        view.moveReview(true);assert(view.reviewPage()==1);
        assert(view.reviewEntry(0,reviewStep,reviewWidth) && reviewStep==6 && reviewWidth==60);
        assert(!view.reviewEntry(1,reviewStep,reviewWidth));
        assert(!view.editReviewEntry(1) && !view.editReviewEntry(99) && view.reviewing() && view.reviewPage()==1);
        assert(view.editReviewEntry(0) && !view.reviewing() && view.step()==6 && view.position()==60 && view.stagedHere());
        assert(!view.editReviewEntry(0) && view.stagedCount()==4);
        assert(view.stagePosition() && view.stagedCount()==3);
        assert(view.beginReview());
        assert(view.draftMap(engine.mixerStatus(),line) && !std::strcmp(expected,line));
        auto stale=engine.mixerStatus();stale.channels[ch-1].cycle=15;
        std::strcpy(line,"unchanged");assert(!view.draftMap(stale,line) && !std::strcmp(line,"unchanged"));
        assert(view.draftMap(engine.mixerStatus(),line));
        const unsigned initialCount=engine.studio().count;
        assert(engine.studio().lanes[ch-1].patch[seed::Width]==16);
        // Reject a whole command even when a valid base/pair came first.
        auto unchanged=[&](const char* bad,seed::Reply wanted) {
            unsigned char before[sizeof(seed::StudioData)];
            std::memcpy(before,&engine.studio(),sizeof before);
            assert(execute(bad)==wanted);
            assert(!std::memcmp(before,&engine.studio(),sizeof before));
        };
        char bad[seed::lineCapacity]{};
        for (const char* suffix:{""," 0 88 1 10 1 99"," 0 88 0 99"," 0 88 17 10"," 0 88 1 101"," 0 88 1",
                                 " 0 88 1 10 junk"," 1 0 2 0 3 0 4 0 5 0 6 0 7 0 8 0 9 0 10 0"}) {
            command(suffix,bad);unchanged(bad,seed::Reply::StudioArguments);
        }
        // Late conflict introduced after the UI draft: whole map rejects,
        // including the base and earlier available step.
        assert(execute("lock 5 4 osc 6")==seed::Reply::Updated);
        unchanged(line,seed::Reply::StudioArguments);
        assert(execute("lock 5 4 osc off")==seed::Reply::Updated);
        assert(execute("lock 5 4 width 12")==seed::Reply::Updated);
        unchanged(line,seed::Reply::StudioArguments);
        assert(execute("lock 5 4 width off")==seed::Reply::Updated);
        assert(execute("patch 5 width 17")==seed::Reply::Updated);
        unchanged(line,seed::Reply::StudioArguments);
        assert(execute("patch 5 width 16")==seed::Reply::Updated);
        std::snprintf(bad,sizeof bad,"sample routemap 5 %u %u %u 15 16 0 21 1 100",
                      unsigned(row.osc),unsigned(row.id),unsigned(row.instrument));
        unchanged(bad,seed::Reply::StudioArguments);
        std::snprintf(bad,sizeof bad,"sample routemap 5 %u %u %u 16 16 0 21 1 100",
                      row.osc==6?7u:6u,unsigned(row.id),unsigned(row.instrument));
        unchanged(bad,seed::Reply::StudioArguments);
        // Owner preflight must also fail when only one slot remains for
        // two new locks; existing non-position locks must not be touched.
        char filler[64]{};
        bool added[seed::ParamCount][64]{};
        for (unsigned p=0;p<seed::ParamCount && engine.studio().count<seed::StudioData::capacity-1;++p) {
            if (p==seed::Width || p==seed::Osc) continue;
            for (unsigned k=1;k<=row.cycle && engine.studio().count<seed::StudioData::capacity-1;++k) {
                bool exists=false;
                for (unsigned j=0;j<engine.studio().count;++j) {
                    const auto& lock=engine.studio().locks[j];
                    exists|=lock.channel==ch && lock.step==k-1 && lock.param==p;
                }
                if (exists) continue;
                std::snprintf(filler,sizeof filler,"lock 5 %u %s 1",k,seed::parameterNames[p]);
                assert(execute(filler)==seed::Reply::Updated);added[p][k-1]=true;
            }
        }
        assert(engine.studio().count==seed::StudioData::capacity-1);
        unchanged(line,seed::Reply::LocksFull);
        // Exactly one available slot accepts one new lock, then restore it.
        command(" 2 55",bad);assert(execute(bad)==seed::Reply::Updated && engine.studio().count==seed::StudioData::capacity);
        unchanged(line,seed::Reply::LocksFull);
        assert(execute("lock 5 2 width off")==seed::Reply::Updated);
        // Remove only added filler, preserving factory locks.
        for (unsigned p=0;p<seed::ParamCount;++p) {
            for (unsigned k=1;k<=row.cycle;++k) {
                if (!added[p][k-1]) continue;
                std::snprintf(filler,sizeof filler,"lock 5 %u %s off",k,seed::parameterNames[p]);
                assert(execute(filler)==seed::Reply::Updated);
            }
        }
        // Fixed studies may have other channel locks; route scope preserved.
        const unsigned beforeCount=engine.studio().count;
        assert(beforeCount==initialCount);
        const auto before=engine.studio();
        assert(execute(line)==seed::Reply::Updated);
        assert(!std::memcmp(before.locks,engine.studio().locks,beforeCount*sizeof(seed::Lock)));
        assert(!std::memcmp(before.bus,engine.studio().bus,sizeof before.bus));
        for (unsigned c=0;c<seed::mixerChannels;++c) {
            auto expectedLane=before.lanes[c];
            if (c==ch-1) expectedLane.patch[seed::Width]=21;
            assert(!std::memcmp(&expectedLane,&engine.studio().lanes[c],sizeof expectedLane));
        }
        assert(engine.studio().lanes[ch-1].patch[seed::Width]==21 && engine.studio().count==beforeCount+2);
        const auto& a=engine.studio().locks[beforeCount];
        const auto& b=engine.studio().locks[beforeCount+1];
        assert(a.channel==ch && a.step==0 && a.param==seed::Width && a.value==100);
        assert(b.channel==ch && b.step==3 && b.param==seed::Width && b.value==50);
        unchanged(line,seed::Reply::StudioArguments);
        assert(engine.status().running);
        assert(engine.inspectSampleRoutes(routes)==R::Ok && routes.rows[ch-1].blocked(1) && routes.rows[ch-1].blocked(4));
        assert(view.open(routes) && view.select(ch) && view.beginPosition() && view.stagedCount()==0);
        step(1);assert(view.stepBlocked() && !view.stagePosition());
        step(2);assert(view.stagePosition());view.leavePosition();assert(!view.stagedCount() && !view.positioning());
        assert(view.beginPosition());
        for (unsigned k=0;k<=row.cycle && view.stagedCount()<seed::Terminal::SampleRoutes::mapCapacity;++k) {
            step(k);
            if (!view.stepBlocked()) {adjust(k);assert(view.stagePosition());}
        }
        assert(view.stagedCount()==seed::Terminal::SampleRoutes::mapCapacity);
        const unsigned last=view.step();step(last+1);assert(!view.stagedHere() && !view.stepBlocked() && !view.stagePosition());
        assert(view.beginReview() && view.reviewPages()==3);
        unsigned reviewed=0,previous=0;
        for(unsigned page=0;page<3;++page){
            assert(view.reviewPage()==page);
            for(unsigned i=0;i<seed::SampleRouteView::reviewRows;++i){
                assert(view.reviewEntry(i,reviewStep,reviewWidth));
                assert(reviewStep==reviewWidth && (reviewed==0 || reviewStep>previous));
                previous=reviewStep;++reviewed;
            }
            view.moveReview(true);
        }
        assert(reviewed==9 && view.reviewPage()==2);view.moveReview(false);assert(view.reviewPage()==1);
        assert(view.reviewEntry(1,reviewStep,reviewWidth) && reviewStep>0);
        assert(view.editReviewEntry(1) && !view.reviewing());
        assert(view.step()==reviewStep && view.position()==reviewWidth && view.stagedCount()==9);
        assert(!view.draftMap(engine.mixerStatus(),line));
        const unsigned editedStep=reviewStep,editedWidth=reviewWidth+1;
        view.nudgePosition(true);assert(view.stagePosition() && view.stagedCount()==9);
        assert(view.beginReview());view.moveReview(true);
        assert(view.reviewEntry(1,reviewStep,reviewWidth) && reviewStep==editedStep && reviewWidth==editedWidth);
        assert(view.draftMap(engine.mixerStatus(),line));
        const unsigned mapCount=engine.studio().count;
        assert(execute(line)==seed::Reply::Updated && engine.studio().count==mapCount+8);
        assert(engine.studio().lanes[ch-1].patch[seed::Width]==0);
        bool foundEdited=false;
        for(unsigned i=0;i<engine.studio().count;++i) {
            const auto& lock=engine.studio().locks[i];
            if(lock.channel==ch && lock.step==editedStep-1 && lock.param==seed::Width) {
                assert(lock.value==editedWidth);foundEdited=true;
            }
        }
        assert(foundEdited);
        assert(execute("stop")==seed::Reply::Stopped);
        seed::TakeBuffer after{};
        assert(engine.exportTake(after.data(),after.size())==R::Ok && after==source);
    }
    std::puts("Atomic sample route maps: UI staging/read-only review, real typed console, late conflicts, capacity rollback, two modes and source parity.");
}
void programmedHitNavigation() {
    const auto source=fixture();
    for (const char* scene:{"study D1","study D3"}) {
        seed::Terminal engine(rate);
        seed::Player player;
        assert(engine.importTake(source.data(),source.size())==R::Ok);
        assert(player.submit(engine,scene)==seed::Reply::PresetStarted);
        seed::NativeQueue<4> fifo;
        auto execute=[&](const char* line) {
            Event in{},out{};
            assert(Event::console(in,line) && fifo.push(in) && fifo.pop(out) && fifo.empty());
            return player.submit(engine,out.line);
        };
        assert(execute("rhythm 5 64 1 32 33 64")==seed::Reply::Updated);
        assert(execute("lock 5 32 width 25")==seed::Reply::Updated);
        assert(execute("lock 5 64 osc 6")==seed::Reply::Updated);
        seed::Terminal::SampleRoutes routes{};
        assert(engine.inspectSampleRoutes(routes)==R::Ok);
        auto mixer=engine.mixerStatus();
        seed::SampleRouteView view;
        assert(view.open(routes) && view.select(5) && view.beginPosition());
        assert(view.routeCurrent(mixer) && !view.hitsOnly());
        assert(view.programmed(mixer,1) && view.programmed(mixer,32));
        assert(view.programmed(mixer,33) && view.programmed(mixer,64));
        assert(!view.programmed(mixer,0) && !view.programmed(mixer,65));
        assert(!view.programmed(mixer,2) && view.freeHitCount(mixer)==2);
        unsigned char before[sizeof(seed::StudioData)]{};
        std::memcpy(before,&engine.studio(),sizeof before);
        view.toggleHitsOnly();assert(view.hitsOnly() && view.step()==0);
        view.navigateStep(false,mixer);assert(view.step()==0);
        view.navigateStep(true,mixer);assert(view.step()==1);
        view.navigateStep(true,mixer);assert(view.step()==33);
        view.nudgePosition(true);const unsigned width=view.position();
        assert(view.stagePosition() && view.stagedCount()==1);
        view.navigateStep(true,mixer);assert(view.step()==33);
        view.navigateStep(false,mixer);assert(view.step()==1);
        view.navigateStep(false,mixer);assert(view.step()==0);
        view.nudgePosition(true);
        view.navigateStep(true,mixer);view.navigateStep(true,mixer);
        assert(view.step()==33 && view.position()==width);
        assert(!std::memcmp(before,&engine.studio(),sizeof before));
        // The live mixer may update its pattern without changing identity,
        // cycle or existing route metadata. Staged pairs remain intentional.
        assert(execute("rhythm 5 64 2 64")==seed::Reply::Updated);
        mixer=engine.mixerStatus();
        assert(view.routeCurrent(mixer) && view.freeHitCount(mixer)==1);
        assert(!view.programmed(mixer,33) && view.stagedHere());
        view.navigateStep(false,mixer);assert(view.step()==2);
        view.toggleHitsOnly();assert(!view.hitsOnly());
        view.navigateStep(true,mixer);assert(view.step()==3 && !view.programmed(mixer,3));
        view.toggleHitsOnly();
        auto stale=mixer;stale.channels[4].trackId++;
        view.navigateStep(false,stale);assert(view.step()==3 && !view.routeCurrent(stale));
        assert(!view.programmed(stale,2) && !view.freeHitCount(stale));
        assert(execute("rhythm 5 16 1")==seed::Reply::Updated);
        mixer=engine.mixerStatus();view.navigateStep(false,mixer);
        assert(view.step()==3 && !view.routeCurrent(mixer));
        assert(view.beginReview());view.toggleHitsOnly();assert(view.hitsOnly());
        view.navigateStep(false,mixer);assert(view.step()==3);
        char line[seed::lineCapacity]="unchanged";
        assert(!view.draftMap(mixer,line) && !std::strcmp(line,"unchanged"));
        view.leaveReview();
        assert(execute("rhythm 5 64 2 64")==seed::Reply::Updated);
        mixer=engine.mixerStatus();assert(view.beginReview());
        assert(view.draftMap(mixer,line));
        const unsigned locks=engine.studio().count;
        assert(execute(line)==seed::Reply::Updated && engine.studio().count==locks+1);
        assert(execute("stop")==seed::Reply::Stopped);
        seed::TakeBuffer after{};
        assert(engine.exportTake(after.data(),after.size())==R::Ok && after==source);
        assert(view.open(routes) && !view.hitsOnly() && !view.stagedCount());
    }
    std::puts("Sample hit navigation: real 64-step rhythm, low/high boundaries, lock skips, live/stale route guards, owner/source parity.");
}

void sampleDraftUndo() {
    const auto source=fixture();
    for (const char* scene:{"study D1","study D3"}) {
        seed::Terminal engine(rate);
        seed::Player player;
        assert(engine.importTake(source.data(),source.size())==R::Ok);
        assert(player.submit(engine,scene)==seed::Reply::PresetStarted);
        seed::NativeQueue<4> fifo;
        auto execute=[&](const char* line) {
            Event in{},out{};
            assert(Event::console(in,line) && fifo.push(in) && fifo.pop(out) && fifo.empty());
            return player.submit(engine,out.line);
        };
        assert(execute("lock 5 2 width 40")==seed::Reply::Updated);
        const unsigned originalLocks=engine.studio().count;
        seed::Terminal::SampleRoutes routes{};
        assert(engine.inspectSampleRoutes(routes)==R::Ok);
        seed::SampleRouteView view;
        assert(view.open(routes) && view.select(5) && view.beginPosition());
        auto width=[&](unsigned w) {while(view.position()!=w)view.nudgePosition(view.position()<w);};
        auto step=[&](unsigned s) {while(view.step()!=s)view.nudgeStep(view.step()<s);};
        unsigned char before[sizeof(seed::StudioData)]{};
        std::memcpy(before,&engine.studio(),sizeof before);
        assert(!view.canUndoStage() && !view.undoStage());
        width(21);assert(view.stagePosition() && view.canUndoStage());
        assert(view.undoStage() && !view.stagedCount() && view.step()==0 && view.position()==21);
        assert(!view.undoStage() && view.canRedoStage());
        width(66);assert(view.redoStage() && view.position()==21 && view.stagedCount()==1);
        assert(!view.redoStage() && view.undoStage() && view.canRedoStage());
        assert(view.stagePosition() && !view.redoStage());step(1);width(50);assert(view.stagePosition());
        step(4);width(80);assert(view.stagePosition());
        step(6);width(90);assert(view.stagePosition());
        // Replace then undo recalls the old width without disturbing others.
        step(1);width(51);assert(view.stagePosition());
        assert(view.undoStage() && view.step()==1 && view.position()==50 && view.stagedCount()==4);
        assert(view.redoStage() && view.position()==51 && view.stagedCount()==4);
        assert(view.undoStage() && view.position()==50);
        // Remove the middle row (swap-removal), visit a locked step, fail to
        // stage there, then recover exact original insertion order.
        assert(view.stagePosition() && view.stagedCount()==3);
        step(2);assert(view.stepBlocked() && !view.stagePosition() && view.canUndoStage());
        assert(view.undoStage() && view.step()==1 && view.position()==50 && view.stagedCount()==4);
        step(2);assert(!view.stagePosition() && view.canRedoStage());
        assert(view.beginReview() && !view.redoStage() && !view.canRedoStage());view.leaveReview();
        assert(view.redoStage() && view.stagedCount()==3 && view.step()==1 && view.position()==50);
        unsigned swappedStep=0,swappedWidth=0;
        assert(view.beginReview() && view.reviewEntry(1,swappedStep,swappedWidth));
        assert(swappedStep==6 && swappedWidth==90);view.leaveReview();
        assert(view.undoStage() && view.stagedCount()==4);
        assert(view.beginReview() && !view.canUndoStage());
        const unsigned expectedStep[]={0,1,4,6},expectedWidth[]={21,50,80,90};
        unsigned s=0,w=0;
        for(unsigned i=0;i<3;++i)assert(view.reviewEntry(i,s,w) && s==expectedStep[i] && w==expectedWidth[i]);
        view.moveReview(true);assert(view.reviewEntry(0,s,w) && s==6 && w==90);
        assert(view.editReviewEntry(0) && view.stagePosition() && view.stagedCount()==3);
        // Review itself preserves undo and never admits it while read-only.
        assert(view.beginReview() && !view.undoStage());view.leaveReview();
        assert(view.canUndoStage() && view.undoStage() && view.stagedCount()==4 && view.step()==6);
        for(unsigned i=7;view.stagedCount()<9;++i){step(i);width(i);assert(view.stagePosition());}
        step(12);assert(!view.stagePosition() && view.canUndoStage());
        assert(view.undoStage() && view.stagedCount()==8 && view.step()==11 && view.position()==11);
        assert(!view.undoStage() && !std::memcmp(before,&engine.studio(),sizeof before));
        assert(view.redoStage() && view.stagedCount()==9 && !view.redoStage());
        assert(view.undoStage() && view.canRedoStage());
        // New route metadata or leaving editor clears the draft and both directions.
        assert(view.open(routes) && view.select(5) && view.beginPosition());
        assert(!view.stagedCount() && !view.canUndoStage() && !view.redoStage());
        width(21);assert(view.stagePosition() && view.undoStage());view.leavePosition();
        assert(!view.redoStage());
        assert(!view.beginReview() && !view.canUndoStage() && !view.stagedCount());
        assert(view.beginPosition());width(21);assert(view.stagePosition());
        step(1);width(50);assert(view.stagePosition());
        step(4);width(80);assert(view.stagePosition());assert(view.stagePosition());
        assert(view.undoStage() && view.stagedCount()==3);
        assert(view.beginReview());
        char line[seed::lineCapacity]{};assert(view.draftMap(engine.mixerStatus(),line));
        assert(!std::memcmp(before,&engine.studio(),sizeof before));
        assert(execute(line)==seed::Reply::Updated && engine.studio().lanes[4].patch[seed::Width]==21);
        assert(engine.studio().count==originalLocks+2);
        bool one=false,four=false;
        for(unsigned i=0;i<engine.studio().count;++i) {
            const auto& lock=engine.studio().locks[i];
            if(lock.channel==5 && lock.param==seed::Width) {
                if(lock.step==0){assert(lock.value==50);one=true;}
                if(lock.step==3){assert(lock.value==80);four=true;}
            }
        }
        assert(one && four);
        assert(execute("stop")==seed::Reply::Stopped);
        seed::TakeBuffer after{};
        assert(engine.exportTake(after.data(),after.size())==R::Ok && after==source);
    }
    std::puts("Sample staged undo/redo: add/replace/remove, exact order/full/locked guards, real owner commit and source parity.");
}

void anchorAuditionProof() {
    using A=seed::SampleAnchorAudition;
    A::Request q{};
    assert(A::parse("sample live routes",q)==A::Parse::Pass);
    for(const char* bad:{"sample audition","sample audition grain", "sample audition grain -1",
                        "sample audition grain 101","sample audition slice 4 tail","sample audition audio 5"})
        assert(A::parse(bad,q)==A::Parse::Invalid);
    assert(A::parse("sample audition grain 100",q)==A::Parse::Ready && q.grain && q.width==100);
    assert(A::parse("sample audition slice 0",q)==A::Parse::Ready && !q.grain && q.width==0);
    seed::Sampler generator;
    generator.record();
    for(unsigned i=0;i<seed::Sampler::size;++i)
        generator.capture(float(int((i*157u+i*i*13u)%65521u)-32760)/32768.0f);
    seed::TakeBuffer source{};
    assert(generator.writeTakeWav(source.data(),source.size()));
    seed::Terminal engine(rate),control(rate);
    seed::Player player,controlPlayer;
    A audition;
    Event event{},out{};
    seed::NativeQueue<4> fifo;
    uint32_t revision=42;
    auto send=[&](A::Request request,uint32_t expected) {
        assert(A::event(request,expected,event) && fifo.push(event) && fifo.pop(out));
        const auto result=audition.ownerEvent(engine,out,revision,rate);
        ++revision;
        return result;
    };
    assert(send({true,0},revision)==A::Service::Refused); // no take
    assert(engine.importTake(source.data(),source.size())==R::Ok);
    assert(control.importTake(source.data(),source.size())==R::Ok);
    assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted);
    assert(controlPlayer.submit(control,"study D1")==seed::Reply::PresetStarted);
    assert(send({true,0},revision)==A::Service::Refused); // running
    assert(player.submit(engine,"pause")==seed::Reply::Paused);
    assert(controlPlayer.submit(control,"pause")==seed::Reply::Paused);
    assert(send({true,0},revision)==A::Service::Refused); // paused
    assert(player.submit(engine,"stop")==seed::Reply::Stopped);
    assert(controlPlayer.submit(control,"stop")==seed::Reply::Stopped);
    assert(A::eligible(engine,rate) && !A::eligible(engine,rate+1));
    assert(send({true,0},revision-1)==A::Service::Refused); // stale source/owner revision
    assert(A::event({true,0},revision,event));
    event.line[255]=1;assert(audition.ownerEvent(engine,event,revision,rate)==A::Service::Refused);
    assert(!A::event({false,101},revision,event));

    const auto before=engine.status();
    unsigned char studio[sizeof(seed::StudioData)]{};
    std::memcpy(studio,&engine.studio(),sizeof studio);
    uint32_t previous=0;
    for(bool grain:{true,false}) for(unsigned width:{0u,50u,100u}) {
        assert(send({grain,uint8_t(width)},revision)==A::Service::Armed);
        float cursor=0;
        unsigned elapsed=0,nonzero=0;
        uint32_t hash=2166136261u;
        while(audition.active()){
            int16_t block[257]{};
            assert(audition.render(engine,block,rate));
            for(auto sample:block){
                int16_t expected=0;
                if(elapsed<A::frames) {
                    const unsigned edge=std::min(elapsed,A::frames-1-elapsed);
                    const float envelope=edge<A::fade?float(edge)/A::fade:1.0f;
                    expected=int16_t(engine.sampler().play(grain,width,cursor,130.81278f/float(rate),rate)*A::gain*envelope*32767.0f);
                    if (!elapsed || elapsed==A::frames-1) assert(sample==0);
                }
                assert(sample==expected && std::abs(int(sample))<=8192);
                nonzero+=sample!=0;hash=(hash^uint16_t(sample))*16777619u;
                ++elapsed;
            }
        }
        assert(elapsed>=A::frames && nonzero && hash!=previous);
        previous=hash;
        int16_t untouched[1]={777};
        assert(!audition.render(engine,untouched,rate) && untouched[0]==777);
    }
    assert(!std::memcmp(studio,&engine.studio(),sizeof studio));
    const auto after=engine.status();
    assert(after.stopped && !after.running && after.hits==before.hits && after.beat==before.beat && after.bar==before.bar);
    seed::TakeBuffer result{};
    assert(engine.exportTake(result.data(),result.size())==R::Ok && result==source);
    // A subsequent FIFO event cancels preview before the owner applies it.
    assert(send({true,40},revision)==A::Service::Armed);
    int16_t first[256]{};assert(audition.render(engine,first,rate) && audition.active());
    assert(Event::console(event,"play") && fifo.push(event) && fifo.pop(out));
    assert(audition.ownerEvent(engine,out,revision,rate)==A::Service::Pass && !audition.active());
    ++revision;
    assert(player.submit(engine,out.line)==seed::Reply::Resumed);
    assert(controlPlayer.submit(control,"play")==seed::Reply::Resumed);
    for(unsigned i=0;i<8;++i){
        int16_t a[256]{},b[256]{};
        player.render(engine,a);controlPlayer.render(control,b);
        assert(!std::memcmp(a,b,sizeof a));
    }
    std::puts("Stopped anchor audition: 6 exact native grain/slice previews, source/owner state and resumed PCM parity, FIFO cancel/stale/rate guards.");
}

void routeAuditionShortcut() {
    using A=seed::SampleAnchorAudition;
    using U=seed::SampleRouteAuditionUi;
    using S=U::State;
    const auto source=fixture();
    seed::Terminal engine(rate);
    seed::Player player;
    assert(engine.importTake(source.data(),source.size())==R::Ok);
    assert(player.submit(engine,"study D1")==seed::Reply::PresetStarted);
    assert(player.submit(engine,"stop")==seed::Reply::Stopped);
    uint32_t sourceRevision=17,revision=99;
    seed::NativeQueue<4> fifo;
    auto enqueue=[&](const Event& e){return fifo.push(e);};
    seed::LiveTakeUi liveUi;seed::LiveTakeOwner liveOwner;
    assert(liveUi.submit("sample live routes",enqueue)==seed::LiveTakeUi::Code::Queued);
    Event inspect{};seed::LiveTakeAck ack{};
    assert(fifo.pop(inspect));
    assert(liveOwner.serviceTimed(engine,inspect,[]{return uint32_t(0);},
        [&](seed::LiveTakeAck value){ack=value;return true;},sourceRevision)==seed::LiveTakeOwner::Result::Acked);
    seed::Sampler::TakeEnvelope envelope{};seed::LiveCutInfo cut{};
    seed::Terminal::SampleRoutes routes{};
    assert(liveUi.collect(ack,envelope,cut,routes)==seed::LiveTakeUi::Code::RoutesReady);
    assert(ack.ownerSourceRevision==sourceRevision);
    seed::SampleRouteView view;
    assert(view.open(routes) && view.select(5) && view.beginPosition() && view.source()==seed::Terminal::SampleRoutes::Source::Take);
    auto mixer=engine.mixerStatus();
    view.nudgePosition(true);assert(view.stagePosition());
    const auto width=view.position(),step=view.step(),count=view.stagedCount();
    U ui;A owner;
    ui.open(ack.ownerSourceRevision);
    ui.observe(sourceRevision-1,0,S::Idle);
    assert(ui.state()==S::Idle); // route ACK preceded its screen snapshot
    auto request=[&](bool ready=true){return ui.request(view,mixer,ready,revision,sourceRevision,enqueue);};
    assert(!ui.request(view,mixer,true,revision,sourceRevision+1,enqueue) && fifo.empty() && ui.state()==S::Refused);
    assert(!request(false) && fifo.empty());
    auto stale=mixer;stale.channels[4].trackId++;
    assert(!ui.request(view,stale,true,revision,sourceRevision,enqueue) && fifo.empty());
    assert(view.beginReview() && !request() && fifo.empty());view.leaveReview();
    assert(request() && ui.pending() && ui.state()==S::Pending && !request());
    Event event{};
    assert(fifo.pop(event) && event.kind==Event::Kind::TakeAudition && event.epoch==revision &&
           event.line[0]=='G' && uint8_t(event.line[1])==width);
    ui.observe(sourceRevision,revision-1,S::Rendered);assert(ui.state()==S::Pending);
    assert(owner.ownerEvent(engine,event,revision,rate)==A::Service::Armed);
    const uint32_t firstTicket=revision++;
    ui.observe(sourceRevision,firstTicket,S::Rendering);assert(ui.state()==S::Rendering);
    int16_t block[256]{};
    float cursor=0;
    assert(owner.render(engine,block,rate));
    for(unsigned i=0;i<256;++i){
        const float f=i<A::fade?float(i)/A::fade:1.0f;
        assert(block[i]==int16_t(engine.sampler().play(true,width,cursor,130.81278f/float(rate),rate)*A::gain*f*32767.0f));
    }
    assert(!ui.cancel([](const Event&){return false;}) && ui.state()==S::Rendering);
    assert(ui.cancel(enqueue) && ui.state()==S::CancelQueued && ui.cancel(enqueue));
    assert(fifo.pop(event) && fifo.empty() && event.kind==Event::Kind::TakeAuditionCancel && event.epoch==firstTicket);
    assert(owner.ownerEvent(engine,event,revision,rate)==A::Service::Cancelled && !owner.active());
    ++revision;ui.observe(sourceRevision,firstTicket,S::Cancelled);
    assert(!ui.pending() && ui.state()==S::Cancelled);
    // Explicitly repeat unchanged selection without a new route inspection;
    // an old cancellation must not silence the newer owner request.
    assert(request() && fifo.pop(event));
    const uint32_t secondTicket=revision++;
    assert(owner.ownerEvent(engine,event,secondTicket,rate)==A::Service::Armed);
    assert(owner.ownerEvent(engine,A::cancelEvent(firstTicket),revision,rate)==A::Service::Ignored && owner.active());
    ui.observe(sourceRevision,firstTicket,S::Rendered);assert(ui.state()==S::Pending);
    while(owner.active())assert(owner.render(engine,block,rate));
    ++revision;ui.observe(sourceRevision,secondTicket,S::Rendered);assert(ui.state()==S::Rendered && !ui.pending());
    // A normal edit/transport/source event invalidates the source snapshot,
    // even if the route id, current source mode and cycle happen to match.
    assert(request() && fifo.pop(event));
    assert(owner.ownerEvent(engine,event,revision,rate)==A::Service::Armed);++revision;
    assert(Event::console(event,"stop") && owner.ownerEvent(engine,event,revision,rate)==A::Service::Pass);
    assert(!owner.active());++revision;++sourceRevision;
    ui.observe(sourceRevision,revision-1,S::Rendering);assert(!ui.pending() && ui.state()==S::Refused);
    assert(!request() && fifo.empty());
    ui.open(sourceRevision-1);ui.observe(sourceRevision,secondTicket,S::Rendered);
    assert(ui.state()==S::Refused && !ui.pending());
    assert(view.step()==step && view.position()==width && view.stagedCount()==count && view.stagedHere());
    assert(view.beginReview());
    unsigned stagedStep=99,stagedWidth=99;
    assert(view.reviewEntry(0,stagedStep,stagedWidth) && stagedStep==step && stagedWidth==width);
    view.leaveReview();
    seed::TakeBuffer after{};
    assert(engine.exportTake(after.data(),after.size())==R::Ok && after==source);
    std::puts("Direct anchor preview: exact selected width, route/source identity, pending/ACK, queue-full edit guard, targeted stale cancel and staged/source parity.");
}

void routeAuditionAB() {
    using A=seed::SampleAnchorAudition;
    using U=seed::SampleRouteAuditionUi;
    using S=U::State;
    const auto source=fixture();
    for (const char* scene:{"study D1","study D3"}) {
        seed::Terminal engine(rate);
        seed::Player player;
        assert(engine.importTake(source.data(),source.size())==R::Ok);
        assert(player.submit(engine,scene)==seed::Reply::PresetStarted);
        assert(player.submit(engine,"lock 5 4 width 83")==seed::Reply::Updated);
        assert(player.submit(engine,"stop")==seed::Reply::Stopped);
        seed::NativeQueue<4> fifo;
        auto enqueue=[&](const Event& e){return fifo.push(e);};
        seed::LiveTakeUi liveUi;seed::LiveTakeOwner liveOwner;
        uint32_t sourceRevision=27,revision=40;
        assert(liveUi.submit("sample live routes",enqueue)==seed::LiveTakeUi::Code::Queued);
        Event inspect{};seed::LiveTakeAck ack{};
        assert(fifo.pop(inspect));
        assert(liveOwner.serviceTimed(engine,inspect,[]{return uint32_t(0);},
            [&](seed::LiveTakeAck value){ack=value;return true;},sourceRevision)==seed::LiveTakeOwner::Result::Acked);
        seed::Sampler::TakeEnvelope envelope{};seed::LiveCutInfo cut{};seed::Terminal::SampleRoutes routes{};
        assert(liveUi.collect(ack,envelope,cut,routes)==seed::LiveTakeUi::Code::RoutesReady);
        seed::SampleRouteView view;
        assert(view.open(routes) && view.select(5) && view.beginPosition());
        const auto mixer=engine.mixerStatus();
        const unsigned original=routes.rows[4].width;
        assert(original==16 && routes.rows[4].blocked(4));
        unsigned known=255;
        assert(view.originalAnchorWidth(known) && known==original);
        for(unsigned i=0;i<13;++i)view.nudgePosition(true);
        const unsigned draft=view.position();
        assert(draft==29 && view.stagePosition() && view.stagedCount()==1);
        U ui;A owner;
        ui.open(ack.ownerSourceRevision);
        unsigned char studio[sizeof(seed::StudioData)]{};
        std::memcpy(studio,&engine.studio(),sizeof studio);
        auto renderSide=[&](U::Side side,unsigned expectedWidth) {
            assert(ui.request(view,mixer,true,revision,sourceRevision,enqueue,side));
            assert(ui.side()==side && ui.width()==expectedWidth && ui.state()==S::Pending);
            Event e{};assert(fifo.pop(e) && e.epoch==revision && uint8_t(e.line[1])==expectedWidth);
            const bool grains=routes.rows[4].osc==6;
            assert(e.line[0]==(grains?'G':'S'));
            const uint32_t ticket=revision++;
            assert(owner.ownerEvent(engine,e,ticket,rate)==A::Service::Armed);
            ui.observe(sourceRevision,ticket,S::Rendering);assert(ui.state()==S::Rendering);
            float cursor=0;unsigned elapsed=0,nonzero=0;uint32_t hash=2166136261u;
            while(owner.active()) {
                int16_t block[256]{};
                assert(owner.render(engine,block,rate));
                for(int16_t sample:block) {
                    const unsigned edge=std::min(elapsed,A::frames-1-elapsed);
                    const float fade=edge<A::fade?float(edge)/A::fade:1.0f;
                    const auto expected=int16_t(engine.sampler().play(grains,expectedWidth,cursor,130.81278f/float(rate),rate)*A::gain*fade*32767.0f);
                    assert(sample==expected);
                    nonzero+=sample!=0;hash=(hash^uint16_t(sample))*16777619u;++elapsed;
                }
            }
            ++revision;ui.observe(sourceRevision,ticket,S::Rendered);
            assert(ui.state()==S::Rendered && !ui.pending() && ui.side()==side && ui.width()==expectedWidth);
            assert(elapsed==A::frames && nonzero>0);
            return hash;
        };
        const uint32_t baseDraft=renderSide(U::Side::Draft,draft),baseOriginal=renderSide(U::Side::Original,original);
        assert(baseDraft!=baseOriginal && view.position()==draft && view.stagedCount()==1 && view.stagedHere());
        // An unlocked step inherits actual base width; B never follows the
        // current editing width or the staged step override.
        view.nudgeStep(true);assert(view.step()==1 && view.originalAnchorWidth(known) && known==original);
        view.nudgePosition(true);assert(view.stagePosition());
        assert(renderSide(U::Side::Draft,view.position())!=renderSide(U::Side::Original,original));
        while(view.step()<4)view.nudgeStep(true);
        known=222;assert(!view.originalAnchorWidth(known) && known==222 && view.stepBlocked());
        assert(!ui.request(view,mixer,true,revision,sourceRevision,enqueue,U::Side::Original));
        assert(fifo.empty() && ui.state()==S::Refused && ui.side()==U::Side::Original && ui.width()==255);
        // A is a dry draft at the display's base oscillator, not a claimed
        // locked-step patch; B is refused without the effective lock values.
        assert(view.stagedCount()==2 && !std::memcmp(studio,&engine.studio(),sizeof studio));
        seed::TakeBuffer after{};
        assert(engine.exportTake(after.data(),after.size())==R::Ok && after==source);
    }
    std::puts("Anchor A/B: exact draft and owner base/inherited width on both native oscillators, locked original refused, staged/source parity.");
}

void feedbackArbitration() {
    using F=seed::NativeTakeFeedback;
    using C=F::Channel;
    using L=seed::LiveTakeUi::Code;
    F feedback;
    seed::TakeBuffer buffer{},source=fixture();
    UI ui(buffer);Owner owner(buffer);
    seed::LiveTakeUi live;seed::LiveTakeOwner liveOwner;
    seed::Terminal engine(rate);
    assert(engine.importTake(source.data(),source.size())==R::Ok);
    Event ramEvent{},liveEvent{};
    Ack ramAck{};
    seed::LiveTakeAck liveAck{};
    auto ramEnqueue=[&](const Event& e){ramEvent=e;assert(feedback.admit(C::Ram,e.epoch));return true;};
    auto liveEnqueue=[&](const Event& e){liveEvent=e;assert(feedback.admit(C::Live,e.epoch));return true;};
    auto ramSubmit=[&](const char* text){feedback.dismiss();return ui.submit(text,ramEnqueue);};
    auto liveSubmit=[&](const char* text){feedback.dismiss();return live.submit(text,liveEnqueue);};
    auto serviceRam=[&]{assert(owner.service(engine,ramEvent,[&](Ack a){ramAck=a;return true;})==Result::Acked);};
    auto serviceLive=[&]{assert(liveOwner.service(engine,liveEvent,[&](seed::LiveTakeAck a){liveAck=a;return true;})==seed::LiveTakeOwner::Result::Acked);};
    auto collectRam=[&](Ack a) {
        const bool active=ui.active();
        const auto code=ui.collect(a);
        return feedback.complete(C::Ram,a.epoch,active&&!ui.active(),UI::message(code));
    };
    auto collectLive=[&](seed::LiveTakeAck a) {
        const bool active=live.active();
        seed::Sampler::TakeEnvelope envelope{};
        seed::LiveCutInfo cut{};
        const auto code=live.collect(a,envelope,cut);
        return feedback.complete(C::Live,a.epoch,active&&!live.active(),seed::LiveTakeUi::message(code));
    };
    assert(feedback.foreground()==C::None && !feedback.admit(C::None,1));
    assert(!feedback.admit(C::Ram,0) && !feedback.adopt(C::Ram));
    // Real owner ACKs, both arrival permutations; newer live intent wins.
    for (unsigned order=0;order<2;++order) {
        assert(ramSubmit("sample ram save")==Code::Queued);
        assert(liveSubmit("sample live cut 0 512 64")==L::Queued);
        serviceRam();serviceLive();
        assert(ui.active() && live.active() && feedback.foreground()==C::Live);
        if (order==0) {
            assert(!collectRam(ramAck) && ui.hasSnapshot() && feedback.foreground()==C::Live);
            assert(collectLive(liveAck));
        } else {
            assert(collectLive(liveAck));
            assert(!collectRam(ramAck));
        }
        assert(feedback.foreground()==C::None);
        assert(!feedback.outcome(C::Ram).ticket && !feedback.outcome(C::Live).ticket);
        assert(!std::strcmp(feedback.outcome(C::Ram).last,UI::message(Code::Saved)));
        assert(!std::strcmp(feedback.outcome(C::Live).last,seed::LiveTakeUi::message(L::CutReady)));
        assert(!collectLive(liveAck) && !collectRam(ramAck)); // duplicates do not present or overwrite
        assert(ramSubmit("sample ram discard")==Code::Discarded);
    }
    // A new typed draft (dismiss) prevents a completed older ACK from
    // clobbering UI. Ledger still sees exact actual controller outcome.
    assert(ramSubmit("sample ram save")==Code::Queued);
    serviceRam();
    feedback.dismiss();
    assert(!collectRam(ramAck) && ui.hasSnapshot());
    assert(ramSubmit("sample ram load")==Code::Queued);
    serviceRam();
    feedback.dismiss(); // status request can explicitly re-adopt same pending task
    assert(ui.submit("sample ram status",ramEnqueue)==Code::Waiting);
    assert(feedback.adopt(C::Ram) && feedback.foreground()==C::Ram);
    auto old=ramAck;old.epoch++;
    assert(!collectRam(old) && ui.active() && feedback.outcome(C::Ram).ticket==ramAck.epoch);
    old=ramAck;old.result=static_cast<R>(99);
    assert(collectRam(old) && ui.active() && feedback.outcome(C::Ram).ticket==ramAck.epoch);
    assert(!std::strcmp(feedback.outcome(C::Ram).last,UI::message(Code::Saved)));
    assert(collectRam(ramAck) && !ui.active());
    assert(!std::strcmp(feedback.outcome(C::Ram).last,UI::message(Code::Loaded)));
    // Queue-full admission failure cannot reserve foreground or replace ledger.
    feedback.dismiss();
    assert(ui.submit("sample ram load",[](const Event&){return false;})==Code::QueueFull);
    assert(feedback.foreground()==C::None && !feedback.outcome(C::Ram).ticket);
    assert(!std::strcmp(feedback.outcome(C::Ram).last,UI::message(Code::Loaded)));
    // Session uses existing one-flight bool ACK, no added session protocol.
    assert(feedback.admit(C::Session,1));
    assert(liveSubmit("sample live view")==L::Queued);
    assert(!feedback.complete(C::Session,1,true,"Session saved"));
    assert(!std::strcmp(feedback.outcome(C::Session).last,"Session saved"));
    serviceLive();assert(collectLive(liveAck));
    assert(feedback.admit(C::Session,1));
    feedback.dismiss();
    assert(!feedback.complete(C::Session,1,true,"Invalid session"));
    assert(!feedback.complete(C::Session,1,true,"Duplicate invalid"));
    assert(!std::strcmp(feedback.outcome(C::Session).last,"Invalid session"));
    // Late live completion cannot replace newer session intent; adoption of
    // cancelled RAM operation preserves controller's outcome too.
    assert(liveSubmit("sample live view")==L::Queued);
    serviceLive();
    assert(feedback.admit(C::Session,1));
    assert(!collectLive(liveAck));
    assert(feedback.complete(C::Session,1,true,"Session saved"));
    assert(ramSubmit("sample ram discard")==Code::Discarded);
    assert(ramSubmit("sample ram save")==Code::Queued);
    feedback.dismiss();
    assert(ui.submit("sample ram cancel",ramEnqueue)==Code::CancelPending && feedback.adopt(C::Ram));
    serviceRam();assert(collectRam(ramAck));
    assert(!ui.hasSnapshot() && !std::strcmp(feedback.outcome(C::Ram).last,UI::message(Code::Cancelled)));
    puts("Native feedback: actual RAM/live ACK permutations, draft dismiss, adopt, full/stale/fault, session ledger");
}

// Host-only SPSC ACK mock: release publishes completed result/buffer,
// acquire returns ownership. Target uses a real FreeRTOS length-one queue.
template<typename A>
class AckSlot {
public:
    bool send(A ack) noexcept {
        if (ready_.load(std::memory_order_acquire)) return false;
        ack_=ack;
        ready_.store(true,std::memory_order_release);
        return true;
    }
    bool receive(A& ack) noexcept {
        if (!ready_.load(std::memory_order_acquire)) return false;
        ack=ack_;
        ready_.store(false,std::memory_order_release);
        return true;
    }
private:
    A ack_{};
    std::atomic<bool> ready_{false};
};
void concurrent() {
    seed::TakeBuffer buffer{};
    const auto expected=fixture();
    UI ui(buffer);
    Owner owner(buffer);
    seed::NativeQueue<4> commands;
    AckSlot<Ack> acknowledgments;
    AckSlot<seed::LiveTakeAck> metadata;
    seed::LiveTakeUi liveUi; seed::LiveTakeOwner liveOwner;
    seed::TakeQueueDiag diagnostics;
    seed::LiveInspectDiag liveDiagnostics;
    const auto clock=[] {
        return uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    };
    std::atomic<bool> stop{false};
    unsigned transfers=0,ordinary=0,inspections=0;
    std::thread audio([&] {
        seed::Terminal engine(rate);
        seed::Player player;
        assert(engine.importTake(expected.data(),expected.size())==R::Ok);
        for (;;) {
            Event event{};
            if (!commands.pop(event)) {
                if (stop.load(std::memory_order_acquire)) return;
                std::this_thread::yield(); continue;
            }
            if (event.isQueuedTake()) {
                assert(owner.serviceTimed(engine,event,clock,[&](Ack ack) noexcept { return acknowledgments.send(ack); })==Result::Acked);
                ++transfers;
            } else if (event.isTakeInspect()) {
                assert(liveOwner.serviceTimed(engine,event,clock,[&](seed::LiveTakeAck ack){return metadata.send(ack);})==seed::LiveTakeOwner::Result::Acked);
                ++inspections;
            } else {
                player.submit(engine,event.line);
                ++ordinary;
            }
            int16_t block[256]{};
            player.prepare(engine);
            player.render(engine,block);
        }
    });
    auto enqueue=[&](const Event& event) noexcept {
        const uint32_t start=clock();
        const bool accepted=commands.push(event);
        diagnostics.attempt(event,accepted,start);
        return accepted;
    };
    auto submit=[&](const char* line){return ui.submit(line,enqueue);};
    auto dispatch=[&](const char* line) {
        until([&]{const auto code=submit(line); assert(code==Code::Queued || code==Code::QueueFull); return code==Code::Queued;});
    };
    auto ack=[&] {
        Ack result{};
        until([&]{return acknowledgments.receive(result);});
        const auto code=ui.collect(result);
        assert(diagnostics.acknowledge(result,!ui.active(),clock()));
        assert(diagnostics.lastRoundtripUs>=diagnostics.lastOwnerUs);
        return code;
    };
    auto console=[&](const char* text) {
        Event event{}; assert(Event::console(event,text));
        until([&]{return commands.push(event);});
    };
    // Metadata queue is independent of the still-loaned RAM buffer; service
    // at actual FIFO position after import, consume metadata before RAM ACK.
    auto inspect=[&](const seed::Sampler::TakeEnvelope& expectedEnvelope) {
        using L=seed::LiveTakeUi::Code;
        until([&]{const auto code=liveUi.submit("sample live view",[&](const Event& e){const auto start=clock();const bool accepted=commands.push(e);liveDiagnostics.attempt(e,accepted,start);return accepted;});
                  assert(code==L::Queued || code==L::Full);return code==L::Queued;});
        seed::LiveTakeAck result{};
        until([&]{return metadata.receive(result);});
        seed::Sampler::TakeEnvelope envelope{};
        assert(liveUi.collect(result,envelope)==L::Ready && !liveUi.active());
        assert(liveDiagnostics.acknowledge(result,true,clock()));
        equalEnvelope(expectedEnvelope,envelope);
    };
    seed::TakePreview originalEnvelope{};
    assert(seed::summarizeTake(expected,originalEnvelope));
    constexpr unsigned rounds=300;
    for (unsigned i=0;i<rounds;++i) {
        dispatch("sample ram save"); assert(ui.active()); assert(ack()==Code::Saved);
        assert(buffer==expected);
        console("sample reverse");
        dispatch("sample ram load");
        if (i%2==0) assert(submit("sample ram cancel")==Code::CancelTooLate);
        inspect(originalEnvelope);
        assert(ui.active()); // distinct ACK; PCM still logically loaned
        assert(ack()==(i%2==0?Code::LoadedAfterCancel:Code::Loaded));
        assert(buffer==expected);
        if (i%10==0) {
            const unsigned mode=(i/10)%3;
            if (mode==1) {
                seed::RamCutSelection selection;
                seed::TakePreview summary{};
                assert(submit("sample ram select")==Code::Select && selection.open(ui,summary));
                assert(selection.move(ui,seed::RamCutSelection::Move::StartRight));
                assert(selection.move(ui,seed::RamCutSelection::Move::EndLeft));
                assert(selection.setResolution(ui,seed::RamCutSelection::Resolution::Exact));
                assert(selection.move(ui,seed::RamCutSelection::Move::StartRight));
                char draft[seed::lineCapacity]{};
                const bool loop=(i/10)%2==0;
                assert(selection.draft(ui,draft,loop?seed::RamCutSelection::Draft::Loop:seed::RamCutSelection::Draft::Crop));
                assert(submit(draft)==(loop?Code::LoopPlanned:Code::CropPlanned));
            } else assert(submit(mode==0?"sample ram loop 12 4000 8":"sample ram normalize 80")==
                          (mode==0?Code::LoopPlanned:Code::NormalizePlanned));
            seed::TakeComparison comparison{};
            assert(submit("sample ram compare")==Code::Compare && ui.compare(comparison)==Code::Compare);
            equalEnvelope(comparison.original,originalEnvelope);
            dispatch("sample ram load");
            assert(ui.compare(comparison)==Code::Busy);
            inspect(comparison.planned);
            assert(ui.active() && ack()==Code::Loaded && buffer==expected);
            assert(submit("sample ram original")==Code::Original);
            dispatch("sample ram load");
            assert(ack()==Code::Loaded && buffer==expected);
        }
        assert(submit("sample ram discard")==Code::Discarded);
        dispatch("sample ram save");
        assert(submit("sample ram cancel")==Code::CancelPending);
        assert(ack()==Code::Cancelled && !ui.hasSnapshot());
        assert(buffer==expected);
    }
    // Read-only staging uses the SAME caller buffer before enqueue, and
    // owner cannot access it while UI prepares the next idle snapshot.
    const auto uiThread=std::this_thread::get_id();
    constexpr unsigned reads=100;
    for (unsigned i=0;i<reads;++i) {
        auto file=expected;
        file[44+2*(i%seed::Sampler::size)]^=uint8_t(i+1);
        unsigned opened=0;
        auto source=[&](unsigned slot,seed::TakeBuffer& bytes) {
            assert(std::this_thread::get_id()==uiThread && !ui.active() && !ui.hasSnapshot() && slot==1 && &bytes==&buffer);
            ++opened; bytes=file; return seed::TakeStorage::Result::Ok;
        };
        const auto code=ui.loadReadOnly(1,source,enqueue);
        assert(code==Code::Queued || code==Code::StagedQueueFull);
        if (code==Code::StagedQueueFull) dispatch("sample ram load");
        seed::TakePreview expectedFile{};
        assert(seed::summarizeTake(file,expectedFile));
        inspect(expectedFile);
        using L=seed::LiveTakeUi::Code;
        until([&]{const auto code=liveUi.submit("sample live cut 63 2048 64",[&](const Event& e){const auto start=clock();const bool accepted=commands.push(e);liveDiagnostics.attempt(e,accepted,start);return accepted;});
                  assert(code==L::Queued || code==L::Full);return code==L::Queued;});
        seed::LiveTakeAck cutAck{};
        until([&]{return metadata.receive(cutAck);});
        seed::LiveCutInfo cut{};
        seed::Sampler::TakeEnvelope unused{};
        assert(liveUi.collect(cutAck,unused,cut)==L::CutReady);
        assert(liveDiagnostics.acknowledge(cutAck,true,clock()));
        seed::Sampler::CutPoints expectedCuts{};
        assert(seed::Sampler::inspectWavCutPoints(file.data(),file.size(),expectedCuts,63,2048,64));
        const auto expectedCut=seed::LiveCutInfo::from(expectedCuts);
        assert(cut.start==expectedCut.start && cut.end==expectedCut.end && cut.flags==expectedCut.flags &&
               cut.startBefore==expectedCut.startBefore && cut.startAfter==expectedCut.startAfter &&
               cut.endBefore==expectedCut.endBefore && cut.endAfter==expectedCut.endAfter);
        until([&]{const auto code=liveUi.submit("sample live routes",[&](const Event& e){const auto start=clock();const bool accepted=commands.push(e);liveDiagnostics.attempt(e,accepted,start);return accepted;});
                  assert(code==L::Queued || code==L::Full);return code==L::Queued;});
        seed::LiveTakeAck routeAck{};
        until([&]{return metadata.receive(routeAck);});
        seed::Terminal::SampleRoutes routes{};
        assert(liveUi.collect(routeAck,unused,cut,routes)==L::RoutesReady && routes.valid() &&
               routes.source==seed::Terminal::SampleRoutes::Source::Take);
        assert(liveDiagnostics.acknowledge(routeAck,true,clock()));
        assert(ui.active() && ack()==Code::Loaded && ui.hasSnapshot() && buffer==file && opened==1);
        seed::TakePreview snapshot{}, independent{};
        assert(ui.preview(snapshot)==Code::View && seed::summarizeTake(file,independent));
        assert(snapshot.peak==independent.peak && snapshot.nonzero==independent.nonzero);
        assert(ui.submit("sample ram discard",enqueue)==Code::Discarded);
        dispatch("sample ram save");
        assert(ack()==Code::Saved && buffer==file);
        assert(ui.submit("sample ram discard",enqueue)==Code::Discarded);
    }
    stop.store(true,std::memory_order_release);
    audio.join();
    assert(transfers==rounds*3+reads*2+rounds/10*2 && ordinary==rounds);
    assert(inspections==rounds+rounds/10+reads*3);
    assert(liveDiagnostics.queue.sent==inspections && liveDiagnostics.queue.acked==inspections &&
           !liveDiagnostics.queue.pendingEpoch && !liveDiagnostics.queue.stale && !liveDiagnostics.rejected);
    assert(liveDiagnostics.view.completed==rounds+rounds/10+reads &&
           liveDiagnostics.view.ok==liveDiagnostics.view.completed && liveDiagnostics.cut.completed==reads &&
           liveDiagnostics.cut.ok==reads && liveDiagnostics.route.completed==reads && liveDiagnostics.route.ok==reads);
    std::printf("Host-only live diagnostics: view max %u us, cut max %u us, route max %u us, RTT max %u us.\n",
                unsigned(liveDiagnostics.view.maxUs),unsigned(liveDiagnostics.cut.maxUs),unsigned(liveDiagnostics.route.maxUs),
                unsigned(liveDiagnostics.queue.maxRoundtripUs));
    std::printf("Live metadata: %u concurrent owner waveform/cut/route snapshots interleaved with RAM loan and console FIFO.\n",inspections);
    assert(diagnostics.sent==transfers && diagnostics.acked==transfers && !diagnostics.pendingEpoch && !diagnostics.stale);
    std::printf("Queued RAM Take: %u concurrent owner transfers, %u console events, %u staged reads, exact ACK ownership.\n",transfers,ordinary,reads);
    std::printf("Host-only Take diagnostics: owner max %u us, roundtrip max %u us, %u queue-full responses.\n",
                unsigned(diagnostics.maxOwnerUs),unsigned(diagnostics.maxRoundtripUs),unsigned(diagnostics.full));
}
}
int main() { grammar(); sequential(); planWorkflow(); normalizeLimits(); ramCutSelection(); liveSequential(); sampleRouteWorkflow(); maximumRouteMapFormatting(); atomicRouteMap(); programmedHitNavigation(); sampleDraftUndo(); anchorAuditionProof(); routeAuditionShortcut(); routeAuditionAB(); feedbackArbitration(); concurrent(); }
