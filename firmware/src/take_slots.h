#pragma once

#ifndef __wasm__
#include "take_controller.h"
#include <cstring>

namespace seed {

// Prepared native UI command grammar. Do not route these commands on the
// physical device until a qualified slot backend and FIFO adapter exist.
struct TakeSlotCommand {
    enum class Kind { Pass, Invalid, Save, Load, Status, Retry, Cancel };
    Kind kind = Kind::Pass;
    unsigned slot = 0;

    static constexpr unsigned count = 4;
    static const char* filename(unsigned slot) {
        static constexpr const char* names[] = {"take1.wav", "take2.wav", "take3.wav", "take4.wav"};
        return slot >= 1 && slot <= count ? names[slot - 1] : nullptr;
    }

    static TakeSlotCommand parse(const char* text) {
        if (!text) return {};
        unsigned length = 0;
        while (length < lineCapacity && text[length]) ++length;
        if (length == lineCapacity) return {Kind::Invalid};
        const char* end = text + length;
        auto blank = [](char c) { return c == ' ' || c == '\t'; };
        auto next = [&] {
            while (text < end && blank(*text)) ++text;
            const char* begin = text;
            while (text < end && !blank(*text)) ++text;
            return Token{begin, unsigned(text - begin)};
        };
        if (!next().is("sample")) return {};
        const auto verb = next();
        const auto kind = verb.is("save") ? Kind::Save : verb.is("load") ? Kind::Load :
                          verb.is("status") ? Kind::Status : verb.is("retry") ? Kind::Retry :
                          verb.is("cancel") ? Kind::Cancel : Kind::Pass;
        if (kind == Kind::Pass) return {}; // capture/builtin/other existing console commands
        const auto arg = next();
        if (kind == Kind::Save || kind == Kind::Load) {
            if (arg.size != 1 || arg.text[0] < '1' || arg.text[0] > '4' || next().size)
                return {Kind::Invalid};
            return {kind, unsigned(arg.text[0] - '0')};
        }
        return arg.size ? TakeSlotCommand{Kind::Invalid} : TakeSlotCommand{kind};
    }
private:
    struct Token {
        const char* text;
        unsigned size;
        bool is(const char* word) const { return std::strlen(word) == size && !std::memcmp(text, word, size); }
    };
};

// Backend sees only a validated numeric slot, never user-supplied paths.
// Same lifetime/thread/failure contract as TakeStorage.
class TakeSlotBank {
public:
    virtual ~TakeSlotBank() = default;
    virtual TakeStorage::Result read(unsigned slot, TakeMailbox::Buffer& bytes) = 0;
    virtual TakeStorage::Result write(unsigned slot, const TakeMailbox::Buffer& bytes) = 0;
};

class TakeSlots {
public:
    using Buffer = TakeController::Buffer;
    using Ticket = TakeController::Ticket;
    enum class Code {
        Pass, Usage, Idle, Busy, Queued, QueueFull, Waiting, Nothing,
        CancelPending, CancelTooLate, Cancelled, Saved, Loaded, LoadedAfterCancel,
        StopFirst, Incomplete, WrongRate, InvalidTake, Missing, StorageUnavailable,
        StorageFailure, Conflict, RecoveryPending, PublishedPending, RetryStorage,
        EpochExhausted, Fault
    };
    struct Reply {
        Code code = Code::Idle;
        unsigned slot = 0;
        bool handled() const { return code != Code::Pass; }
    };

    TakeSlots(Buffer& bytes, TakeSlotBank& bank) : bound_(bank), controller_(bytes, bound_) {}
    TakeSlots(const TakeSlots&) = delete;
    TakeSlots& operator=(const TakeSlots&) = delete;

    // UI command routing. The enqueue adapter appends only a ticket to the
    // same FIFO as normal transport commands; no owner/storage polling here.
    template<typename Enqueue>
    Reply submit(const char* line, Enqueue&& enqueue) {
        using K = TakeSlotCommand::Kind;
        const auto request = TakeSlotCommand::parse(line);
        switch (request.kind) {
            case K::Pass: return {Code::Pass};
            case K::Invalid: return {Code::Usage};
            case K::Status: return current();
            case K::Retry: {
                const auto& s = controller_.status();
                if (s.phase == Phase::Prepared) return dispatch(static_cast<Enqueue&&>(enqueue));
                if (s.phase == Phase::ReadyToSave && s.outcome == Outcome::StorageFailed) {
                    controller_.commitExport();
                    return current();
                }
                return {Code::Nothing, slot_};
            }
            case K::Cancel: {
                using X = TakeController::Cancellation;
                switch (controller_.cancel()) {
                    case X::Cancelled: return current();
                    case X::AwaitOwner: return {Code::CancelPending, slot_};
                    case X::TooLate: return {Code::CancelTooLate, slot_};
                    default: return {Code::Nothing, slot_};
                }
            }
            case K::Save:
            case K::Load: break;
        }
        const auto phase = controller_.status().phase;
        if (phase != Phase::Idle && phase != Phase::Finished) return {Code::Busy, slot_};
        if (phase == Phase::Finished && !controller_.reset()) return {Code::Fault, slot_};
        slot_ = request.slot;
        bound_.slot = slot_;
        operation_ = request.kind == K::Save ? Operation::Export : Operation::Import;
        if (!controller_.begin(operation_)) return {Code::Fault, slot_};
        if (controller_.status().phase == Phase::Prepared) return dispatch(static_cast<Enqueue&&>(enqueue));
        return current(); // read failed before any owner ticket
    }

    // Audio owner only, between blocks, when the FIFO event is reached.
    bool service(Terminal& engine, Ticket ticket) noexcept {
        return controller_.service(engine, ticket);
    }

    // UI loop only. An explicit save command authorizes one initial commit
    // after acknowledgment. No implicit retry for failed/pending storage.
    Reply poll() {
        controller_.poll();
        const auto& s = controller_.status();
        if (s.phase == Phase::ReadyToSave && s.outcome == Outcome::None)
            controller_.commitExport();
        return current();
    }

    bool active() const noexcept {
        const auto phase = controller_.status().phase;
        return phase != Phase::Idle && phase != Phase::Finished;
    }
    const TakeController::Status& status() const noexcept { return controller_.status(); }

    Reply current() const noexcept {
        const auto& s = controller_.status();
        if (s.outcome == Outcome::ProtocolFault) return {Code::Fault, slot_};
        switch (s.phase) {
            case Phase::Idle: return {Code::Idle};
            case Phase::Prepared: return {Code::QueueFull, slot_};
            case Phase::WaitingOwner: return {Code::Waiting, slot_};
            case Phase::ReadyToSave: return {Code::RetryStorage, slot_};
            case Phase::Finished: break;
        }
        switch (s.outcome) {
            case Outcome::Success:
                return {operation_ == Operation::Export ? Code::Saved :
                        s.cancelTooLate ? Code::LoadedAfterCancel : Code::Loaded, slot_};
            case Outcome::Cancelled: return {Code::Cancelled, slot_};
            case Outcome::EpochExhausted: return {Code::EpochExhausted, slot_};
            case Outcome::OwnerFailed:
                switch (s.owner) {
                    case Terminal::TakeResult::Busy: return {Code::StopFirst, slot_};
                    case Terminal::TakeResult::Incomplete: return {Code::Incomplete, slot_};
                    case Terminal::TakeResult::WrongRate: return {Code::WrongRate, slot_};
                    case Terminal::TakeResult::Invalid: return {Code::InvalidTake, slot_};
                    default: return {Code::Fault, slot_};
                }
            case Outcome::StorageFailed:
                switch (s.storage) {
                    case TakeStorage::Result::Missing: return {Code::Missing, slot_};
                    case TakeStorage::Result::Invalid: return {Code::InvalidTake, slot_};
                    case TakeStorage::Result::Conflict: return {Code::Conflict, slot_};
                    case TakeStorage::Result::Unavailable: return {Code::StorageUnavailable, slot_};
                    case TakeStorage::Result::IoError: return {Code::StorageFailure, slot_};
                    case TakeStorage::Result::Pending: return {Code::RecoveryPending, slot_};
                    case TakeStorage::Result::PublishedPending: return {Code::PublishedPending, slot_};
                    default: return {Code::Fault, slot_};
                }
            default: return {Code::Fault, slot_};
        }
    }

    // Stable feedback tokens for host harnesses and a compact display string
    // for the future Cardputer UI. No dynamic strings or paths.
    static const char* token(Code code) {
        switch (code) {
            case Code::Pass: return "pass";
            case Code::Usage: return "usage";
            case Code::Idle: return "idle";
            case Code::Busy: return "busy";
            case Code::Queued: return "queued";
            case Code::QueueFull: return "queue-full";
            case Code::Waiting: return "waiting";
            case Code::Nothing: return "nothing";
            case Code::CancelPending: return "cancel-pending";
            case Code::CancelTooLate: return "cancel-too-late";
            case Code::Cancelled: return "cancelled";
            case Code::Saved: return "saved";
            case Code::Loaded: return "loaded";
            case Code::LoadedAfterCancel: return "loaded-after-cancel";
            case Code::StopFirst: return "stop-first";
            case Code::Incomplete: return "incomplete";
            case Code::WrongRate: return "wrong-rate";
            case Code::InvalidTake: return "invalid-take";
            case Code::Missing: return "missing";
            case Code::StorageUnavailable: return "storage-unavailable";
            case Code::StorageFailure: return "storage-failure";
            case Code::Conflict: return "conflict";
            case Code::RecoveryPending: return "recovery-pending";
            case Code::PublishedPending: return "published-pending";
            case Code::RetryStorage: return "retry-storage";
            case Code::EpochExhausted: return "epoch-exhausted";
            default: return "fault";
        }
    }

    static const char* message(Code code) {
        switch (code) {
            case Code::Usage: return "Use sample save/load 1-4";
            case Code::Idle: return "No take operation";
            case Code::Busy: return "Take busy";
            case Code::Queued: return "Take queued";
            case Code::QueueFull: return "Queue full. Use sample retry";
            case Code::Waiting: return "Waiting for audio";
            case Code::Nothing: return "No take action pending";
            case Code::CancelPending: return "Cancel waiting for audio";
            case Code::CancelTooLate: return "Too late. Waiting for result";
            case Code::Cancelled: return "Take cancelled";
            case Code::Saved: return "Take saved";
            case Code::Loaded: return "Take loaded. Type play";
            case Code::LoadedAfterCancel: return "Take loaded before cancel";
            case Code::StopFirst: return "Stop or finish capture first";
            case Code::Incomplete: return "No completed take";
            case Code::WrongRate: return "Wrong take sample rate";
            case Code::InvalidTake: return "Invalid take";
            case Code::Missing: return "Take slot empty";
            case Code::StorageUnavailable: return "Take storage unavailable";
            case Code::StorageFailure: return "Take storage failed";
            case Code::Conflict: return "Slot exists. Not replaced";
            case Code::RecoveryPending: return "Take recovery pending";
            case Code::PublishedPending: return "Saved. Cleanup pending";
            case Code::RetryStorage: return "Storage failed. Use sample retry";
            case Code::EpochExhausted: return "Take tickets exhausted";
            case Code::Pass: return "";
            default: return "Take transfer fault";
        }
    }

private:
    using Phase = TakeController::Phase;
    using Outcome = TakeController::Outcome;
    using Operation = TakeController::Operation;
    class Bound final : public TakeStorage {
    public:
        explicit Bound(TakeSlotBank& bank) : bank_(bank) {}
        unsigned slot = 0;
        Result read(Buffer& bytes) override {
            return TakeSlotCommand::filename(slot) ? bank_.read(slot, bytes) : Result::Invalid;
        }
        Result write(const Buffer& bytes) override {
            return TakeSlotCommand::filename(slot) ? bank_.write(slot, bytes) : Result::Invalid;
        }
    private:
        TakeSlotBank& bank_;
    };

    template<typename Enqueue>
    Reply dispatch(Enqueue&& enqueue) {
        switch (controller_.dispatch(static_cast<Enqueue&&>(enqueue))) {
            case TakeController::Dispatch::Queued: return {Code::Queued, slot_};
            case TakeController::Dispatch::Retry: return {Code::QueueFull, slot_};
            case TakeController::Dispatch::Exhausted: return {Code::EpochExhausted, slot_};
            default: return {Code::Fault, slot_};
        }
    }

    Bound bound_;
    TakeController controller_;
    unsigned slot_ = 0;
    Operation operation_ = Operation::Import;
};

static_assert(sizeof(TakeSlots) <= 192, "Take slot router must not own PCM storage");

} // namespace seed
#endif
