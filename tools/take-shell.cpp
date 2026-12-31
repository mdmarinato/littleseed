#include "../firmware/src/take_slots.h"
#include "../firmware/src/library.h"
#include "take-transfer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <utility>

namespace {
using Slots = seed::TakeSlots;
using Code = Slots::Code;
namespace fs = std::filesystem;

class FileBank final : public seed::TakeSlotBank {
public:
    explicit FileBank(fs::path root) : root_(std::move(root)) {}
    seed::TakeStorage::Result read(unsigned slot, Slots::Buffer& bytes) override {
        using R = seed::TakeStorage::Result;
        const auto* name = seed::TakeSlotCommand::filename(slot);
        if (!name) return R::Invalid;
        if (!take_store::directory(root_)) return R::Unavailable;
        const auto path = root_ / name;
        if (take_store::pathAbsent(path)) return R::Missing;
        if (!take_store::regular(path)) return R::Invalid; // never follow a slot symlink
        const auto filename = path.string();
        take_transfer::FileStorage store(filename.c_str());
        return store.read(bytes);
    }
    seed::TakeStorage::Result write(unsigned slot, const Slots::Buffer& bytes) override {
        using R = seed::TakeStorage::Result;
        const auto* name = seed::TakeSlotCommand::filename(slot);
        if (!name) return R::Invalid;
        if (!take_store::directory(root_)) return R::Unavailable;
        const auto filename = (root_ / name).string();
        take_transfer::FileStorage store(filename.c_str());
        return store.write(bytes);
    }
private:
    fs::path root_;
};

// Deterministic, fixed-depth host rehearsal FIFO. Host commands tick/drain
// explicitly schedule owner events; the same FIFO holds console transport
// commands and take tickets. UI polling always happens after owner service.
struct Event {
    Slots::Ticket ticket{};
    char line[seed::lineCapacity]{};
};

class Harness {
public:
    explicit Harness(const fs::path& root) : bank_(root), bytes_(std::make_unique<Slots::Buffer>()), slots_(*bytes_, bank_) {}

    void submit(const char* line) {
        if (!std::strcmp(line, "tick")) { tick(); return; }
        if (!std::strcmp(line, "drain")) { while (count_) tick(); return; }
        if (!std::strcmp(line, "poll")) { poll(true); return; }
        if (!std::strncmp(line, "render ", 7)) { render(line + 7); return; }
        const auto reply = slots_.submit(line, [&](Slots::Ticket ticket) noexcept {
            Event event{};
            event.ticket = ticket;
            return push(event);
        });
        if (reply.handled()) {
            print(reply);
            if (reply.code == Code::Usage) inputError_ = true;
            return;
        }
        if (std::strlen(line) >= seed::lineCapacity) {
            std::puts("console: line-too-long");
            inputError_ = true;
            return;
        }
        Event event{};
        std::strcpy(event.line, line);
        if (!push(event)) {
            std::puts("console: queue-full");
            inputError_ = true;
        } else std::puts("console: queued");
    }

    int finish() {
        if (count_ || slots_.active()) {
            std::fputs("Pending FIFO or take operation; no implicit drain or save.\n", stderr);
            return 1;
        }
        const auto& status = slots_.status();
        return inputError_ || (status.phase == seed::TakeController::Phase::Finished &&
                status.outcome != seed::TakeController::Outcome::Success &&
                status.outcome != seed::TakeController::Outcome::Cancelled) ? 1 : 0;
    }

private:
    bool push(const Event& event) noexcept {
        if (count_ == fifo_.size()) return false;
        fifo_[(head_ + count_) % fifo_.size()] = event;
        ++count_;
        return true;
    }
    void print(Slots::Reply reply) {
        std::printf("take[%u]: %s | %s\n", reply.slot, Slots::token(reply.code), Slots::message(reply.code));
        last_ = reply;
    }
    void poll(bool force = false) {
        const auto reply = slots_.poll();
        if (force || reply.code != last_.code || reply.slot != last_.slot) print(reply);
    }
    void tick() {
        if (count_) {
            const Event event = fifo_[head_];
            head_ = (head_ + 1) % fifo_.size();
            --count_;
            if (event.ticket.epoch) {
                std::printf("owner: %s\n", slots_.service(engine_, event.ticket) ? "take" : "stale");
            } else {
                const auto reply = player_.submit(engine_, event.line);
                std::printf("owner: %s\n", seed::message(reply));
            }
        }
        poll();
    }
    void render(const char* countText) {
        char* end;
        const auto frames = std::strtoul(countText, &end, 10);
        if (count_ || *end || frames < 1 || frames > 22050 * 8) {
            std::puts("render: drain FIFO first; choose 1-176400 frames");
            inputError_ = true;
            return;
        }
        uint32_t hash = 2166136261u;
        float peak = 0;
        const auto append = [&](int16_t value) {
            peak = std::max(peak, std::abs(float(value) / 32767));
            hash = (hash ^ static_cast<uint16_t>(value)) * 16777619u;
        };
        unsigned long left = frames;
        int16_t block[256]{};
        while (left >= 256) {
            player_.prepare(engine_);
            player_.render(engine_, block);
            for (auto value : block) append(value);
            left -= 256;
        }
        while (left) {
            --left;
            int16_t one[1]{};
            player_.prepare(engine_);
            player_.render(engine_, one);
            append(one[0]);
        }
        std::printf("render: %lu frames pcm=%08x peak=%.5f\n", frames, unsigned(hash), double(peak));
    }

    FileBank bank_;
    std::unique_ptr<Slots::Buffer> bytes_;
    Slots slots_;
    seed::Terminal engine_{seed::Sampler::wavRate};
    seed::Player player_;
    std::array<Event, 4> fifo_{};
    unsigned head_ = 0, count_ = 0;
    Slots::Reply last_{};
    bool inputError_ = false;
};
} // namespace

int main(int argc, char** argv) {
    if (argc < 3 || !take_store::directory(argv[1])) {
        std::fputs("Usage: take-shell EXISTING_TAKE_DIRECTORY 'console command' ...\n"
                   "Host UI scheduling: tick, drain, poll, render FRAMES.\n"
                   "Take commands: sample save/load 1-4, sample status/retry/cancel.\n", stderr);
        return 1;
    }
    Harness harness(argv[1]);
    for (int i = 2; i < argc; ++i) harness.submit(argv[i]);
    return harness.finish();
}
