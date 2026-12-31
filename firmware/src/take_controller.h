#pragma once

#ifndef __wasm__
#include "take_mailbox.h"

namespace seed {

// UI-owned backend bound to the selected source/destination. It must never
// retain the caller buffer, throw, access the audio engine or enter the owner task.
// A retryable write failure guarantees no final file was published and no
// recovery transaction remains; Pending/PublishedPending instead need review.
class TakeStorage {
public:
    enum class Result { NotAttempted, Ok, Missing, Invalid, Conflict, Unavailable,
                        IoError, Pending, PublishedPending };
    virtual ~TakeStorage() = default;
    virtual Result read(TakeMailbox::Buffer& bytes) = 0;
    virtual Result write(const TakeMailbox::Buffer& bytes) = 0;
};

class TakeController {
public:
    using Mail = TakeMailbox;
    using Operation = Mail::Operation;
    using Buffer = Mail::Buffer;
    using Ticket = Mail::Ticket;
    using StorageResult = TakeStorage::Result;
    enum class Phase { Idle, Prepared, WaitingOwner, ReadyToSave, Finished };
    enum class Outcome { None, Success, Cancelled, OwnerFailed, StorageFailed,
                         EpochExhausted, ProtocolFault };
    enum class Dispatch { Queued, Retry, NotPrepared, Exhausted };
    enum class Cancellation { NotActive, Cancelled, AwaitOwner, TooLate };

    struct Status {
        Phase phase = Phase::Idle;
        Outcome outcome = Outcome::None;
        StorageResult storage = StorageResult::NotAttempted;
        Terminal::TakeResult owner = Terminal::TakeResult::Invalid;
        bool ownerReceived = false;
        bool cancelTooLate = false;
    };

    // UI owns the externally allocated WAV and bound backend; both, along
    // with this controller, must outlive all outstanding owner FIFO events.
    // Only the audio owner calls service(); all other methods are UI-only.
    TakeController(Buffer& buffer, TakeStorage& storage) : buffer_(buffer), storage_(storage) {}
    TakeController(const TakeController&) = delete;
    TakeController& operator=(const TakeController&) = delete;

    const Status& status() const noexcept { return status_; }

    // Import reads on the UI before lending the buffer. A failed/partial read
    // never queues an owner command. Export does no storage work here.
    bool begin(Operation operation) {
        if (status_.phase != Phase::Idle) return false;
        operation_ = operation;
        status_ = {};
        cancelRequested_ = false;
        cancellation_ = Cancellation::NotActive;
        if (operation == Operation::Import) {
            status_.storage = storage_.read(buffer_);
            if (status_.storage != StorageResult::Ok) {
                finish(Outcome::StorageFailed);
                return true;
            }
        }
        status_.phase = Phase::Prepared;
        return true;
    }

    // Queue only the ticket, on the same FIFO as transport commands. Full
    // queue admission keeps the same prepared bytes for an explicit retry.
    template<typename Enqueue>
    Dispatch dispatch(Enqueue&& enqueue) noexcept {
        if (status_.phase != Phase::Prepared) return Dispatch::NotPrepared;
        const auto offer = mailbox_.submit(operation_, buffer_, static_cast<Enqueue&&>(enqueue));
        if (offer.state == Mail::Admission::QueueFull || offer.state == Mail::Admission::Busy)
            return Dispatch::Retry;
        if (offer.state == Mail::Admission::EpochExhausted) {
            finish(Outcome::EpochExhausted);
            return Dispatch::Exhausted;
        }
        ticket_ = offer.ticket;
        status_.phase = Phase::WaitingOwner;
        return Dispatch::Queued;
    }

    // Audio owner only at its FIFO position, between blocks. No storage or
    // controller UI state is touched here, even for a stale/cancelled event.
    bool service(Terminal& engine, Ticket ticket) noexcept {
        return mailbox_.service(engine, ticket);
    }

    // UI poll is nonblocking and never performs I/O. A completed export
    // becomes ReadyToSave; publication is a separate, explicit UI step.
    void poll() noexcept {
        if (status_.phase != Phase::WaitingOwner) return;
        const auto receipt = mailbox_.collect(ticket_);
        if (receipt.state == Mail::Completion::Pending) return;
        if (receipt.state == Mail::Completion::Stale) {
            // Impossible under exclusive controller ownership. Fail closed:
            // do not release, reuse or publish the potentially lent buffer.
            status_.outcome = Outcome::ProtocolFault;
            return;
        }
        if (receipt.state == Mail::Completion::Cancelled) {
            finish(Outcome::Cancelled);
            return;
        }
        status_.ownerReceived = true;
        status_.owner = receipt.result;
        if (cancelRequested_ && operation_ == Operation::Export) {
            finish(Outcome::Cancelled); // snapshot not published
        } else if (receipt.result != Terminal::TakeResult::Ok) {
            finish(Outcome::OwnerFailed);
        } else if (operation_ == Operation::Import) {
            finish(Outcome::Success); // late cancellation cannot undo import
        } else {
            status_.phase = Phase::ReadyToSave;
            status_.outcome = Outcome::None;
        }
    }

    // Early cancellation keeps the operation uncommitted. A late export
    // cancellation discards the snapshot after acknowledgment (no write).
    // A late import cannot undo an owner change; report its real result.
    Cancellation cancel() noexcept {
        if (status_.phase == Phase::Prepared || status_.phase == Phase::ReadyToSave) {
            finish(Outcome::Cancelled);
            return Cancellation::Cancelled;
        }
        if (status_.phase != Phase::WaitingOwner) return Cancellation::NotActive;
        if (cancelRequested_) return cancellation_;
        cancelRequested_ = true;
        if (mailbox_.cancel(ticket_) || operation_ == Operation::Export) {
            cancellation_ = Cancellation::AwaitOwner;
        } else {
            status_.cancelTooLate = true;
            cancellation_ = Cancellation::TooLate;
        }
        return cancellation_;
    }

    // UI only, after acknowledgment. A retryable no-publication failure keeps
    // these exact bytes ready for explicit retry/cancel, without re-export.
    // Conflict or any pending recovery is terminal: do not blindly write again.
    bool commitExport() {
        if (status_.phase != Phase::ReadyToSave) return false;
        status_.storage = storage_.write(buffer_);
        if (status_.storage == StorageResult::Ok) finish(Outcome::Success);
        else if (status_.storage == StorageResult::Unavailable || status_.storage == StorageResult::IoError)
            status_.outcome = Outcome::StorageFailed;
        else finish(Outcome::StorageFailed);
        return true;
    }

    // A completed/cancelled result must be observed and reset by the UI before
    // another operation can borrow this buffer. Never reset an in-flight or
    // retryable snapshot; cancel first where allowed.
    bool reset() noexcept {
        if (status_.phase != Phase::Finished) return false;
        status_ = {};
        ticket_ = {};
        return true;
    }

private:
    void finish(Outcome outcome) noexcept {
        status_.phase = Phase::Finished;
        status_.outcome = outcome;
    }

    Mail mailbox_{};
    Buffer& buffer_;
    TakeStorage& storage_;
    Status status_{};
    Ticket ticket_{};
    Operation operation_ = Operation::Import;
    Cancellation cancellation_ = Cancellation::NotActive;
    bool cancelRequested_ = false;
};

static_assert(sizeof(TakeController) <= 128, "Controller must not own PCM storage");

} // namespace seed
#endif
