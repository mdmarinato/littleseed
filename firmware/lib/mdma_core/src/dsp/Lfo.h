#pragma once

#include <cstdint>
#include "../Fixed.h"
#include "../Tables.h"

namespace mdma {

enum class LfoShape : uint8_t {
    Sine,
    Triangle,
    Saw,
    Square,
    Random,
    SampleHold
};

class Lfo {
public:
    Lfo() : phase_(0), phase_inc_(0), shape_(LfoShape::Sine), depth_(Q16_ONE), offset_(0) {}

    void set_rate(float hz, uint32_t sample_rate) {
        phase_inc_ = freq_to_phase_inc(hz, sample_rate);
    }

    void set_shape(LfoShape s) { shape_ = s; }
    void set_depth(float d) { depth_ = float_to_q16(clamp_float(d, 0.0f, 1.0f)); }
    void set_offset(float o) { offset_ = float_to_q16(clamp_float(o, -1.0f, 1.0f)); }

    void reset() { phase_ = 0; }

    // Process one sample, returns Q16.16 in range [-depth, +depth] + offset
    q16_16 process() {
        q16_16 out = 0;
        uq8_24 phase = phase_;

        switch (shape_) {
            case LfoShape::Sine:
                out = sine_lut_lerp(static_cast<q8_24>(phase));
                break;
            case LfoShape::Triangle: {
                // Triangle from phase: 0..0.5 -> 0..1, 0.5..1 -> 1..0
                uint32_t half = phase & 0x800000;
                uint32_t idx = (phase & 0x7FFFFF) << 1;
                if (half) idx = 0xFFFFFF - idx;
                out = static_cast<q16_16>((static_cast<int64_t>(idx) * 65536) >> 24) - Q16_HALF;
                out <<= 1; // Scale to full range
                break;
            }
            case LfoShape::Saw:
                out = static_cast<q16_16>((phase >> 8) - 0x800000);
                break;
            case LfoShape::Square:
                out = (phase & 0x800000) ? Q16_HALF : -Q16_HALF;
                break;
            case LfoShape::Random:
            case LfoShape::SampleHold:
                // These are handled externally with sample & hold logic
                out = 0;
                break;
        }

        phase_ += phase_inc_;

        // Apply depth and offset
        out = q16_mul(out, depth_);
        return out + offset_;
    }

    // Process block
    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process();
        }
    }

    // Get current phase (0..1)
    float get_phase() const {
        return phase_ * (1.0f / 16777216.0f);
    }

    // Set phase directly (0..1)
    void set_phase(float p) {
        phase_ = float_to_q824(clamp_float(p, 0.0f, 1.0f));
    }

private:
    uq8_24 phase_;
    uq8_24 phase_inc_;
    LfoShape shape_;
    q16_16 depth_;
    q16_16 offset_;
};

// Sample & Hold LFO (random values at rate)
class SampleHoldLfo {
public:
    SampleHoldLfo() : phase_(0), phase_inc_(0), current_(0), next_(0) {}

    void set_rate(float hz, uint32_t sample_rate) {
        phase_inc_ = freq_to_phase_inc(hz, sample_rate);
    }

    void reset() { phase_ = 0; current_ = 0; next_ = 0; }

    q16_16 process() {
        phase_ += phase_inc_;
        if (phase_ < phase_inc_) { // Wrapped - new sample
            current_ = next_;
            // Generate next random value (simple LCG)
            next_ = static_cast<q16_16>((static_cast<uint32_t>(current_) * 1664525 + 1013904223) & 0xFFFF);
            // Convert to signed -Q16..Q16 range
            next_ = (next_ & 0x8000) ? (next_ | 0xFFFF0000) : next_;
        }
        return current_;
    }

    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process();
        }
    }

private:
    uq8_24 phase_;
    uq8_24 phase_inc_;
    q16_16 current_;
    q16_16 next_;
};

} // namespace mdma