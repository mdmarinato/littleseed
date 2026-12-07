#pragma once

#include <cstdint>
#include <cmath>

namespace mdma {

// Q16.16 fixed-point
using q16_16 = int32_t;
using uq16_16 = uint32_t;

// Q8.24 fixed-point for phase accumulators
using q8_24 = int32_t;
using uq8_24 = uint32_t;

// Q0.31 for filter coefficients
using q0_31 = int32_t;

constexpr q16_16 Q16_ONE = 0x10000;
constexpr q16_16 Q16_HALF = 0x8000;

inline q16_16 float_to_q16(float f) {
    return static_cast<q16_16>(f * 65536.0f);
}

inline float q16_to_float(q16_16 q) {
    return q * (1.0f / 65536.0f);
}

inline q16_16 q16_mul(q16_16 a, q16_16 b) {
    return static_cast<q16_16>((static_cast<int64_t>(a) * b) >> 16);
}

inline q16_16 q16_div(q16_16 a, q16_16 b) {
    if (b == 0) return 0x7FFFFFFF;
    return static_cast<q16_16>((static_cast<int64_t>(a) << 16) / b);
}

inline q16_16 q16_from_int(int32_t i) {
    return i << 16;
}

inline int32_t q16_to_int(q16_16 q) {
    return q >> 16;
}

// Q8.24 phase accumulator helpers
inline q8_24 float_to_q824(float f) {
    return static_cast<q8_24>(f * 16777216.0f);
}

inline float q824_to_float(q8_24 q) {
    return q * (1.0f / 16777216.0f);
}

inline q8_24 q824_mul(q8_24 a, q8_24 b) {
    return static_cast<q8_24>((static_cast<int64_t>(a) * b) >> 24);
}

// Fast approximations
inline float fast_sin(float x) {
    // x in [-pi, pi]
    const float B = 4.0f / 3.14159265359f;
    const float C = -4.0f / (3.14159265359f * 3.14159265359f);
    float y = B * x + C * x * (x < 0 ? -x : x);
    const float P = 0.225f;
    y = P * (y * (y < 0 ? -y : y) - y) + y;
    return y;
}

inline float fast_cos(float x) {
    return fast_sin(x + 1.57079632679f);
}

inline int32_t clamp_int32(int32_t v, int32_t min_v, int32_t max_v) {
    return v < min_v ? min_v : (v > max_v ? max_v : v);
}

inline int16_t clamp_int16(int32_t v, int16_t min_v, int16_t max_v) {
    return v < min_v ? min_v : (v > max_v ? max_v : v);
}

inline float clamp_float(float v, float min_v, float max_v) {
    return v < min_v ? min_v : (v > max_v ? max_v : v);
}

inline float lerp(float a, float b, float t) {
    return a + t * (b - a);
}

inline q16_16 q16_lerp(q16_16 a, q16_16 b, q16_16 t) {
    return a + q16_mul(b - a, t);
}

// Convert MIDI note to frequency (A440)
inline float midi_to_freq(uint8_t note) {
    return 440.0f * powf(2.0f, (static_cast<float>(note) - 69.0f) / 12.0f);
}

// Convert frequency to phase increment for given sample rate (Q8.24)
inline uq8_24 freq_to_phase_inc(float freq, uint32_t sample_rate) {
    return static_cast<uq8_24>((freq / sample_rate) * 16777216.0f);
}

// Convert cents to ratio
inline float cents_to_ratio(float cents) {
    return powf(2.0f, cents / 1200.0f);
}

// Convert semitones to ratio
inline float semitones_to_ratio(float semitones) {
    return powf(2.0f, semitones / 12.0f);
}

} // namespace mdma