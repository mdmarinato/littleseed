#pragma once
#include <stdint.h>

namespace seed {

// One turn, with a rising zero crossing at 0.25. Evaluate sin(pi*x/2)
// on [-1,1] so both targets can use the same curve without libm.
constexpr float sine(float phase) {
    const float x = phase < 0.5f ? phase * 4 - 1 : 3 - phase * 4;
    const float y = x * x;
    return x * (1.57079633f + y * (-0.6459641f + y * (0.07969263f +
           y * (-0.004681754f + y * (0.000160441f - y * 0.00000359884f)))));
}

// The Studio keeps feedback in float. Use compact fixed-point delay
// memory on the ESP32, where the two drones share RAM with the mixer.
struct DelaySample {
#ifdef __wasm__
    float value = 0;
    float read() const { return value; }
    void write(float x) { value = x; }
#else
    int16_t value = 0;
    float read() const { return value / 32767.0f; }
    void write(float x) { value = static_cast<int16_t>(x * 32767); }
#endif
};
} // namespace seed
