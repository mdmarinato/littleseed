#pragma once
#ifndef __wasm__
#include <cstdint>

namespace seed {

// UI-task-only presentation routing. Ownership/ACK validation remains in
// the respective controllers; a completed older operation is still logged
// but never replaces a newer foreground intent or a command draft.
class NativeTakeFeedback {
public:
    enum class Channel : uint8_t { Ram, Live, Session, None };
    struct Outcome {
        uint32_t ticket=0;
        const char* last=nullptr; // only static controller feedback strings
    };
    void dismiss() noexcept { foreground_=Channel::None; }
    bool admit(Channel channel,uint32_t ticket) noexcept {
        if (!valid(channel) || !ticket || outcomes_[index(channel)].ticket) return false;
        outcomes_[index(channel)].ticket=ticket;
        foreground_=channel;
        return true;
    }
    bool adopt(Channel channel) noexcept {
        if (!valid(channel) || !outcomes_[index(channel)].ticket) return false;
        foreground_=channel;
        return true;
    }
    // The caller must first collect/validate ACK (or finish session).
    // A malformed ACK may be shown for the matching foreground, but must
    // never be marked complete or replace the last verified outcome.
    bool complete(Channel channel,uint32_t ticket,bool released,const char* message) noexcept {
        if (!valid(channel) || !ticket) return false;
        auto& state=outcomes_[index(channel)];
        if (state.ticket!=ticket) return false;
        const bool present=foreground_==channel;
        if (released) {
            state.ticket=0;
            state.last=message;
            if (present) foreground_=Channel::None;
        }
        return present;
    }
    Channel foreground() const noexcept { return foreground_; }
    Outcome outcome(Channel channel) const noexcept {
        return valid(channel) ? outcomes_[index(channel)] : Outcome{};
    }
private:
    static bool valid(Channel channel) noexcept { return uint8_t(channel)<uint8_t(Channel::None); }
    static unsigned index(Channel channel) noexcept { return unsigned(channel); }
    Outcome outcomes_[3]{};
    Channel foreground_=Channel::None;
};
static_assert(sizeof(NativeTakeFeedback)<=64,"UI status metadata only");
} // namespace seed
#endif
