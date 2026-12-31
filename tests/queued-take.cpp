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
    assert(transfers==rounds*3+reads*2 && ordinary==rounds);
    assert(diagnostics.sent==transfers && diagnostics.acked==transfers && !diagnostics.pendingEpoch && !diagnostics.stale);
    std::printf("Queued RAM Take: %u concurrent owner transfers, %u console events, %u staged reads, exact ACK ownership.\n",transfers,ordinary,reads);
    std::printf("Host-only Take diagnostics: owner max %u us, roundtrip max %u us, %u queue-full responses.\n",
                unsigned(diagnostics.maxOwnerUs),unsigned(diagnostics.maxRoundtripUs),unsigned(diagnostics.full));
}
}
int main() { grammar(); sequential(); concurrent(); }
