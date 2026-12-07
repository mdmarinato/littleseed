#pragma once

#include <cstdint>
#include "../Fixed.h"

namespace mdma {

enum class SvfType : uint8_t {
    Lowpass,
    Highpass,
    Bandpass,
    Notch
};

struct SvfState {
    q16_16 lp = 0;   // lowpass state
    q16_16 bp = 0;   // bandpass state
};

class Svf {
public:
    Svf() : cutoff_(Q16_HALF), resonance_(Q16_ONE), type_(SvfType::Lowpass) {}

    void set_cutoff(float freq, uint32_t sample_rate) {
        // freq in Hz, normalized to Nyquist
        float norm = 2.0f * freq / sample_rate;
        if (norm > 0.99f) norm = 0.99f;
        if (norm < 0.001f) norm = 0.001f;
        cutoff_ = float_to_q16(norm);
    }

    void set_resonance(float q) {
        // q in range 0.5..20.0 roughly
        if (q < 0.5f) q = 0.5f;
        if (q > 20.0f) q = 20.0f;
        resonance_ = float_to_q16(q);
    }

    void set_type(SvfType t) { type_ = t; }

    void reset() {
        state_.lp = 0;
        state_.bp = 0;
    }

    // Process single sample, returns output based on filter type
    q16_16 process(q16_16 input) {
        // State variable filter (Chamberlin)
        // lp' = lp + f * bp
        // bp' = bp + f * (input - lp - q * bp)
        q16_16 f = cutoff_;
        q16_16 q = resonance_;

        q16_16 lp = state_.lp;
        q16_16 bp = state_.bp;

        q16_16 input_minus_lp = input - lp;
        q16_16 q_bp = q16_mul(q, bp);
        q16_16 bp_new = bp + q16_mul(f, input_minus_lp - q_bp);
        q16_16 lp_new = lp + q16_mul(f, bp_new);

        state_.lp = lp_new;
        state_.bp = bp_new;

        switch (type_) {
            case SvfType::Lowpass:  return lp_new;
            case SvfType::Highpass: return input - lp_new - q_bp;
            case SvfType::Bandpass: return bp_new;
            case SvfType::Notch:    return input - q_bp;
        }
        return lp_new;
    }

    // Process block of samples
    void process_block(const q16_16* input, q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process(input[i]);
        }
    }

    // Get current states for modulation
    q16_16 get_lp() const { return state_.lp; }
    q16_16 get_bp() const { return state_.bp; }
    q16_16 get_hp(q16_16 input) const { return input - state_.lp - q16_mul(resonance_, state_.bp); }

private:
    q16_16 cutoff_;
    q16_16 resonance_;
    SvfType type_;
    SvfState state_;
};

} // namespace mdma