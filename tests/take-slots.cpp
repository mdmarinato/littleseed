#include "../firmware/src/take_slots.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <utility>

namespace {
using Slots = seed::TakeSlots;
using Cmd = seed::TakeSlotCommand;
using K = Cmd::Kind;
using Code = Slots::Code;
using Result = seed::TakeStorage::Result;
using Owner = seed::Terminal::TakeResult;

Slots::Buffer fixture(unsigned offset = 0) {
    seed::Sampler sampler;
    sampler.record();
    for (unsigned i = 0; i < seed::Sampler::size; ++i)
        sampler.capture((i + offset) % 32 < 16 ? 0.6f : -0.4f);
    Slots::Buffer bytes{};
    assert(sampler.writeTakeWav(bytes.data(), bytes.size()));
    return bytes;
}

void grammar() {
    for (unsigned i = 1; i <= Cmd::count; ++i) {
        char line[32], name[16];
        std::snprintf(name, sizeof name, "take%u.wav", i);
        assert(!std::strcmp(Cmd::filename(i), name));
        std::snprintf(line, sizeof line, "\t sample\t save %u\t ", i);
        auto cmd = Cmd::parse(line);
        assert(cmd.kind == K::Save && cmd.slot == i);
        std::snprintf(line, sizeof line, "sample load %u", i);
        cmd = Cmd::parse(line);
        assert(cmd.kind == K::Load && cmd.slot == i);
    }
    assert(!Cmd::filename(0) && !Cmd::filename(5) && !Cmd::filename(~0u));
    assert(Cmd::parse("sample status").kind == K::Status);
    assert(Cmd::parse("sample retry \t").kind == K::Retry);
    assert(Cmd::parse(" sample cancel").kind == K::Cancel);
    for (auto line : {"sample save", "sample load", "sample save 0", "sample load 5",
                      "sample save 01", "sample load +1", "sample save 1/../../x",
                      "sample load ../take1.wav", "sample save 1;stop",
                      "sample save 1 extra", "sample status 1", "sample cancel now",
                      "sample retry 1", "sample save -1"}) assert(Cmd::parse(line).kind == K::Invalid);
    for (auto line : {"sample capture", "sample builtin", "sample reverse", "sample trim", "sample rotate -128", "sample normalize 80", "sample fade 64 128", "sample", "sampled save 1",
                      "help sample capture", "stop", "save 1", "load 2", "chain study A1 A2"})
        assert(Cmd::parse(line).kind == K::Pass);
    char oversized[seed::lineCapacity + 1];
    std::memset(oversized, 'x', sizeof oversized - 1);
    oversized[sizeof oversized - 1] = 0;
    assert(Cmd::parse(oversized).kind == K::Invalid);
}

class MockBank final : public seed::TakeSlotBank {
public:
    Slots::Buffer source = fixture(), saved{};
    Result readResult = Result::Ok, writeResult = Result::Ok;
    unsigned reads = 0, writes = 0, readSlot = 0, writeSlot = 0;
    Result read(unsigned slot, Slots::Buffer& bytes) override {
        assert(Cmd::filename(slot));
        ++reads;
        readSlot = slot;
        if (readResult == Result::Ok) bytes = source;
        return readResult;
    }
    Result write(unsigned slot, const Slots::Buffer& bytes) override {
        assert(Cmd::filename(slot));
        ++writes;
        writeSlot = slot;
        if (writeResult == Result::Ok || writeResult == Result::PublishedPending) saved = bytes;
        return writeResult;
    }
};

void workflow() {
    seed::Terminal engine(seed::Sampler::wavRate);
    Slots::Buffer bytes{}, out{};
    MockBank bank;
    Slots router(bytes, bank);
    Slots::Ticket ticket{}, stale{};
    bool full = true;
    unsigned enqueues = 0;
    auto enqueue = [&](Slots::Ticket t) noexcept {
        ++enqueues;
        if (full) { stale = t; return false; }
        ticket = t;
        return true;
    };
    auto submit = [&](const char* line) { return router.submit(line, enqueue); };
    assert(submit("sample capture").code == Code::Pass);
    assert(submit("sample builtin").code == Code::Pass);
    assert(submit("sample load ../take1.wav").code == Code::Usage);
    assert(enqueues == 0 && bank.reads == 0 && bank.writes == 0);
    assert(submit("sample status").code == Code::Idle);
    assert(submit("sample retry").code == Code::Nothing);
    assert(submit("sample load 2").code == Code::QueueFull);
    assert(enqueues == 1 && bank.reads == 1 && bank.readSlot == 2);
    assert(submit("sample save 3").code == Code::Busy && bank.writes == 0);
    bank.source = fixture(7);
    auto expected = bytes;
    full = false;
    assert(submit("sample retry").code == Code::Queued && bank.reads == 1);
    assert(!router.service(engine, stale));
    assert(router.poll().code == Code::Waiting && bank.writes == 0);
    assert(router.service(engine, ticket));
    assert(submit("sample status").code == Code::Waiting); // UI has not acknowledged
    assert(router.poll().code == Code::Loaded);
    assert(engine.exportTake(out.data(), out.size()) == Owner::Ok && out == expected);
    // The save authorized one commit at UI poll, not during owner service.
    assert(submit("sample save 4").code == Code::Queued);
    assert(router.service(engine, ticket) && bank.writes == 0);
    bank.writeResult = Result::Unavailable;
    assert(router.poll().code == Code::RetryStorage && bank.writes == 1 && bank.writeSlot == 4);
    assert(router.poll().code == Code::RetryStorage && bank.writes == 1); // never implicit retry
    assert(submit("sample load 1").code == Code::Busy);
    auto changed = fixture(12);
    assert(engine.importTake(changed.data(), changed.size()) == Owner::Ok);
    bank.writeResult = Result::Ok;
    assert(submit("sample retry").code == Code::Saved && bank.writes == 2 && bank.saved == expected);
    assert(router.poll().code == Code::Saved && bank.writes == 2);
    assert(submit("sample retry").code == Code::Nothing);

    // Early cancellation leaves a stale FIFO event harmless after reuse.
    assert(submit("sample save 1").code == Code::Queued);
    const auto cancelled = ticket;
    assert(submit("sample cancel").code == Code::CancelPending);
    assert(submit("sample load 2").code == Code::Busy);
    assert(router.poll().code == Code::Cancelled && bank.writes == 2);
    assert(submit("sample load 3").code == Code::Queued && bank.readSlot == 3);
    assert(!router.service(engine, cancelled) && router.service(engine, ticket));
    assert(submit("sample cancel").code == Code::CancelTooLate);
    assert(router.poll().code == Code::LoadedAfterCancel);
    assert(engine.exportTake(out.data(), out.size()) == Owner::Ok && out == bank.source);
    // Late export cancel suppresses the write before UI acknowledges.
    assert(submit("sample save 1").code == Code::Queued && router.service(engine, ticket));
    assert(submit("sample cancel").code == Code::CancelPending);
    assert(router.poll().code == Code::Cancelled && bank.writes == 2);

    for (const auto& pair : {std::pair{Result::Missing, Code::Missing},
                           std::pair{Result::Invalid, Code::InvalidTake},
                           std::pair{Result::Unavailable, Code::StorageUnavailable},
                           std::pair{Result::IoError, Code::StorageFailure}}) {
        bank.readResult = pair.first;
        const auto previous = enqueues;
        assert(submit("sample load 1").code == pair.second);
        assert(enqueues == previous);
    }
    bank.readResult = Result::Ok;
    for (const auto& pair : {std::pair{Result::Conflict, Code::Conflict},
                           std::pair{Result::Pending, Code::RecoveryPending},
                           std::pair{Result::PublishedPending, Code::PublishedPending}}) {
        bank.writeResult = pair.first;
        assert(submit("sample save 2").code == Code::Queued && router.service(engine, ticket));
        const auto previous = bank.writes;
        assert(router.poll().code == pair.second && bank.writes == previous + 1);
        assert(submit("sample retry").code == Code::Nothing && bank.writes == previous + 1);
    }
    assert(engine.submit("kick1 808 house1") == seed::Reply::Started);
    assert(submit("sample load 1").code == Code::Queued && router.service(engine, ticket));
    assert(router.poll().code == Code::StopFirst);
    assert(!router.active());
    std::printf("Take slots: grammar, fixed names, routing, storage retry/cancel/late ACK, owner guard passed; %zu-byte router.\n", sizeof(Slots));
}
} // namespace

int main() { grammar(); workflow(); }
