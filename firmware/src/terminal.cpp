#include "terminal.h"

namespace seed {
namespace {

class Input {
public:
    explicit Input(const char* line) : next_(line) {}

    bool take(const char* token) {
        space();
        const char* cursor = next_;
        while (*token) {
            if (*cursor != *token) return false;
            ++cursor;
            ++token;
        }
        next_ = cursor;
        return true;
    }

    bool number(unsigned& result, unsigned maximum) {
        space();
        result = 0;
        if (*next_ < '0' || *next_ > '9') return false;
        do {
            result = result * 10 + static_cast<unsigned>(*next_++ - '0');
            if (result > maximum) return false;
        } while (*next_ >= '0' && *next_ <= '9');
        return true;
    }

    bool end() {
        space();
        return *next_ == '\0';
    }

private:
    void space() {
        while (*next_ == ' ' || *next_ == '\t') ++next_;
    }

    const char* next_;
};

// Parabolic sine approximation with a correction near the peaks.
float sine(float phase) {
    float x = phase < 0.5f ? phase * 4 - 1 : 3 - phase * 4;
    const float absolute = x < 0 ? -x : x;
    return x * (1.225f - 0.225f * absolute);
}

} // namespace

const char* message(Reply reply) {
    switch (reply) {
        case Reply::Empty: return "";
        case Reply::Started: return "Playing on beat 1";
        case Reply::Queued: return "Queued for next beat";
        case Reply::Stopped: return "Stopped";
        case Reply::Help: return "kick / cutoff / stop / help";
        case Reply::Syntax: return "Unknown command or separator";
        case Reply::KickArguments: return "Use kick(techno,40-240,sub)";
        case Reply::CutoffArguments: return "Cutoff: 0-100, 1-300 seconds";
        case Reply::NeedsKick: return "Start with kick(techno,130,sub)";
        case Reply::QueueFull: return "Queue full. Try next beat";
        case Reply::LineTooLong: return "Command is too long";
    }
    return "";
}

Reply Terminal::submit(const char* line) {
    unsigned length = 0;
    while (line[length]) {
        if (++length == lineCapacity) return Reply::LineTooLong;
    }

    Input input(line);
    if (input.end()) return Reply::Empty;
    if (input.take("help")) {
        return input.take("(") && input.take(")") && input.end() ? Reply::Help : Reply::Syntax;
    }
    if (input.take("stop")) {
        if (!input.take("(") || !input.take(")") || !input.end()) return Reply::Syntax;
        stop();
        return Reply::Stopped;
    }

    Action actions[queueCapacity]{};
    unsigned count = 0;
    bool startsKick = false;
    do {
        if (count == queueCapacity) return Reply::QueueFull;
        auto& action = actions[count++];
        if (input.take("kick.cutoff")) {
            action.kind = Kind::Cutoff;
            if (!input.take("(") || !input.number(action.first, 100) || !input.take("-") ||
                !input.number(action.second, 100) || !input.take(",") ||
                !input.number(action.seconds, 300) || !action.seconds) {
                return Reply::CutoffArguments;
            }
            input.take("s");
            if (!input.take(")")) return Reply::CutoffArguments;
        } else if (input.take("kick")) {
            action.kind = Kind::Kick;
            if (!input.take("(") || !input.take("techno") || !input.take(",") ||
                !input.number(action.first, 240) || action.first < 40 ||
                !input.take(",") || !input.take("sub") || !input.take(")")) {
                return Reply::KickArguments;
            }
            startsKick = true;
        } else {
            return Reply::Syntax;
        }
    } while (input.take("&&"));
    if (!input.end()) return Reply::Syntax;
    if (!running_ && !startsKick) return Reply::NeedsKick;
    if (count > queueCapacity - queued_) return Reply::QueueFull;
    for (unsigned i = 0; i < count; ++i) queue_[queued_++] = actions[i];
    if (running_) return Reply::Queued;

    running_ = true;
    applyQueued();
    trigger();
    return Reply::Started;
}

void Terminal::applyQueued() {
    for (unsigned i = 0; i < queued_; ++i) {
        const auto& action = queue_[i];
        if (action.kind == Kind::Kick) {
            bpm_ = action.first;
        } else {
            cutoff_ = rampFrom_ = static_cast<float>(action.first);
            target_ = action.second;
            rampLength_ = action.seconds * rate_;
            rampElapsed_ = 0;
        }
    }
    queued_ = 0;
}

void Terminal::trigger() {
    phase_ = 0.25f;
    pitchSweep_ = 1;
    envelope_ = 1;
    voiceAge_ = 0;
    ++hits_;
}

void Terminal::stop() {
    running_ = false;
    queued_ = 0;
    beatPhase_ = 0;
    beat_ = 0;
    hits_ = 0;
    rampLength_ = rampElapsed_ = 0;
    target_ = static_cast<unsigned>(cutoff_ + 0.5f);
    envelope_ = 0;
    filter_ = 0;
}

float Terminal::sample() {
    if (!running_) return 0;
    if (beatPhase_ >= beatPeriod_) {
        beatPhase_ -= beatPeriod_;
        ++beat_;
        applyQueued();
        trigger();
    }
    beatPhase_ += bpm_;

    const float scaled = cutoff_ * 0.01f;
    const float angular = 6.2831853f * (35 + 16000 * scaled * scaled * scaled);
    const float filterWeight = angular / (rate_ + angular);
    float dry = 0;
    if (envelope_ > 0.001f) {
        const float attack = voiceAge_ < attackSamples_ ? static_cast<float>(voiceAge_) / attackSamples_ : 1;
        dry = 0.82f * attack * envelope_ * sine(phase_);
        ++voiceAge_;
        phase_ += (49 + 107 * pitchSweep_) / rate_;
        if (phase_ >= 1) phase_ -= 1;
        pitchSweep_ *= pitchDecay_;
        envelope_ *= amplitudeDecay_;
    }
    filter_ += filterWeight * (dry - filter_);

    if (rampElapsed_ < rampLength_) {
        ++rampElapsed_;
        const float fraction = static_cast<float>(rampElapsed_) / rampLength_;
        cutoff_ = rampFrom_ + (static_cast<float>(target_) - rampFrom_) * fraction;
    }
    return filter_;
}

Status Terminal::status() const {
    return {bpm_, beat_ / 4 + 1, beat_ % 4 + 1, static_cast<unsigned>(cutoff_ + 0.5f),
            target_, running_, rampElapsed_ < rampLength_, queued_ != 0, hits_};
}

} // namespace seed
