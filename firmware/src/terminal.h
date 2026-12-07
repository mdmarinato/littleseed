#pragma once

namespace seed {

constexpr unsigned lineCapacity = 96;

enum class Reply {
    Empty, Started, Queued, Stopped, Help, Syntax, KickArguments,
    CutoffArguments, NeedsKick, QueueFull, LineTooLong
};

const char* message(Reply reply);

struct Status {
    unsigned bpm;
    unsigned bar;
    unsigned beat;
    unsigned cutoff;
    unsigned target;
    bool running;
    bool ramping;
    bool queued;
    unsigned hits;
};

class Terminal {
public:
    constexpr explicit Terminal(unsigned sampleRate)
        : rate_(sampleRate), beatPeriod_(sampleRate * 60),
          attackSamples_(sampleRate / 500),
          pitchDecay_(1 - 55.0f / sampleRate),
          amplitudeDecay_(1 - 16.0f / sampleRate) {}
    Reply submit(const char* line);
    float sample();
    Status status() const;

private:
    enum class Kind { Kick, Cutoff };
    struct Action { Kind kind; unsigned first; unsigned second; unsigned seconds; };
    static constexpr unsigned queueCapacity = 8;

    void applyQueued();
    void trigger();
    void stop();

    unsigned rate_;
    unsigned beatPeriod_;
    unsigned bpm_ = 130;
    unsigned beatPhase_ = 0;
    unsigned beat_ = 0;
    unsigned hits_ = 0;
    bool running_ = false;

    Action queue_[queueCapacity]{};
    unsigned queued_ = 0;

    float cutoff_ = 40;
    float rampFrom_ = 40;
    unsigned target_ = 40;
    unsigned rampLength_ = 0;
    unsigned rampElapsed_ = 0;
    float filter_ = 0;

    float phase_ = 0;
    float pitchSweep_ = 0;
    float envelope_ = 0;
    unsigned voiceAge_ = 0;
    unsigned attackSamples_;
    float pitchDecay_;
    float amplitudeDecay_;
};

} // namespace seed
