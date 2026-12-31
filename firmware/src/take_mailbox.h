#pragma once

// Native UI/audio owner handoff. A mailbox never owns or allocates the WAV;
// the UI lends exactly one externally owned buffer until it collects a
// completion. Queue only the ticket on the same FIFO as transport commands.
#ifndef __wasm__
#include "terminal.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace seed {

class TakeMailbox {
public:
    using Buffer = std::array<uint8_t, Sampler::wavSize>;
    enum class Operation { Import, Export };
    struct Ticket {
        uint32_t epoch = 0;
    };
    enum class Admission { Accepted, Busy, QueueFull, EpochExhausted };
    struct Offer {
        Admission state;
        Ticket ticket{};
    };
    enum class Completion { Pending, Completed, Cancelled, Stale };
    struct Receipt {
        Completion state;
        // The owner result is meaningful only when state == Completed.
        Terminal::TakeResult result = Terminal::TakeResult::Invalid;
    };

    TakeMailbox() = default;
    TakeMailbox(const TakeMailbox&) = delete;
    TakeMailbox& operator=(const TakeMailbox&) = delete;

    // UI task only. The UI must not read, write, recycle or destroy buffer
    // until collect returns Completed or Cancelled. Queue callback must not
    // block or throw; false means the queue rejected the ticket. No polling
    // or allocation occurs here or in the owner service.
    template<typename Enqueue>
    Offer submit(Operation operation, Buffer& buffer, Enqueue&& enqueue) noexcept {
        if (state_.load(std::memory_order_acquire) != idle) return {Admission::Busy};
        // Never recycle an epoch during this mailbox's lifetime. A stale
        // queue event must not claim a newer request even after cancellation.
        if (nextEpoch_ == maxEpoch) return {Admission::EpochExhausted};
        const Ticket ticket{++nextEpoch_};
        operation_ = operation;
        buffer_ = &buffer;
        state_.store(pack(ticket, queued), std::memory_order_release);
        if (enqueue(ticket)) return {Admission::Accepted, ticket};
        if (cancel(ticket)) {
            collect(ticket); // no owner ever claimed the buffer
            return {Admission::QueueFull};
        }
        // Be conservative if an adapter reports failure after the owner
        // already accepted the ticket: ownership still requires collection.
        return {Admission::Accepted, ticket};
    }

    // Audio owner task only, between blocks, at the ticket's FIFO position.
    // Never call from the per-sample renderer, ISR or storage task. A stale,
    // cancelled or duplicate packet cannot claim or touch a new buffer.
    bool service(Terminal& engine, Ticket ticket) noexcept {
        if (!valid(ticket)) return false;
        uint32_t expected = pack(ticket, queued);
        if (!state_.compare_exchange_strong(expected, pack(ticket, owned),
                                             std::memory_order_acq_rel, std::memory_order_acquire)) return false;
        result_ = operation_ == Operation::Import
            ? engine.importTake(buffer_->data(), buffer_->size())
            : engine.exportTake(buffer_->data(), buffer_->size());
        state_.store(pack(ticket, done), std::memory_order_release);
        return true;
    }

    // UI task only. Cancel is allowed only before the owner claims the
    // request. A failed cancel never releases the buffer; collect it later.
    bool cancel(Ticket ticket) noexcept {
        if (!valid(ticket)) return false;
        uint32_t expected = pack(ticket, queued);
        return state_.compare_exchange_strong(expected, pack(ticket, cancelled),
                                               std::memory_order_acq_rel, std::memory_order_acquire);
    }

    // UI task only, nonblocking. The acknowledgment transfers ownership back
    // exactly once. Pending/stale tickets never release a caller's buffer.
    Receipt collect(Ticket ticket) noexcept {
        if (!valid(ticket)) return {Completion::Stale};
        const auto state = state_.load(std::memory_order_acquire);
        if (state == idle || (state >> phaseBits) != ticket.epoch) return {Completion::Stale};
        const auto phase = state & phaseMask;
        if (phase != done && phase != cancelled) return {Completion::Pending};
        Receipt receipt{phase == done ? Completion::Completed : Completion::Cancelled};
        if (phase == done) receipt.result = result_;
        buffer_ = nullptr;
        state_.store(idle, std::memory_order_release);
        return receipt;
    }

private:
    enum : uint32_t { phaseBits = 3, phaseMask = 7, maxEpoch = UINT32_MAX >> phaseBits,
                      idle = 0, queued = 1, owned = 2, done = 3, cancelled = 4 };
    static_assert(std::atomic<uint32_t>::is_always_lock_free,
                  "Take owner handoff requires lock-free 32-bit atomics");
    static constexpr bool valid(Ticket ticket) { return ticket.epoch != 0 && ticket.epoch <= maxEpoch; }
    static constexpr uint32_t pack(Ticket ticket, uint32_t phase) { return (ticket.epoch << phaseBits) | phase; }

    std::atomic<uint32_t> state_{idle};
    uint32_t nextEpoch_ = 0; // UI only
    Buffer* buffer_ = nullptr;
    Operation operation_ = Operation::Import;
    Terminal::TakeResult result_ = Terminal::TakeResult::Invalid;
};

static_assert(sizeof(TakeMailbox::Buffer) == Sampler::wavSize);
static_assert(sizeof(TakeMailbox) <= 64, "Mailbox must not contain PCM storage");

} // namespace seed
#endif
