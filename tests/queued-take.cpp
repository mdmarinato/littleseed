#include "../firmware/src/queued_take.h"
#include "../firmware/src/take_diag.h"
#include "../firmware/src/library.h"
#include <atomic>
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
    assert(submit("sample ram crop 0 8 0")==Code::Empty && !sent);
    assert(engine.importTake(original.data(),original.size())==R::Ok);
    assert(submit("sample ram save")==Code::Queued && service()==Code::Saved && buffer==original);
    constexpr const char* plans[]={
        "sample ram crop 0 8192 0","sample ram crop 0 3 1","sample ram crop 0 2 1",
        "sample ram crop 0 8192 4096","sample ram crop 1 4097 67","sample ram crop 8191 8192 0",
        "sample ram crop 63 2048 0","sample ram crop 0 4 2",
        "sample ram loop 0 8192 0","sample ram loop 0 1 0","sample ram loop 1 2 0",
        "sample ram loop 8191 8192 0","sample ram loop 0 4 2","sample ram loop 0 8192 4096",
        "sample ram loop 3 101 7","sample ram loop 63 2048 0","sample ram loop 1 8192 191",
        "sample ram loop 0 17 8"
    };
    for (const char* plan:plans) {
        const auto before=sent;
        const bool loop=std::strstr(plan," loop ")!=nullptr;
        const auto selection=loop?Code::LoopPlanned:Code::CropPlanned;
        assert(submit(plan)==selection && ui.loopPlanned()==loop && ui.cropPlanned()!=loop &&
               ui.status()==selection && before==sent);
        assert(buffer==original && engine.exportTake(result.data(),result.size())==R::Ok && result==original);
        assert(submit("sample ram crop 1 1 0")==Code::Usage && ui.status()==selection);
        seed::TakePreview preview{},expectedPreview{};
        assert(ui.preview(preview)==Code::View);
        seed::TakeBrowser browser;
        assert(browser.ram(preview,ui.previewSource()) && browser.source==(loop?seed::TakeBrowser::Source::RamLoop:seed::TakeBrowser::Source::RamCrop));
        char command[seed::lineCapacity]{};
        assert(browser.loadCommand(0,false,command) && !std::strcmp(command,"sample ram load"));
        char legacy[64]{};
        std::snprintf(legacy,sizeof legacy,"sample %s",plan+11); // remove "sample ram "
        assert(reference.importTake(original.data(),original.size())==R::Ok);
        assert(reference.submit(legacy)==seed::Reply::Updated);
        seed::TakeBuffer expected{};
        assert(reference.exportTake(expected.data(),expected.size())==R::Ok);
        assert(seed::summarizeTake(expected,expectedPreview));
        assert(preview.peak==expectedPreview.peak && preview.nonzero==expectedPreview.nonzero);
        for (unsigned i=0;i<seed::TakePreview::bins;++i)
            assert(preview.waveform[i].minimum==expectedPreview.waveform[i].minimum &&
                   preview.waveform[i].maximum==expectedPreview.waveform[i].maximum);
        assert(ui.submit(command,[](const Event&){return false;})==Code::QueueFull && ui.status()==selection);
        assert(submit(command)==Code::Queued && ui.active());
        assert(submit("sample ram original")==Code::Busy && submit(plan)==Code::Busy);
        assert(ui.preview(preview)==Code::Busy);
        assert(ui.collect({pending.epoch+1,pending.kind,R::Ok})==Code::StaleAck && ui.active());
        assert(service()==Code::Loaded && buffer==original);
        assert(engine.exportTake(result.data(),result.size())==R::Ok && result==expected);
        assert(submit("sample ram original")==Code::Original && !ui.cropPlanned() && !ui.loopPlanned());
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
    assert(submit("sample ram discard")==Code::Discarded && !ui.cropPlanned() && !ui.loopPlanned());
    assert(submit("sample ram save")==Code::Queued && service()==Code::Saved && !ui.cropPlanned() && !ui.loopPlanned());
    assert(buffer==original);
    puts("RAM plans: 18 exact legacy-engine crop/loop comparisons, virtual preview, immutable source, retry and owner guards");
}

// Host-only SPSC ACK mock: release publishes completed result/buffer,
// acquire returns ownership. Target uses a real FreeRTOS length-one queue.
class AckSlot {
public:
    bool send(Ack ack) noexcept {
        if (ready_.load(std::memory_order_acquire)) return false;
        ack_=ack;
        ready_.store(true,std::memory_order_release);
        return true;
    }
    bool receive(Ack& ack) noexcept {
        if (!ready_.load(std::memory_order_acquire)) return false;
        ack=ack_;
        ready_.store(false,std::memory_order_release);
        return true;
    }
private:
    Ack ack_{};
    std::atomic<bool> ready_{false};
};
void concurrent() {
    seed::TakeBuffer buffer{};
    const auto expected=fixture();
    UI ui(buffer);
    Owner owner(buffer);
    seed::NativeQueue<4> commands;
    AckSlot acknowledgments;
    seed::TakeQueueDiag diagnostics;
    const auto clock=[] {
        return uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    };
    std::atomic<bool> stop{false};
    unsigned transfers=0,ordinary=0;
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
    constexpr unsigned rounds=300;
    for (unsigned i=0;i<rounds;++i) {
        dispatch("sample ram save"); assert(ui.active()); assert(ack()==Code::Saved);
        assert(buffer==expected);
        console("sample reverse");
        dispatch("sample ram load");
        if (i%2==0) assert(submit("sample ram cancel")==Code::CancelTooLate);
        assert(ack()==(i%2==0?Code::LoadedAfterCancel:Code::Loaded));
        assert(buffer==expected);
        if (i%10==0) {
            const bool loop=i%20==0;
            assert(submit(loop?"sample ram loop 12 4000 8":"sample ram crop 12 4000 8")==
                   (loop?Code::LoopPlanned:Code::CropPlanned));
            dispatch("sample ram load");
            assert(ack()==Code::Loaded && buffer==expected);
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
        assert(ack()==Code::Loaded && ui.hasSnapshot() && buffer==file && opened==1);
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
    assert(diagnostics.sent==transfers && diagnostics.acked==transfers && !diagnostics.pendingEpoch && !diagnostics.stale);
    std::printf("Queued RAM Take: %u concurrent owner transfers, %u console events, %u staged reads, exact ACK ownership.\n",transfers,ordinary,reads);
    std::printf("Host-only Take diagnostics: owner max %u us, roundtrip max %u us, %u queue-full responses.\n",
                unsigned(diagnostics.maxOwnerUs),unsigned(diagnostics.maxRoundtripUs),unsigned(diagnostics.full));
}
}
int main() { grammar(); sequential(); planWorkflow(); concurrent(); }
