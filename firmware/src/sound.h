#pragma once
#include <stdint.h>

// Limit speed optimization to the per-sample path. Keep the largest two
// kernels off the shared instruction cache on the ESP32-S3.
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_attr.h>
#define SEED_HOT __attribute__((optimize("O2"), aligned(32)))
#define SEED_KERNEL IRAM_ATTR __attribute__((optimize("O2")))
#else
#define SEED_HOT
#define SEED_KERNEL
#endif

namespace seed {

// One turn, with a rising zero crossing at 0.25. Evaluate sin(pi*x/2)
// on [-1,1] so both targets can use the same curve without libm.
constexpr float sineCurve(float phase) {
    const float x = phase < 0.5f ? phase * 4 - 1 : 3 - phase * 4;
    const float y = x * x;
    return x * (1.57079633f + y * (-0.6459641f + y * (0.07969263f +
           y * (-0.004681754f + y * (0.000160441f - y * 0.00000359884f)))));
}

// The table includes the wrap point for linear interpolation. The firmware
// and the host accuracy test share the same constant data and lookup path.
#if defined(ARDUINO_ARCH_ESP32) || defined(SEED_TEST_TABLE)
struct SineTable {
    static constexpr int size = 1024;
    float values[size + 1]{};
    constexpr SineTable() {
        for (int i = 0; i <= size; ++i) values[i] = sineCurve(float(i) / size);
    }
};
alignas(32) inline constexpr SineTable sineTable{};
constexpr float sine(float phase) {
    const float pos = phase * SineTable::size;
    const int i = int(pos);
    if (unsigned(i) >= SineTable::size) return sineCurve(phase);
    const float a = sineTable.values[i];
    return a + (sineTable.values[i + 1] - a) * (pos - i);
}
#else
constexpr float sine(float phase) { return sineCurve(phase); }
#endif

// The Studio keeps feedback in float. Use compact fixed-point delay
// memory on the ESP32, where the two drones share RAM with the mixer.
struct DelaySample {
#ifdef __wasm__
    float value = 0;
    float read() const { return value; }
    void write(float x) { value = x; }
#else
    int16_t value = 0;
    float read() const { return value * (1.0f / 32767.0f); }
    void write(float x) { value = static_cast<int16_t>(x * 32767); }
#endif
};
} // namespace seed
