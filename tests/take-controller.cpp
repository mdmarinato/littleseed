#include "../firmware/src/take_controller.h"
#include "../firmware/src/session.h"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {
using C = seed::TakeController;
using S = seed::TakeStorage::Result;
using O = C::Operation;
using P = C::Phase;
using R = C::Outcome;
using D = C::Dispatch;
using X = C::Cancellation;
using Owner = seed::Terminal::TakeResult;
constexpr unsigned rate = seed::Sampler::wavRate;

static_assert(sizeof(C::Buffer) == 16428 && seed::Session::capacity == 12288);

C::Buffer fixture(unsigned variant = 0) {
    seed::Sampler sampler;
    sampler.record();
    for (unsigned i = 0; i < seed::Sampler::size; ++i)
        sampler.capture((i + variant) % 64 < 32 ? 0.25f : -0.5f);
    C::Buffer bytes{};
    assert(sampler.writeTakeWav(bytes.data(), bytes.size()));
    return bytes;
}

class MockStorage final : public seed::TakeStorage {
public:
    const std::thread::id ui = std::this_thread::get_id();
    C::Buffer source = fixture(), saved{};
    unsigned reads = 0, writes = 0;
    Result readResult = Result::Ok, writeResult = Result::Ok;

    Result read(C::Buffer& bytes) override {
        assert(std::this_thread::get_id() == ui);
        ++reads;
        if (readResult == Result::Ok) bytes = source;
        else bytes[0] = 0xee; // simulate a partially failed read
        return readResult;
    }
    Result write(const C::Buffer& bytes) override {
        assert(std::this_thread::get_id() == ui);
        ++writes;
        if (writeResult == Result::Ok || writeResult == Result::PublishedPending) saved = bytes;
        return writeResult;
    }
};

C::Ticket queue(C& controller) {
    C::Ticket queued;
    assert(controller.dispatch([&](C::Ticket t) noexcept {
        queued = t;
        return true;
    }) == D::Queued);
    assert(queued.epoch != 0);
    return queued;
}

void owner(C& controller, seed::Terminal& engine) {
    const auto ticket = queue(controller);
    assert(controller.status().phase == P::WaitingOwner);
    assert(controller.service(engine, ticket));
    controller.poll();
}

void verifyTake(seed::Terminal& engine, const C::Buffer& expected) {
    C::Buffer out{};
    assert(engine.exportTake(out.data(), out.size()) == Owner::Ok && out == expected);
}

void basicWorkflow() {
    seed::Terminal engine(rate);
    C::Buffer bytes{};
    MockStorage storage;
    C controller(bytes, storage);
    seed::Session before;
    seed::Hotkeys keys;
    before.packKeys(keys);
    assert(before.save(engine));

    assert(controller.begin(O::Import) && controller.status().phase == P::Prepared);
    assert(storage.reads == 1 && storage.writes == 0);
    assert(!controller.begin(O::Export) && !controller.reset() && !controller.commitExport());
    C::Ticket stale;
    assert(controller.dispatch([&](C::Ticket t) noexcept { stale = t; return false; }) == D::Retry);
    assert(controller.status().phase == P::Prepared && storage.reads == 1);
    storage.source = fixture(5); // backend changes while queue was full
    const auto imported = bytes;
    const auto ticket = queue(controller);
    assert(ticket.epoch > stale.epoch && !controller.service(engine, stale));
    controller.poll();
    assert(controller.status().phase == P::WaitingOwner && storage.writes == 0);
    assert(!controller.reset() && !controller.commitExport() && !controller.begin(O::Import));
    assert(controller.service(engine, ticket) && !controller.service(engine, ticket));
    assert(controller.status().phase == P::WaitingOwner); // UI alone advances state
    controller.poll();
    assert(controller.status().phase == P::Finished && controller.status().outcome == R::Success);
    assert(controller.status().ownerReceived && controller.status().owner == Owner::Ok);
    verifyTake(engine, imported);
    seed::Session after;
    after.packKeys(keys);
    assert(after.save(engine) && before.size == after.size && !std::memcmp(before.bytes, after.bytes, before.size));
    assert(!controller.begin(O::Export) && controller.reset());

    assert(controller.begin(O::Export) && storage.reads == 1);
    owner(controller, engine);
    assert(controller.status().phase == P::ReadyToSave && storage.writes == 0 && bytes == imported);
    controller.poll(); // no I/O even after ACK
    assert(!controller.reset() && storage.writes == 0);
    assert(controller.commitExport() && controller.status().outcome == R::Success);
    assert(storage.writes == 1 && storage.saved == imported);
    assert(!controller.commitExport() && controller.reset());
}

void cancellation() {
    seed::Terminal engine(rate);
    C::Buffer bytes{};
    MockStorage storage;
    C controller(bytes, storage);
    auto original = fixture(8);
    assert(engine.importTake(original.data(), original.size()) == Owner::Ok);

    // Cancel prepared import, then after enqueue but before claim.
    assert(controller.begin(O::Import));
    assert(controller.cancel() == X::Cancelled && controller.status().outcome == R::Cancelled);
    verifyTake(engine, original);
    assert(controller.reset() && controller.begin(O::Import));
    const auto stale = queue(controller);
    assert(controller.cancel() == X::AwaitOwner && controller.cancel() == X::AwaitOwner);
    assert(!controller.reset() && !controller.service(engine, stale));
    controller.poll();
    assert(controller.status().outcome == R::Cancelled && !controller.status().ownerReceived);
    verifyTake(engine, original);
    assert(controller.reset());

    // Once the owner imported, cancellation cannot undo it. Keep the real
    // successful result, not a false "cancelled" report.
    assert(controller.begin(O::Import));
    const auto t = queue(controller);
    assert(!controller.service(engine, stale) && controller.service(engine, t));
    assert(controller.cancel() == X::TooLate && controller.cancel() == X::TooLate);
    controller.poll();
    assert(controller.status().outcome == R::Success && controller.status().cancelTooLate);
    assert(controller.status().ownerReceived && controller.status().owner == Owner::Ok);
    verifyTake(engine, storage.source);
    assert(controller.reset());

    // A late export cancellation discards the acknowledged snapshot; even
    // a completed owner copy cannot trigger a disk write on its own.
    assert(controller.begin(O::Export));
    auto ex = queue(controller);
    assert(controller.service(engine, ex));
    assert(controller.cancel() == X::AwaitOwner);
    controller.poll();
    assert(controller.status().outcome == R::Cancelled && controller.status().ownerReceived);
    assert(storage.writes == 0 && !controller.commitExport() && controller.reset());

    assert(controller.begin(O::Export));
    owner(controller, engine);
    assert(controller.status().phase == P::ReadyToSave);
    assert(controller.cancel() == X::Cancelled && controller.status().outcome == R::Cancelled);
    assert(storage.writes == 0 && !controller.commitExport() && controller.reset());

    assert(controller.begin(O::Export));
    assert(controller.cancel() == X::Cancelled && controller.reset());
    assert(controller.cancel() == X::NotActive);
}

void storageFailuresAndRetry() {
    seed::Terminal engine(rate);
    C::Buffer bytes{};
    MockStorage storage;
    C controller(bytes, storage);
    auto original = fixture(17);
    assert(engine.importTake(original.data(), original.size()) == Owner::Ok);

    for (auto failure : {S::Missing, S::Unavailable, S::IoError, S::Invalid}) {
        storage.readResult = failure;
        const auto reads = storage.reads;
        assert(controller.begin(O::Import));
        assert(controller.status().phase == P::Finished && controller.status().outcome == R::StorageFailed);
        assert(controller.status().storage == failure && !controller.status().ownerReceived);
        assert(storage.reads == reads + 1);
        assert(controller.dispatch([](C::Ticket) noexcept {assert(false); return false;}) == D::NotPrepared);
        verifyTake(engine, original);
        assert(!controller.commitExport() && controller.reset());
    }
    storage.readResult = S::Ok;

    assert(controller.begin(O::Export));
    owner(controller, engine);
    assert(controller.status().phase == P::ReadyToSave);
    for (auto failure : {S::Unavailable, S::IoError}) {
        storage.writeResult = failure;
        const auto writes = storage.writes;
        assert(controller.commitExport());
        assert(controller.status().phase == P::ReadyToSave && controller.status().outcome == R::StorageFailed);
        assert(controller.status().storage == failure && storage.writes == writes + 1 && bytes == original);
        controller.poll();
        assert(storage.writes == writes + 1 && !controller.reset());
    }
    // The engine may change after the snapshot ACK; retry publishes the
    // exact earlier bytes, without another mailbox service or backend read.
    auto changed = fixture(5);
    assert(engine.importTake(changed.data(), changed.size()) == Owner::Ok);
    storage.writeResult = S::Ok;
    assert(controller.commitExport() && controller.status().outcome == R::Success);
    assert(storage.saved == original && controller.reset());
    verifyTake(engine, changed);

    for (auto failure : {S::Conflict, S::Pending, S::PublishedPending, S::Invalid}) {
        storage.writeResult = failure;
        assert(controller.begin(O::Export));
        owner(controller, engine);
        const auto writes = storage.writes;
        assert(controller.commitExport());
        assert(controller.status().phase == P::Finished && controller.status().outcome == R::StorageFailed);
        assert(controller.status().storage == failure && storage.writes == writes + 1);
        controller.poll();
        assert(!controller.commitExport() && storage.writes == writes + 1 && controller.reset());
    }

    storage.writeResult = S::Unavailable;
    assert(controller.begin(O::Export));
    owner(controller, engine);
    assert(controller.commitExport() && controller.status().phase == P::ReadyToSave);
    const auto writes = storage.writes;
    assert(controller.cancel() == X::Cancelled && !controller.commitExport());
    assert(storage.writes == writes && controller.reset());
}

void ownerFailures() {
    seed::Terminal engine(rate), wrongRate(48000);
    C::Buffer bytes{};
    MockStorage storage;
    C controller(bytes, storage);
    assert(controller.begin(O::Export));
    owner(controller, engine);
    assert(controller.status().outcome == R::OwnerFailed && controller.status().owner == Owner::Incomplete);
    assert(storage.writes == 0 && controller.reset());
    assert(controller.begin(O::Import));
    owner(controller, wrongRate);
    assert(controller.status().outcome == R::OwnerFailed && controller.status().owner == Owner::WrongRate && controller.reset());
    storage.source[0] ^= 1;
    assert(controller.begin(O::Import));
    owner(controller, engine);
    assert(controller.status().outcome == R::OwnerFailed && controller.status().owner == Owner::Invalid);
    assert(controller.reset());
    storage.source[0] ^= 1;
    assert(engine.submit("kick1 808 house1") == seed::Reply::Started);
    assert(controller.begin(O::Import));
    owner(controller, engine);
    assert(controller.status().outcome == R::OwnerFailed && controller.status().owner == Owner::Busy && controller.reset());
    assert(engine.submit("pause") == seed::Reply::Paused);
    assert(controller.begin(O::Export));
    owner(controller, engine);
    assert(controller.status().outcome == R::OwnerFailed && controller.status().owner == Owner::Busy);
    assert(storage.writes == 0 && !controller.commitExport() && controller.reset());
}

template<class Action>
void until(Action&& action) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!action()) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::yield();
    }
}

void threadedUiOwner() {
    C::Buffer bytes{};
    MockStorage storage;
    C controller(bytes, storage);
    std::atomic<uint32_t> queued{0};
    std::atomic<bool> stop{false};
    unsigned serviced = 0, stale = 0;
    std::thread audio([&] {
        seed::Terminal engine(rate);
        for (;;) {
            auto epoch = queued.exchange(0, std::memory_order_acq_rel);
            if (epoch) {
                if (controller.service(engine, {epoch})) ++serviced;
                else ++stale;
                for (unsigned i=0; i<256; ++i) engine.sample();
            } else if (stop.load(std::memory_order_acquire)) {
                // UI waits for the queue to drain before shutdown.
                return;
            } else std::this_thread::yield();
        }
    });
    auto dispatch = [&]{
        return controller.dispatch([&](C::Ticket ticket) noexcept {
            uint32_t empty = 0;
            return queued.compare_exchange_strong(empty, ticket.epoch, std::memory_order_release, std::memory_order_relaxed);
        });
    };
    auto ready = [&]{
        until([&]{return dispatch() == D::Queued;});
        until([&]{
            controller.poll();
            return controller.status().phase != P::WaitingOwner;
        });
    };
    auto expected = storage.source;
    assert(controller.begin(O::Import));
    ready();
    assert(controller.status().outcome == R::Success && controller.reset());
    for (unsigned i=0; i<200; ++i) {
        storage.source = fixture(i);
        assert(controller.begin(O::Import));
        until([&]{return dispatch() == D::Queued;});
        if (i%2 == 0) controller.cancel();
        until([&]{controller.poll(); return controller.status().phase != P::WaitingOwner;});
        if (controller.status().outcome == R::Success) expected = storage.source;
        else assert(controller.status().outcome == R::Cancelled);
        assert(controller.reset());

        assert(controller.begin(O::Export));
        until([&]{return dispatch() == D::Queued;});
        if (i%3 == 0) controller.cancel();
        until([&]{controller.poll(); return controller.status().phase != P::WaitingOwner;});
        if (controller.status().phase == P::ReadyToSave) {
            const auto writes = storage.writes;
            assert(controller.commitExport() && controller.status().outcome == R::Success);
            assert(storage.writes == writes + 1 && storage.saved == expected);
        } else assert(controller.status().outcome == R::Cancelled);
        assert(controller.reset());
    }
    until([&]{return queued.load(std::memory_order_acquire) == 0;});
    stop.store(true, std::memory_order_release);
    audio.join();
    assert(serviced + stale == 401);
    assert(storage.reads == 201);
    std::printf("Take controller: 401 concurrent FIFO tickets, %u serviced, %u stale; "
                "%u UI-only reads, %u UI-only commits; %zu-byte controller, %zu-byte caller buffer.\n",
                serviced, stale, storage.reads, storage.writes, sizeof(C), sizeof(C::Buffer));
}

} // namespace

int main() {
    basicWorkflow();
    cancellation();
    storageFailuresAndRetry();
    ownerFailures();
    threadedUiOwner();
}
