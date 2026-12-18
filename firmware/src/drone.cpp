#include "drone.h"
#include "pitch.h"

namespace seed {
namespace {

constexpr const char* moods[] = {"classic", "dark", "bright", "sacred", "cosmic", "minimal", "industrial", "nature"};
constexpr const char* scales[] = {"open", "suspended", "minor", "major", "stack", "dark"};
constexpr const char* tunings[] = {"just", "equal", "drift"};
constexpr const char* phases[] = {"arrival", "bloom", "suspend", "dissolve"};

constexpr unsigned tableSize = 512;
struct Tables { float waves[4][tableSize + 1]{}; };
constexpr Tables makeTables() {
    Tables tables;
    for (unsigned i = 0; i <= tableSize; ++i) {
        const float f = float(i % tableSize) / tableSize;
        const float fundamental = sine(f);
        const float second = sine(float((i * 2) % tableSize) / tableSize);
        const float third = sine(float((i * 3) % tableSize) / tableSize);
        const float fifth = sine(float((i * 5) % tableSize) / tableSize);
        tables.waves[0][i] = fundamental;
        tables.waves[1][i] = 0.87f * fundamental - 0.13f * third;
        tables.waves[2][i] = 0.62f * fundamental + 0.23f * second + 0.15f * third;
        tables.waves[3][i] = 0.53f * fundamental + 0.22f * second + 0.15f * third + 0.10f * fifth;
    }
    return tables;
}
alignas(32) constexpr auto tables = makeTables();

float wave(unsigned shape, float phase) {
    const float index = phase * tableSize;
    const auto first = static_cast<unsigned>(index);
    const auto& row = tables.waves[shape];
    if (first >= tableSize) return row[tableSize];
    return row[first] + (row[first + 1] - row[first]) * (index - first);
}

float magnitude(float value) { return value < 0 ? -value : value; }
float bounded(float value) { return value > 1 ? 1 : value < -1 ? -1 : value; }

// Preserve the 22.05 kHz Cardputer filter response in Studio. Convert the
// one-pole coefficient to its bilinear time constant and back at the new rate.
float scaledPole(float amount, unsigned rate) {
    return amount * 22050 / (rate + 0.5f * amount * (22050.0f - rate));
}

uint32_t stream(unsigned seed, uint32_t salt) {
    uint32_t mixed = (seed ^ salt) * 0x9e3779b9u;
    mixed ^= mixed >> 16;
    return mixed ? mixed : salt;
}
float random(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return float(state >> 8) * (1.0f / 16777216);
}

constexpr float ratios[][5] = {
    {1, 1.5f, 2, 3, 4}, {1, 4.0f/3, 1.5f, 2, 3}, {1, 1.2f, 1.5f, 2, 3.6f},
    {1, 1.25f, 1.5f, 2, 3.75f}, {1, 2, 3, 4, 5}, {1, 16.0f/15, 1.5f, 2, 3.2f}
};
constexpr float equalRatios[][5] = {
    {1, 1.498307f, 2, 2.996614f, 4}, {1, 1.33484f, 1.498307f, 2, 2.996614f},
    {1, 1.189207f, 1.498307f, 2, 3.563595f}, {1, 1.259921f, 1.498307f, 2, 3.775497f},
    {1, 2, 2.996614f, 4, 5.039684f}, {1, 1.059463f, 1.498307f, 2, 3.174802f}
};
constexpr DroneScale moodScale[] = {Open, Shadow, Major, Suspended, Stack, Open, Minor, Major};
constexpr unsigned roots[] = {33, 37, 41, 49, 55, 62, 65, 73, 82, 98};
constexpr unsigned majorSteps[] = {0, 2, 4, 5, 7, 9, 11};
constexpr unsigned minorSteps[] = {0, 2, 3, 5, 7, 8, 10};
constexpr float justMajor[] = {1, 9.0f/8, 5.0f/4, 4.0f/3, 1.5f, 5.0f/3, 15.0f/8};
constexpr float justMinor[] = {1, 9.0f/8, 6.0f/5, 4.0f/3, 1.5f, 8.0f/5, 9.0f/5};

} // namespace

const char* droneMoodName(unsigned value) { return value < 8 ? moods[value] : ""; }
const char* droneScaleName(unsigned value) { return value < 6 ? scales[value] : ""; }
const char* droneTuningName(unsigned value) { return value < 3 ? tunings[value] : ""; }
const char* dronePhaseName(unsigned value) { return value < 4 ? phases[value] : ""; }

void Drone::begin(const DroneSettings& settings) {
    settings_ = settings;
    active_ = true;
    stopping_ = pending_ = false;
    filled_ = ticks_ = phase_ = clock_ = 0;
    inverseRate_ = 1.0f / rate_;
    pitchStep_ = 1.7f * inverseRate_;
    gainStep_ = 1.5f * inverseRate_;
    breathStep_ = (0.025f + settings.time * 0.001f) * inverseRate_;
    driftDepth_ = settings.drift * 0.000055f;
    noisePole_ = scaledPole(0.09f, rate_);
    roomPole_ = scaledPole(0.22f, rate_);
    // White noise power per Hz falls as the sample rate rises.
    noiseGain_ = settings.air * (settings.mood == Nature ? 0.0012f : 0.00035f)
                 * __builtin_sqrtf(rate_ / 22050.0f);
    limit_ = settings.safe && settings.volume > 50 ? 0.5f : settings.volume * 0.01f;
    gain_ = low_ = dc_ = noiseLow_ = peak_ = breath_ = 0;
    pitchRandom_ = stream(settings.seed, 0xa173u);
    timbreRandom_ = stream(settings.seed, 0xb258u);
    motionRandom_ = stream(settings.seed, 0xc391u);
    eventRandom_ = stream(settings.seed, 0xd4c7u);
    noiseRandom_ = stream(settings.seed, 0xe5f1u);
    const auto position = static_cast<unsigned>(random(pitchRandom_) * 7);
    rootFrequency_ = settings.midiRoot < 128 ? midiFrequency(settings.midiRoot) :
                     settings.root ? settings.root : roots[position + (settings.mood == Bright ? 3 : 0)];
    root_ = static_cast<unsigned>(rootFrequency_ + 0.5f);
    scale_ = settings.scale == MoodScale ? moodScale[settings.mood] : settings.scale;
    const unsigned lengths[] = {19, 23, 29, 37};
    // Scale all lines together instead of collapsing them to identical delays.
    constexpr unsigned maxRate = (delaySize - 1) * 1000 / 37;
    const unsigned roomRate = rate_ < maxRate ? rate_ : maxRate;
    for (unsigned i = 0; i < 4; ++i) {
        size_[i] = 1 + roomRate * lengths[i] / 1000;
        write_[i] = 0;
        damped_[i] = 0;
    }

    for (unsigned i = 0; i < settings.voices; ++i) {
        auto& voice = voices_[i];
        voice = Voice{};
        voice.phase = random(motionRandom_);
        voice.twin = random(motionRandom_);
        voice.movement = random(motionRandom_);
        voice.rate = (0.018f + random(motionRandom_) * 0.1f) * (0.5f + settings.time * 0.015f) / rate_;
        const float ratio = !i ? 0.5f : settings.tuning == Equal ? equalRatios[scale_][i - 1] : ratios[scale_][i - 1];
        const float tuning = settings.tuning == Drift ? 1 + (random(pitchRandom_) - 0.5f) * 0.006f : 1;
        voice.target = voice.increment = rootFrequency_ * ratio * tuning / rate_;
        voice.detune = i ? (random(timbreRandom_) * 0.004f + 0.001f) : 0.0008f;
        const unsigned colour = static_cast<unsigned>(random(timbreRandom_) * 4);
        voice.shape = i == 0 ? 0 : i == 1 ? 1 : (colour + settings.mood) % 4;
    }
    brightness_ = targetBrightness_ = scaledPole(0.015f + settings.air * 0.0025f, rate_);
    conduct();
}

void Drone::start(const DroneSettings& settings) {
    if (!active_) begin(settings);
    else {
        nextSettings_ = settings;
        pending_ = stopping_ = true;
    }
}

void Drone::silence() {
    active_ = pending_ = stopping_ = false;
    peak_ = 0;
}

void Drone::stop() {
    pending_ = false;
    stopping_ = true;
}

void Drone::mutate(unsigned amount) {
    if (!active_ || stopping_ || !amount) return;
    const float strength = amount * 0.01f;
    const auto index = 1 + static_cast<unsigned>(random(eventRandom_) * (settings_.voices - 1));
    if (index < settings_.voices) {
        auto& voice = voices_[index];
        const bool diatonic = settings_.midiRoot < 128 && (scale_ == Major || scale_ == Minor);
        const auto interval = static_cast<unsigned>(random(pitchRandom_) * (diatonic ? 7 : 5));
        if (amount >= 25) {
            if (diatonic && settings_.tuning == Equal) {
                const auto& steps = scale_ == Major ? majorSteps : minorSteps;
                voice.target = midiFrequency(settings_.midiRoot + steps[interval]) / rate_;
            } else {
                const float* tones = diatonic ? (scale_ == Major ? justMajor : justMinor) :
                                     settings_.tuning == Equal ? equalRatios[scale_] : ratios[scale_];
                voice.target = rootFrequency_ * tones[interval] / rate_;
            }
        }
        voice.detune = 0.0006f + random(timbreRandom_) * strength * 0.008f;
    }
    const float air = 0.0015f + strength * 0.0025f * random(timbreRandom_);
    targetBrightness_ = scaledPole(0.015f + settings_.air * air, rate_);
}

void Drone::conduct() {
    const unsigned length = settings_.journey * 600;
    const unsigned elapsed = ticks_ % length;
    phase_ = elapsed * 4 / length;
    const float balance = float((elapsed * 4) % length) / length;
    const float densities[] = {0.12f, 0.50f, 0.91f, 0.72f, 0.12f};
    const float density = (densities[phase_] + (densities[phase_ + 1] - densities[phase_]) * balance)
                          * (0.5f + settings_.bloom * 0.01f);
    for (unsigned i = 0; i < settings_.voices; ++i) {
        auto& voice = voices_[i];
        if (i == 0) voice.targetGain = 0.21f * settings_.sub * 0.01f;
        else {
            const float activation = bounded(density * 6 - (i - 2.0f));
            voice.targetGain = (activation > 0 ? activation : 0) * (i > 3 ? 0.065f : 0.14f);
        }
    }
    if (!ticks_) return;
    if (settings_.evolve && ticks_ % (settings_.evolve * 10) == 0) mutate(30 + static_cast<unsigned>(random(eventRandom_) * 25));
    if (!elapsed) mutate(45);
}

SEED_HOT float Drone::reverberate(float input) {
    float voice[4];
    for (unsigned i = 0; i < 4; ++i) {
        const float delayed = filled_ >= size_[i] ? delay_[i][write_[i]].read() : 0;
        damped_[i] += roomPole_ * (delayed - damped_[i]);
        voice[i] = damped_[i];
    }
    const float a = voice[0] + voice[1], b = voice[0] - voice[1];
    const float c = voice[2] + voice[3], d = voice[2] - voice[3];
    const float matrix[] = {a + c, b + d, a - c, b - d};
    for (unsigned i = 0; i < 4; ++i) {
        const float next = bounded((i & 1 ? -input : input) * 0.24f + matrix[i] * 0.37f);
        delay_[i][write_[i]].write(next);
        if (++write_[i] == size_[i]) write_[i] = 0;
    }
    return (a + c) * 0.45f;
}

SEED_HOT float Drone::sample() {
    if (!active_) return 0;
    if (stopping_ && gain_ <= 0) {
        if (pending_) begin(nextSettings_);
        else {
            active_ = false;
            peak_ = 0;
            return 0;
        }
    }
    if (stopping_) gain_ -= 35.0f * inverseRate_;
    else if (gain_ < limit_) {
        gain_ += 0.65f * inverseRate_;
        if (gain_ > limit_) gain_ = limit_;
    }
    float dry = 0;
    for (unsigned i = 0; i < settings_.voices; ++i) {
        auto& voice = voices_[i];
        voice.increment += (voice.target - voice.increment) * pitchStep_;
        voice.gain += (voice.targetGain - voice.gain) * gainStep_;
        voice.movement += voice.rate;
        if (voice.movement >= 1) voice.movement -= 1;
        const float drift = wave(0, voice.movement) * driftDepth_;
        voice.phase += voice.increment * (1 + drift - voice.detune);
        voice.twin += voice.increment * (1 + drift + voice.detune);
        if (voice.phase >= 1) voice.phase -= 1;
        if (voice.twin >= 1) voice.twin -= 1;
        dry += (wave(voice.shape, voice.phase) + wave(voice.shape, voice.twin)) * voice.gain * 0.5f;
    }
    if (settings_.air) {
        noiseLow_ += noisePole_ * (random(noiseRandom_) * 2 - 1 - noiseLow_);
        dry += noiseLow_ * noiseGain_;
    }
    breath_ += breathStep_;
    if (breath_ >= 1) breath_ -= 1;
    const float breathing = wave(0, breath_);
    brightness_ += (targetBrightness_ - brightness_) * inverseRate_;
    dc_ += (110.0f * inverseRate_) * (dry - dc_);
    low_ += brightness_ * (1 + 0.45f * breathing) * (dry - dc_ - low_);
    const float wet = settings_.space ? reverberate(low_) * settings_.space * 0.01f : 0;
    if (filled_ < delaySize) ++filled_;
    // The first tick ends after 100 ms, including at rates not divisible by ten.
    clock_ += 10;
    if (clock_ >= rate_) {
        clock_ -= rate_;
        ++ticks_;
        conduct();
    }
    const float signal = (low_ * (0.83f + breathing * 0.15f) + wet) * (gain_ > 0 ? gain_ : 0);
    const float output = signal / (1 + magnitude(signal));
    peak_ *= 1 - 4.0f * inverseRate_;
    if (magnitude(output) > peak_) peak_ = magnitude(output);
    return output;
}

DroneStatus Drone::status() const {
    return {active_, settings_.seed, root_, settings_.voices, settings_.mood, scale_, settings_.tuning,
            phase_, ticks_ / 10, static_cast<unsigned>(peak_ * 100 + 0.5f)};
}

} // namespace seed
