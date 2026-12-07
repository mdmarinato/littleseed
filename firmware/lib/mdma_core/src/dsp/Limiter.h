#pragma once

#include <cstdint>
#include "../Fixed.h"

namespace mdma {

// Soft limiter with lookahead-like behavior using envelope follower
class Limiter {
public:
    Limiter() : threshold_(float_to_q16(0.9f)), knee_(float_to_q16(0.1f)),
                attack_ms_(1.0f), release_ms_(100.0f), sample_rate_(22050) {
        update_coeffs();
        envelope_ = 0;
    }

    void set_sample_rate(uint32_t sr) {
        sample_rate_ = sr;
        update_coeffs();
    }

    void set_threshold(float db) {
        // db: 0..-24 dB
        if (db > 0.0f) db = 0.0f;
        if (db < -24.0f) db = -24.0f;
        threshold_ = float_to_q16(powf(10.0f, db / 20.0f));
    }

    void set_knee(float db) {
        // knee width in dB
        if (db < 0.1f) db = 0.1f;
        if (db > 12.0f) db = 12.0f;
        knee_ = float_to_q16(powf(10.0f, db / 20.0f));
    }

    void set_attack(float ms) {
        attack_ms_ = ms;
        update_coeffs();
    }

    void set_release(float ms) {
        release_ms_ = ms;
        update_coeffs();
    }

    void reset() { envelope_ = 0; }

    // Process single sample (Q16.16 input, returns Q16.16)
    q16_16 process(q16_16 input) {
        // Absolute value
        q16_16 abs_in = input >= 0 ? input : -input;

        // Envelope follower
        if (abs_in > envelope_) {
            envelope_ = envelope_ + attack_coeff_ * (abs_in - envelope_);
        } else {
            envelope_ = envelope_ + release_coeff_ * (abs_in - envelope_);
        }

        // Compute gain reduction
        q16_16 gain = Q16_ONE;

        if (envelope_ > threshold_) {
            // Soft knee compression
            q16_16 over = envelope_ - threshold_;
            q16_16 knee_range = knee_;

            if (over < knee_range) {
                // Quadratic knee
                q16_16 knee_frac = q16_div(over, knee_range);
                q16_16 reduction = q16_mul(knee_frac, knee_frac); // x^2
                gain = Q16_ONE - q16_mul(reduction, over);
            } else {
                // Hard limiting above knee
                gain = q16_div(threshold_ + knee_range, envelope_);
            }
        }

        return q16_mul(input, gain);
    }

    // Process block (in-place)
    void process_block(q16_16* data, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            data[i] = process(data[i]);
        }
    }

    // Process block (separate input/output)
    void process_block(const q16_16* input, q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process(input[i]);
        }
    }

    float get_envelope_db() const {
        float env = q16_to_float(envelope_);
        return env > 0 ? 20.0f * log10f(env) : -96.0f;
    }

    // Alias for in-place processing (same as process_block)
    void process_block_inplace(q16_16* data, size_t n) {
        process_block(data, n);
    }

private:
    void update_coeffs() {
        float sr = static_cast<float>(sample_rate_);
        attack_coeff_  = float_to_q16(1.0f - expf(-1000.0f / (attack_ms_  * sr)));
        release_coeff_ = float_to_q16(1.0f - expf(-1000.0f / (release_ms_ * sr)));
    }

    q16_16 threshold_;
    q16_16 knee_;
    float attack_ms_;
    float release_ms_;
    uint32_t sample_rate_;

    q16_16 attack_coeff_;
    q16_16 release_coeff_;
    q16_16 envelope_;
};

} // namespace mdma