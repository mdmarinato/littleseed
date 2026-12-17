#pragma once
#include <stdint.h>
#include "sound.h"

namespace seed {

enum DroneMood { Classic, Dark, Bright, Sacred, Cosmic, Minimal, Industrial, Nature };
enum DroneScale { Open, Suspended, Minor, Major, Stack, Shadow, MoodScale };
enum DroneTuning { Just, Equal, Drift };

struct DroneSettings {
    unsigned seed = 42, root = 0, voices = 4, midiRoot = 128;
    unsigned air = 40, drift = 20, time = 50, bloom = 80, space = 35, sub = 55, volume = 40;
    unsigned journey = 5, evolve = 120;
    DroneMood mood = Classic;
    DroneScale scale = MoodScale;
    DroneTuning tuning = Just;
    bool safe = true;
};

struct DroneStatus {
    unsigned active, seed, root, voices, mood, scale, tuning, phase, seconds, peak;
};

const char* droneMoodName(unsigned mood);
const char* droneScaleName(unsigned scale);
const char* droneTuningName(unsigned tuning);
const char* dronePhaseName(unsigned phase);

class Drone {
public:
    constexpr explicit Drone(unsigned rate) : rate_(rate) {}
    void start(const DroneSettings& settings);
    void stop();
    void silence();
    void mutate(unsigned amount);
    float sample();
    bool active() const { return active_; }
    DroneStatus status() const;
    const DroneSettings& settings() const { return settings_; }
    const DroneSettings& sceneSettings() const { return pending_ ? nextSettings_ : settings_; }

private:
    struct Voice {
        float phase = 0, twin = 0, movement = 0, rate = 0;
        float increment = 0, target = 0, detune = 0, gain = 0, targetGain = 0;
        unsigned shape = 0;
    };
    static constexpr unsigned delaySize = 2048;
    void begin(const DroneSettings& settings);
    void conduct();
    float reverberate(float input);

    unsigned rate_, filled_ = 0, ticks_ = 0, clock_ = 0, root_ = 0, phase_ = 0;
    float inverseRate_ = 0, pitchStep_ = 0, gainStep_ = 0, breathStep_ = 0;
    float driftDepth_ = 0, noisePole_ = 0, roomPole_ = 0, noiseGain_ = 0, limit_ = 0;
    float rootFrequency_ = 0;
    unsigned write_[4]{}, size_[4]{};
    bool active_ = false, stopping_ = false, pending_ = false;
    DroneSettings settings_, nextSettings_;
    DroneScale scale_ = Open;
    Voice voices_[6]{};
    uint32_t pitchRandom_ = 1, timbreRandom_ = 1, motionRandom_ = 1, eventRandom_ = 1, noiseRandom_ = 1;
    DelaySample delay_[4][delaySize]{};
    float damped_[4]{}, gain_ = 0, low_ = 0, dc_ = 0, noiseLow_ = 0, peak_ = 0;
    float breath_ = 0, brightness_ = 0.1f, targetBrightness_ = 0.1f;
};

} // namespace seed
