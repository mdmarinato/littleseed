#include "../firmware/src/drone.h"
#include "../firmware/src/studio.h"
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {

void linkedLimiter(unsigned rate) {
    seed::BusDSP bus;
    uint8_t controls[seed::BusCount]{};
    controls[seed::Limit] = 80; // 0.60 full scale.
    const float mid = bus.process(0.5f, rate, controls, -0.5f);
    assert(std::abs(mid - bus.side - 0.6f) < 1e-6f);
    assert(std::abs(mid + bus.side) < 1e-6f);
    const float release = bus.process(0.1f, rate, controls, 0.05f);
    assert(release > 0.06f && release < 0.061f);
    assert(std::abs(release - 2 * bus.side) < 1e-6f);
    controls[seed::Limit] = 0;
    assert(bus.process(0.1f, rate, controls) == 0.1f);
    controls[seed::Limit] = 80;
    assert(bus.process(0.1f, rate, controls) == 0.1f);
}

void bypassRoom(unsigned rate) {
    seed::BusDSP bus;
    uint8_t controls[seed::BusCount]{};
    controls[seed::Verb] = 100;
    bus.process(1, rate, controls);
    controls[seed::Verb] = 0;
    assert(bus.process(0, rate, controls, 0.5f) == 0 && bus.side == 0.5f);
    controls[seed::Verb] = 100;
    for (unsigned i = 0; i < 4096; ++i)
        assert(bus.process(0, rate, controls) == 0 && bus.side == 0);
}

void sceneClock(unsigned rate) {
    seed::Drone drone(rate);
    seed::DroneSettings scene;
    scene.journey = 1;
    scene.voices = 6;
    scene.space = 100;
    drone.start(scene);
    for (unsigned i = 0; i < 15 * rate - 1; ++i) {
        const float x = drone.sample();
        assert(std::isfinite(x) && std::abs(x) < 1);
    }
    assert(drone.status().seconds == 14 && drone.status().phase == 0);
    drone.sample();
    assert(drone.status().seconds == 15 && drone.status().phase == 1);
}

// A high root and low air setting expose a cutoff that drifts with sample rate.
double sceneRms(unsigned rate, bool noiseOnly) {
    seed::Drone drone(rate);
    seed::DroneSettings scene;
    scene.root = 220;
    scene.space = scene.drift = scene.sub = 0;
    scene.air = noiseOnly ? 100 : 0;
    scene.voices = noiseOnly ? 1 : 2;
    drone.start(scene);
    for (unsigned i = 0; i < rate; ++i) drone.sample();
    double power = 0;
    for (unsigned i = 0; i < rate; ++i) {
        const double sample = drone.sample();
        power += sample * sample;
    }
    return std::sqrt(power / rate);
}

} // namespace

int main() {
    for (unsigned i = 0; i <= 65536; ++i) {
        const float phase = i / 65536.0f;
        assert(std::abs(seed::sine(phase) - seed::sineCurve(phase)) < 0.000006f);
    }
    const auto tone = sceneRms(22050, false);
    const auto air = sceneRms(22050, true);
    assert(tone > 0.0001 && air > 0.0001);
    constexpr unsigned rates[] = {22050, 44100, 48000, 96000};
    for (unsigned rate : rates) {
        linkedLimiter(rate);
        bypassRoom(rate);
        assert(std::abs(sceneRms(rate, false) / tone - 1) < 0.05);
        assert(std::abs(sceneRms(rate, true) / air - 1) < 0.10);
    }
    seed::ChannelDSP filter;
    uint8_t v[seed::ParamCount]{};
    v[seed::Mode] = 1;
    v[seed::Cutoff] = 45;
    assert(filter.tone(0, 22050, v, 0) == 0);
    assert(filter.tone(1e-20f, 22050, v, 0) > 0);
    assert(filter.tone(0.1f, 22050, v, 0) > 0);
    assert(filter.tone(0, 22050, v, 0) > 0);
    for (unsigned i=0; i<10000; ++i) filter.tone(0, 22050, v, 0);
    assert(!filter.band && !filter.base);
    v[seed::Resonance] = 72;
    v[seed::Cutoff] = 21;
    seed::ChannelDSP fresh;
    assert(filter.tone(0.5f, 48000, v, 0) == fresh.tone(0.5f, 48000, v, 0));
    sceneClock(22050);
    sceneClock(44101);
    std::puts("Audio: linked stereo limiting, room bypass, drone timing and tone passed.");
}
