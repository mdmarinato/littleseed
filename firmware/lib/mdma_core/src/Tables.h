#pragma once

#include <cstdint>
#include <cmath>
#include "Fixed.h"

namespace mdma {

// Sine LUT: 2048 entries, Q16.16 format
constexpr size_t SINE_LUT_SIZE = 2048;
extern const q16_16 g_sine_lut[SINE_LUT_SIZE];

// Hann window LUT: 256 entries, float
constexpr size_t HANN_LUT_SIZE = 256;
extern const float g_hann_lut[HANN_LUT_SIZE];

// Exponential LUT for envelopes: 256 entries, Q16.16
constexpr size_t EXP_LUT_SIZE = 256;
extern const q16_16 g_exp_lut[EXP_LUT_SIZE];

// Linear to dB conversion LUT: 1024 entries, float
constexpr size_t LIN_TO_DB_LUT_SIZE = 1024;
extern const float g_lin_to_db_lut[LIN_TO_DB_LUT_SIZE];

// MIDI note to frequency (precomputed for notes 0-127)
extern const float g_midi_freq[128];

// Semitone ratios (12 semitones per octave)
extern const float g_semitone_ratio[12];

// Initialize all tables (call once at startup)
void tables_init();

// Fast sine lookup from Q8.24 phase
inline q16_16 sine_lut_q16(q8_24 phase) {
    // Top 11 bits index into 2048-entry table
    uint32_t idx = (static_cast<uint32_t>(phase) >> 13) & (SINE_LUT_SIZE - 1);
    return g_sine_lut[idx];
}

// Linear interpolated sine from Q8.24 phase
inline q16_16 sine_lut_lerp(q8_24 phase) {
    uint32_t idx = (static_cast<uint32_t>(phase) >> 13) & (SINE_LUT_SIZE - 1);
    uint32_t frac = (static_cast<uint32_t>(phase) >> 2) & 0x7FF; // 11 bits of fraction
    q16_16 a = g_sine_lut[idx];
    q16_16 b = g_sine_lut[(idx + 1) & (SINE_LUT_SIZE - 1)];
    return a + q16_mul(b - a, static_cast<q16_16>(frac << 5)); // frac * 32 = Q16.16
}

// Fast sine from float phase (0..1)
inline float sine_fast(float phase) {
    uint32_t idx = static_cast<uint32_t>(phase * SINE_LUT_SIZE) & (SINE_LUT_SIZE - 1);
    return q16_to_float(g_sine_lut[idx]);
}

// Hann window lookup
inline float hann_lut(float phase) {
    uint32_t idx = static_cast<uint32_t>(phase * HANN_LUT_SIZE) & (HANN_LUT_SIZE - 1);
    return g_hann_lut[idx];
}

// Exponential lookup for envelope (0..1 input)
inline float exp_lut(float x) {
    uint32_t idx = static_cast<uint32_t>(x * (EXP_LUT_SIZE - 1));
    if (idx >= EXP_LUT_SIZE) idx = EXP_LUT_SIZE - 1;
    return q16_to_float(g_exp_lut[idx]);
}

} // namespace mdma