#pragma once

#include <cstdint>
#include <array>
#include "../Fixed.h"
#include "../Tables.h"
#include "../Event.h"
#include "../dsp/Adsr.h"

namespace mdma {

// FM Algorithm definitions
struct FmAlgorithm {
    // For each operator (0=op1/carrier, 3=op4/modulator):
    // bit i set = operator i modulates this operator
    uint8_t mod_mask[4];
    // Which operators are carriers (output to mixer)
    uint8_t carrier_mask;
};

// 8 classic FM algorithms
constexpr FmAlgorithm FM_ALGORITHMS[8] = {
    // Alg 1: 4->3->2->1
    {{0x08, 0x04, 0x02, 0x00}, 0x01},
    // Alg 2: (4+3)->2->1
    {{0x0C, 0x04, 0x02, 0x00}, 0x01},
    // Alg 3: 4->3->1, 2->1
    {{0x0A, 0x04, 0x00, 0x00}, 0x01},
    // Alg 4: 4->(3,2)->1
    {{0x0C, 0x00, 0x00, 0x00}, 0x01},
    // Alg 5: 4->3, 2->1
    {{0x08, 0x00, 0x02, 0x00}, 0x03},
    // Alg 6: 4->3, 4->2, 4->1
    {{0x0E, 0x00, 0x00, 0x00}, 0x01},
    // Alg 7: 4->3->2, 4->1
    {{0x0C, 0x04, 0x00, 0x00}, 0x03},
    // Alg 8: all carriers (additive)
    {{0x00, 0x00, 0x00, 0x00}, 0x0F}
};

struct FmOperatorParams {
    // Ratio: coarse (1..32) + fine (-1..1 semitones)
    uint8_t ratio_coarse = 1;
    int8_t  ratio_fine = 0;      // -128..127 -> -1..1 semitones
    // Level: 0..99
    uint8_t level = 99;
    // ADSR
    float attack_ms = 10.0f;
    float decay_ms = 100.0f;
    float sustain = 0.7f;
    float release_ms = 200.0f;
    // Velocity sensitivity 0..1
    float vel_sens = 0.5f;
    // Waveform: 0=sine, 1=half-sine, 2=abs-sine, 3=quarter-sine-pulse
    uint8_t waveform = 0;
    // Feedback (only for operator 4)
    uint8_t feedback = 0;  // 0..7

    FmOperatorParams() = default;
};

struct FmVoiceParams {
    FmOperatorParams ops[4];
    uint8_t algorithm = 0;
    // Global index scaling (modulation depth)
    float index = 1.0f;
    // Pitch bend range in semitones
    uint8_t bend_range = 2;
};

class FmOperator {
public:
    FmOperator() : phase_(0), phase_inc_(0), env_(), level_(Q16_ONE), 
                   ratio_coarse_(1), ratio_fine_(0), waveform_(0), feedback_(0),
                   vel_sens_(float_to_q16(0.5f)), mod_index_(Q16_ONE) {}

    void set_params(const FmOperatorParams& p) {
        ratio_coarse_ = p.ratio_coarse;
        ratio_fine_ = p.ratio_fine;
        level_ = float_to_q16(p.level / 99.0f);
        waveform_ = p.waveform;
        feedback_ = p.feedback;
        vel_sens_ = float_to_q16(p.vel_sens);
        env_.set_params(AdsrParams{p.attack_ms, p.decay_ms, p.sustain, p.release_ms});
    }

    void set_sample_rate(uint32_t sr) { env_.set_sample_rate(sr); }

    void set_mod_index(float idx) { mod_index_ = float_to_q16(idx); }

    void note_on(uint8_t note, uint8_t velocity) {
        // Calculate phase increment from note + ratio
        float base_freq = g_midi_freq[note];
        float ratio = ratio_coarse_ + (ratio_fine_ / 128.0f); // fine in semitones
        float freq = base_freq * ratio;
        phase_inc_ = freq_to_phase_inc(freq, 22050);

        // Velocity scaling
        float vel = velocity / 127.0f;
        float vel_scale = 1.0f - q16_to_float(vel_sens_) * (1.0f - vel);
        env_.note_on();
    }

    void note_off() { env_.note_off(); }

    void reset() { phase_ = 0; env_.reset(); }

    // Process with modulation input (Q16.16), returns output (Q16.16)
    q16_16 process(q16_16 mod_input) {
        // Apply modulation to phase
        q16_16 mod_phase = q16_mul(mod_input, mod_index_);
        q8_24 phase = phase_ + static_cast<q8_24>(mod_phase << 8);

        // Generate waveform
        q16_16 out = 0;
        switch (waveform_) {
            case 0: // Sine
                out = sine_lut_lerp(phase);
                break;
            case 1: // Half sine (positive only)
                out = sine_lut_lerp(phase);
                if (out < 0) out = 0;
                break;
            case 2: // Abs sine
                out = sine_lut_lerp(phase);
                if (out < 0) out = -out;
                break;
            case 3: // Quarter sine pulse
                out = (phase & 0x400000) ? sine_lut_lerp(phase) : 0;
                break;
        }

        // Apply envelope
        q16_16 env_level = env_.process();
        out = q16_mul(out, q16_mul(env_level, level_));

        // Feedback (only for op 4, handled externally)
        // Phase increment
        phase_ += phase_inc_;

        return out;
    }

    // Process without modulation (carrier)
    q16_16 process_carrier() {
        q16_16 out = sine_lut_lerp(phase_);
        q16_16 env_level = env_.process();
        out = q16_mul(out, q16_mul(env_level, level_));
        phase_ += phase_inc_;
        return out;
    }

    float get_env_level() const { return env_.get_level(); }
    bool is_active() const { return env_.is_active(); }

    uq8_24 get_phase() const { return phase_; }
    void set_phase(uq8_24 p) { phase_ = p; }

public:
    // Getters for private members needed by FmVoice
    uint8_t get_feedback() const { return feedback_; }
    void set_feedback(uint8_t fb) { feedback_ = fb; }
    uint8_t get_waveform() const { return waveform_; }
    void set_waveform(uint8_t w) { waveform_ = w; }

private:
    uq8_24 phase_;
    uq8_24 phase_inc_;
    Adsr env_;
    q16_16 level_;
    uint8_t ratio_coarse_;
    int8_t ratio_fine_;
    uint8_t waveform_;
    uint8_t feedback_;
    q16_16 vel_sens_;
    q16_16 mod_index_;
};

class FmVoice {
public:
    FmVoice() : algorithm_(0), index_(Q16_ONE), fb_state_(0) {}

    void set_params(const FmVoiceParams& p) {
        for (int i = 0; i < 4; ++i) {
            ops_[i].set_params(p.ops[i]);
        }
        algorithm_ = p.algorithm;
        index_ = float_to_q16(p.index);
        const auto& algo = FM_ALGORITHMS[algorithm_];
        algo_ = &algo;
    }

    void set_sample_rate(uint32_t sr) {
        for (int i = 0; i < 4; ++i) ops_[i].set_sample_rate(sr);
    }

    void set_mod_index(float idx) {
        index_ = float_to_q16(idx);
        for (int i = 0; i < 4; ++i) ops_[i].set_mod_index(idx);
    }

    void note_on(uint8_t note, uint8_t velocity) {
        for (int i = 0; i < 4; ++i) {
            ops_[i].note_on(note, velocity);
        }
        fb_state_ = 0;
    }

    void note_off() {
        for (int i = 0; i < 4; ++i) ops_[i].note_off();
    }

    void reset() {
        for (int i = 0; i < 4; ++i) ops_[i].reset();
        fb_state_ = 0;
    }

    // Process one sample
    q16_16 process() {
        const FmAlgorithm& algo = *algo_;
        q16_16 op_out[4] = {0, 0, 0, 0};
        q16_16 mod_inputs[4] = {0, 0, 0, 0};

        // Process operators in reverse order (modulators first: 4,3,2,1)
        for (int op = 3; op >= 0; --op) {
            // Sum modulation inputs for this operator
            q16_16 mod = 0;
            uint8_t mask = algo.mod_mask[op];
            for (int src = 0; src < 4; ++src) {
                if (mask & (1 << src)) {
                    mod += op_out[src];
                }
            }
            // Add feedback for operator 4 (index 3)
            if (op == 3 && ops_[3].get_feedback() > 0) {
                // Feedback from own previous output
                q16_16 fb = q16_mul(fb_state_, float_to_q16(ops_[3].get_feedback() / 7.0f));
                mod += fb;
            }

            // Process operator
            op_out[op] = ops_[op].process(mod);
            mod_inputs[op] = mod;
        }

        // Sum carriers
        q16_16 out = 0;
        for (int i = 0; i < 4; ++i) {
            if (algo.carrier_mask & (1 << i)) {
                out += op_out[i];
            }
        }

        // Store feedback state
        fb_state_ = op_out[3];

        return out;
    }

    bool is_active() const {
        for (int i = 0; i < 4; ++i) if (ops_[i].is_active()) return true;
        return false;
    }

private:
    FmOperator ops_[4];
    const FmAlgorithm* algo_;
    uint8_t algorithm_;
    q16_16 index_;
    q16_16 fb_state_;
};

class FmEngine {
public:
    FmEngine() : voices_(), active_voices_(0) {}

    void set_sample_rate(uint32_t sr) {
        for (auto& v : voices_) v.set_sample_rate(sr);
    }

    void set_voice_params(uint8_t voice_idx, const FmVoiceParams& p) {
        if (voice_idx < FM_NUM_VOICES) {
            voices_[voice_idx].set_params(p);
        }
    }

    void set_global_index(float idx) {
        for (auto& v : voices_) v.set_mod_index(idx);
    }

    // Note on with voice stealing (oldest first)
    void note_on(uint8_t note, uint8_t velocity) {
        // Find free voice
        int free_idx = -1;
        int oldest_idx = 0;
        uint32_t oldest_time = UINT32_MAX;

        for (int i = 0; i < FM_NUM_VOICES; ++i) {
            if (!voices_[i].is_active()) {
                free_idx = i;
                break;
            }
            // Track oldest for stealing (simplified - just use first active)
            if (free_idx == -1 && oldest_idx == 0) {
                oldest_idx = i;
            }
        }

        int idx = (free_idx >= 0) ? free_idx : oldest_idx;
        voices_[idx].note_on(note, velocity);
    }

    void note_off(uint8_t note) {
        // Note off all voices playing this note
        // Simplified: note off all active voices
        for (auto& v : voices_) {
            if (v.is_active()) v.note_off();
        }
    }

    void all_notes_off() {
        for (auto& v : voices_) v.note_off();
    }

    void reset() {
        for (auto& v : voices_) v.reset();
    }

    // Process block
    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            q16_16 sum = 0;
            for (auto& v : voices_) {
                sum += v.process();
            }
            output[i] = sum;
        }
    }

    size_t active_voice_count() const {
        size_t count = 0;
        for (auto& v : voices_) if (v.is_active()) ++count;
        return count;
    }

private:
    static constexpr size_t FM_NUM_VOICES = 4;
    FmVoice voices_[FM_NUM_VOICES];
    size_t active_voices_;
};

} // namespace mdma