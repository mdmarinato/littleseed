#pragma once
#include "../firmware/src/take_controller.h"
#include "take-store.h"
#include <cerrno>
#include <cstdio>

namespace take_transfer {

// Real host backend. The canonical WAV source is read-only; output uses the
// existing no-replace transaction. This backend is not an SD/FAT implementation.
class FileStorage final : public seed::TakeStorage {
public:
    explicit FileStorage(const char* path) : path_(path) {}

    Result read(seed::TakeMailbox::Buffer& bytes) override {
        auto* file = std::fopen(path_, "rb");
        if (!file) return errno == ENOENT ? Result::Missing : Result::Unavailable;
        const auto length = std::fread(bytes.data(), 1, bytes.size(), file);
        const bool exact = length == bytes.size() && std::fgetc(file) == EOF;
        const bool readOk = !std::ferror(file);
        const bool closed = std::fclose(file) == 0;
        if (!readOk || !closed) return Result::IoError;
        return exact && take_store::canonical(bytes) ? Result::Ok : Result::Invalid;
    }

    Result write(const seed::TakeMailbox::Buffer& bytes) override {
        lastSave_ = take_store::save(path_, bytes);
        using Stored = take_store::Result;
        switch (lastSave_) {
            case Stored::Saved:
            case Stored::Recovered: return Result::Ok;
            case Stored::Conflict: return Result::Conflict;
            case Stored::Pending: return Result::Pending;
            case Stored::Invalid: return Result::Invalid;
            case Stored::PublishedPending: return Result::PublishedPending;
            default: return Result::IoError;
        }
    }

    take_store::Result lastSave() const { return lastSave_; }

private:
    const char* path_;
    take_store::Result lastSave_ = take_store::Result::IoError;
};

// Single-thread CLI drives the same FIFO ticket and owner acknowledgment
// synchronously. The physical UI would return to its event loop instead.
inline bool execute(seed::Terminal& engine, seed::TakeController& controller,
                    seed::TakeController::Operation operation) {
    using Controller = seed::TakeController;
    Controller::Ticket queued;
    if (!controller.begin(operation) ||
        controller.dispatch([&](Controller::Ticket ticket) noexcept {
            queued = ticket;
            return true;
        }) != Controller::Dispatch::Queued) return false;
    if (!controller.service(engine, queued)) {
        controller.cancel();
        controller.poll();
        return false;
    }
    controller.poll();
    const auto& status = controller.status();
    return operation == Controller::Operation::Import
        ? status.phase == Controller::Phase::Finished && status.outcome == Controller::Outcome::Success
        : status.phase == Controller::Phase::ReadyToSave;
}
} // namespace take_transfer
