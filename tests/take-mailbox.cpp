#include "../firmware/src/take_mailbox.h"
#include "../firmware/src/session.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <type_traits>

namespace {
using Mail = seed::TakeMailbox;
using Op = Mail::Operation;
using Admission = Mail::Admission;
using Completion = Mail::Completion;
using Result = seed::Terminal::TakeResult;
using Clock = std::chrono::steady_clock;

static_assert(sizeof(Mail::Ticket) == sizeof(uint32_t));
static_assert(std::is_trivially_copyable<Mail::Ticket>::value);
static_assert(sizeof(Mail::Buffer) == 16428);
static_assert(seed::Session::capacity == 12288);
static_assert(sizeof(Mail::Buffer) > seed::Session::capacity);
constexpr unsigned rate = seed::Sampler::wavRate;

Mail::Buffer syntheticTake() {
    seed::Sampler sampler;
    sampler.record();
    for (unsigned i = 0; i < seed::Sampler::size; ++i) sampler.capture(i % 32 ? 0.25f : -0.25f);
    Mail::Buffer bytes{};
    assert(sampler.writeTakeWav(bytes.data(), bytes.size()));
    return bytes;
}

Mail::Ticket admit(Mail& mail, Op op, Mail::Buffer& bytes) {
    Mail::Ticket queued;
    const auto offer = mail.submit(op, bytes, [&](Mail::Ticket t) noexcept {
        queued = t;
        return true;
    });
    assert(offer.state == Admission::Accepted && offer.ticket.epoch == queued.epoch);
    return queued;
}

Result complete(Mail& mail, seed::Terminal& engine, Op op, Mail::Buffer& bytes) {
    auto t = admit(mail, op, bytes);
    assert(mail.service(engine, t));
    const auto receipt = mail.collect(t);
    assert(receipt.state == Completion::Completed);
    return receipt.result;
}

void admissionAndCancellation() {
    seed::Terminal engine(rate);
    Mail mail;
    auto bytes = syntheticTake();
    Mail::Buffer out{};
    out.fill(0x5a);
    auto t = admit(mail, Op::Export, out);
    assert(mail.collect(t).state == Completion::Pending);
    auto neverQueue = [](Mail::Ticket) noexcept { assert(false); return false; };
    assert(mail.submit(Op::Import, bytes, neverQueue).state == Admission::Busy);
    assert(!mail.service(engine, {}) && !mail.service(engine, {UINT32_MAX}));
    assert(mail.collect({t.epoch + 1}).state == Completion::Stale);
    assert(mail.service(engine, t));
    assert(!mail.service(engine, t) && !mail.cancel(t));
    assert(mail.submit(Op::Import, bytes, neverQueue).state == Admission::Busy); // awaiting ACK
    auto receipt = mail.collect(t);
    assert(receipt.state == Completion::Completed && receipt.result == Result::Incomplete);
    assert(std::all_of(out.begin(), out.end(), [](uint8_t b) {return b == 0x5a;}));
    assert(mail.collect(t).state == Completion::Stale);

    // Even if a failed adapter leaked a queue event, the cancelled epoch
    // cannot apply to a later offer. The producer immediately owns its buffer.
    Mail::Ticket rejected;
    auto full = mail.submit(Op::Import, bytes, [&](Mail::Ticket queued) noexcept {
        rejected = queued;
        return false;
    });
    assert(full.state == Admission::QueueFull && full.ticket.epoch == 0);
    assert(mail.collect(rejected).state == Completion::Stale);
    t = admit(mail, Op::Import, bytes);
    assert(t.epoch > rejected.epoch && !mail.service(engine, rejected));
    assert(mail.cancel(t));
    assert(mail.collect(t).state == Completion::Cancelled);
    const auto cancelled = t;
    t = admit(mail, Op::Import, bytes);
    assert(t.epoch > cancelled.epoch && !mail.service(engine, cancelled));
    assert(mail.service(engine, t));
    assert(mail.collect(t).result == Result::Ok);
    assert(complete(mail, engine, Op::Export, out) == Result::Ok && out == bytes);

    // An ambiguous false after synchronous owner acceptance cannot return
    // the buffer as QueueFull. The completion must still be collected.
    auto unusual = mail.submit(Op::Export, out, [&](Mail::Ticket queued) noexcept {
        assert(mail.service(engine, queued));
        return false;
    });
    assert(unusual.state == Admission::Accepted);
    receipt = mail.collect(unusual.ticket);
    assert(receipt.state == Completion::Completed && receipt.result == Result::Ok);
    assert(out == bytes);
}

void engineGuardsAndSaveIsolation() {
    seed::Terminal engine(rate), baseline(rate), wrongRate(48000);
    Mail mail;
    auto wav = syntheticTake();
    Mail::Buffer out{};
    out.fill(0x33);
    seed::Session before;
    seed::Hotkeys keys;
    before.packKeys(keys);
    assert(before.save(engine));
    assert(complete(mail, wrongRate, Op::Import, wav) == Result::WrongRate);
    assert(complete(mail, wrongRate, Op::Export, out) == Result::WrongRate);
    assert(std::all_of(out.begin(), out.end(), [](uint8_t b){return b == 0x33;}));
    assert(complete(mail, engine, Op::Import, wav) == Result::Ok);
    seed::Session after;
    after.packKeys(keys);
    assert(after.save(engine) && before.size == after.size && !std::memcmp(before.bytes, after.bytes, before.size));
    auto invalid = wav;
    invalid[0] ^= 1;
    assert(complete(mail, engine, Op::Import, invalid) == Result::Invalid);
    assert(complete(mail, engine, Op::Export, out) == Result::Ok && out == wav);

    assert(engine.submit("kick1 808 house1") == seed::Reply::Started);
    assert(baseline.submit("kick1 808 house1") == seed::Reply::Started);
    out.fill(0x44);
    assert(complete(mail, engine, Op::Import, invalid) == Result::Busy);
    assert(complete(mail, engine, Op::Export, out) == Result::Busy);
    assert(std::all_of(out.begin(), out.end(), [](uint8_t b){return b == 0x44;}));
    for (unsigned i = 0; i < 4096; ++i) assert(engine.sample() == baseline.sample());
    assert(engine.submit("pause") == seed::Reply::Paused);
    assert(complete(mail, engine, Op::Import, wav) == Result::Busy);
    assert(complete(mail, engine, Op::Export, out) == Result::Busy);
    assert(engine.submit("play") == seed::Reply::Resumed);
    assert(engine.submit("sample capture") == seed::Reply::Updated);
    for (unsigned i = 0; i < 100; ++i) engine.sample();
    assert(engine.submit("stop") == seed::Reply::Stopped);
    assert(complete(mail, engine, Op::Import, wav) == Result::Busy);
    assert(complete(mail, engine, Op::Export, out) == Result::Incomplete);
    assert(engine.submit("sample builtin") == seed::Reply::Updated);
    assert(complete(mail, engine, Op::Import, wav) == Result::Ok);
    assert(complete(mail, engine, Op::Export, out) == Result::Ok && out == wav);
}

// Real concurrent host producer/owner with a bounded, nonblocking SPSC queue.
// The queue carries only a ticket (or transport command), never PCM.
enum class EventKind { Take, Play, Stop, Quit };
struct Event { EventKind kind; Mail::Ticket ticket{}; };
class Queue {
    std::array<Event, 4> events{};
    std::atomic<unsigned> read{0}, write{0};
public:
    bool push(Event event) noexcept {
        const auto w = write.load(std::memory_order_relaxed);
        if (w - read.load(std::memory_order_acquire) == events.size()) return false;
        events[w % events.size()] = event;
        write.store(w + 1, std::memory_order_release);
        return true;
    }
    bool pop(Event& event) noexcept {
        const auto r = read.load(std::memory_order_relaxed);
        if (r == write.load(std::memory_order_acquire)) return false;
        event = events[r % events.size()];
        read.store(r + 1, std::memory_order_release);
        return true;
    }
};

template<class Action>
void until(Action&& action) {
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (!action()) {
        assert(Clock::now() < deadline);
        std::this_thread::yield();
    }
}

void threadedOwner() {
    Mail mail;
    Queue queue;
    unsigned handled = 0, ignored = 0;
    uint64_t totalNs = 0, worstNs = 0;
    std::thread audio([&] {
        seed::Terminal engine(rate);
        assert(engine.submit("kick1 808 house1") == seed::Reply::Started);
        assert(engine.submit("stop") == seed::Reply::Stopped);
        Event event{};
        for (;;) {
            if (!queue.pop(event)) {
                std::this_thread::yield();
                continue;
            }
            if (event.kind == EventKind::Quit) return;
            if (event.kind == EventKind::Play) assert(engine.submit("play") == seed::Reply::Resumed);
            if (event.kind == EventKind::Stop) assert(engine.submit("stop") == seed::Reply::Stopped);
            if (event.kind == EventKind::Take) {
                const auto start = Clock::now();
                if (mail.service(engine, event.ticket)) {
                    ++handled;
                    const auto ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
                    totalNs += ns;
                    worstNs = std::max(worstNs, ns);
                } else ++ignored; // stale/cancelled event
            }
            // Transfer is before the render block just as in the native FIFO.
            for (unsigned i = 0; i < 256; ++i) engine.sample();
        }
    });
    auto send = [&](Event event) { until([&]{ return queue.push(event); }); };
    auto run = [&](Op op, Mail::Buffer& bytes, bool tryCancel) {
        Mail::Offer offer{Admission::Busy};
        until([&] {
            offer = mail.submit(op, bytes, [&](Mail::Ticket ticket) noexcept {
                return queue.push({EventKind::Take, ticket});
            });
            assert(offer.state != Admission::EpochExhausted && offer.state != Admission::Busy);
            return offer.state == Admission::Accepted;
        });
        const bool cancelled = tryCancel && mail.cancel(offer.ticket);
        Mail::Receipt received{Completion::Pending};
        until([&]{
            received = mail.collect(offer.ticket);
            return received.state != Completion::Pending;
        });
        assert(received.state == (cancelled ? Completion::Cancelled : Completion::Completed));
        return received;
    };
    auto expected = syntheticTake();
    auto result = run(Op::Import, expected, false);
    assert(result.result == Result::Ok);
    Mail::Buffer out{};
    send({EventKind::Play});
    assert(run(Op::Export, out, false).result == Result::Busy);
    send({EventKind::Stop});
    assert(run(Op::Export, out, false).result == Result::Ok && out == expected);

    // Race cancellation with the audio task, immediately recycle a cancelled
    // buffer, and verify a completed export observes only the latest import.
    unsigned cancelled = 0;
    for (unsigned i = 0; i < 1000; ++i) {
        auto candidate = expected;
        candidate[44 + 2 * (i % seed::Sampler::size)] ^= uint8_t(1 + i);
        const auto restored = run(Op::Import, candidate, i % 2 == 0);
        if (restored.state == Completion::Completed) {
            assert(restored.result == Result::Ok);
            expected = candidate;
        } else ++cancelled;
        candidate.fill(0xff); // after acknowledgment, the UI owns it again
        out.fill(0xa5);
        const auto saved = run(Op::Export, out, i % 3 == 0);
        if (saved.state == Completion::Completed) {
            assert(saved.result == Result::Ok && out == expected);
        } else {
            ++cancelled;
            assert(std::all_of(out.begin(), out.end(), [](uint8_t b){return b == 0xa5;}));
        }
    }
    send({EventKind::Quit});
    audio.join();
    assert(handled + ignored == 2003 && ignored == cancelled);
    std::printf("Take mailbox: %u owner services, %u discarded stale events, %u UI cancellations; "
                "%zu-byte mailbox, %zu-byte caller buffer, mean %.2f us, max %.2f us (host only).\n",
                handled, ignored, cancelled, sizeof(Mail), sizeof(Mail::Buffer),
                double(totalNs) / handled / 1000, double(worstNs) / 1000);
}
} // namespace

int main() {
    admissionAndCancellation();
    engineGuardsAndSaveIsolation();
    threadedOwner();
}
