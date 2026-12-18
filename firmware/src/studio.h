#pragma once
#include <stdint.h>
#include "sound.h"

namespace seed {

// Values are byte-sized on the wire. Append new controls to preserve slot order.
enum Param : unsigned {
    Osc, Second, Blend, Detune, Sustain, Release, Mode, Rate, Depth, Target, Width, FM,
    Low, Mid, High, Comp, Pan, Duck, Punch, Env,
    Tune, Attack, Decay, Tone, Resonance, Accent, Slide, Cutoff, Drive, Tremolo, Send, Level,
    ParamCount
};
inline constexpr const char* parameterNames[] = {
    "osc", "second", "blend", "detune", "sustain", "release", "mode", "rate", "depth", "target", "width", "fm",
    "low", "mid", "high", "comp", "pan", "duck", "punch", "env",
    "tune", "attack", "decay", "tone", "resonance", "accent", "slide", "cutoff", "drive", "tremolo", "send", "level"
};
inline constexpr unsigned paramMax(unsigned p) {
#ifdef __wasm__
    if (p == Osc) return 5;
#else
    if (p == Osc) return 7;
#endif
    return p == Second ? 4 : p == Mode || p == Target ? 3 : 100;
}
enum BusParam : unsigned { Swing, Sync, Verb, Chorus, Flanger, Distort, Limit, BusCount };
inline constexpr const char* busNames[] = {"swing", "sync", "verb", "chorus", "flanger", "distort", "limit"};
inline constexpr unsigned busMax(unsigned p) { return p == Sync ? 4 : p == Swing ? 75 : 100; }
static_assert(sizeof(parameterNames) / sizeof(*parameterNames) == ParamCount);
static_assert(sizeof(busNames) / sizeof(*busNames) == BusCount);

struct Step {
    uint8_t note = 128, velocity = 100, gate = 0, chance = 100, shift = 50;
    bool edited() const { return note != 128 || velocity != 100 || gate || chance != 100 || shift != 50; }
};
struct Lock { uint8_t channel, step, param, value; };
struct Lane {
    uint8_t patch[Tune]{0, 1, 0, 50, 0, 0, 0, 20, 0, 0, 50, 0, 50, 50, 50, 0, 50, 0, 0, 0};
    Step steps[64]{};
};
struct StudioData {
    Lane lanes[8]{};
    uint8_t bus[BusCount]{};
    static constexpr unsigned capacity = 128;
    Lock locks[capacity]{};
    unsigned count = 0;
    bool lock(unsigned ch, unsigned step, unsigned param, unsigned value) {
        for (unsigned i = 0; i < count; ++i) {
            auto& item = locks[i];
            if (item.channel == ch && item.step == step && item.param == param) {
                if (value > 100) item = locks[--count];
                else item.value = value;
                return true;
            }
        }
        if (value > 100) return true;
        if (count == capacity) return false;
        locks[count++] = {uint8_t(ch), uint8_t(step), uint8_t(param), uint8_t(value)};
        return true;
    }
    void clear(unsigned channel, int step = -1) {
        if (step < 0) lanes[channel - 1] = Lane{};
        else lanes[channel - 1].steps[step] = Step{};
        for (unsigned i = count; i--;) {
            if (locks[i].channel == channel && (step < 0 || locks[i].step == step)) locks[i] = locks[--count];
        }
    }
};

struct ChannelDSP {
    float low = 0, high = 0, follower = 0, band = 0, base = 0, phase = 0, mod = 0;
    unsigned eqRate = 0, toneRate = 0, toneCutoff = 0, toneResonance = 0;
    float fixedG = 0, fixedK = 0, fixedDenominator = 0;
    float lowPole = 0, highPole = 0, attack = 0, release = 0;
    float tone(float input, unsigned rate, const uint8_t* values, float envelope);
    float equalize(float input, unsigned rate, const uint8_t* values, float kick);
};

struct BusDSP {
    struct Tap {
        unsigned offset = 0;
        float fraction = 0;
        void set(float delay) {
            offset = static_cast<unsigned>(delay);
            fraction = delay - offset;
        }
    };
    Tap reflections[4];
    DelaySample ring[4096]{};
    unsigned head = 0, filled = 0;
    float phase = 0, limiter = 1, side = 0;
    unsigned cachedRate = 0;
    float phaseStep = 0, bassPole = 0, dampingPole = 0, limiterRelease = 0;
    float roomLow = 0, widthLow = 0, roomDamped = 0, widthDamped = 0;
    void clearRoom() {
        head = filled = 0;
        roomLow = widthLow = roomDamped = widthDamped = phase = 0;
    }
    void reset() {
        clearRoom();
        side = 0;
        limiter = 1;
    }
    float process(float input, unsigned rate, const uint8_t* controls, float panned = 0);
};

} // namespace seed
