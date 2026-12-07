#pragma once

#include <cstdint>
#include <array>
#include "../Fixed.h"
#include "../Tables.h"

namespace mdma {

enum class KsExciteType : uint8_t {
    Noise,
    Bytebeat,
    SineBurst
};

struct KsParams {
    float damping = 0.5f;      // 0..1
    float decay = 0.99f;       // 0..1
    float stretch = 1.0f;      // 0.5..2.0
    KsExciteType excite = KsExciteType::Noise;
    float excite_gain = 1.0f;
};

class KarplusVoice {
public:
    KarplusVoice() : delay_line_(), write_pos_(0), delay_len_(0),
                     frac_delay_(0), allpass_coeff_(0),
                     params_(), active_(false), phase_(0) {}

    void set_sample_rate(uint32_t sr) { sample_rate_ = sr; }

    void set_params(const KsParams& p) {
        params_ = p;
        // Update allpass coefficient for fractional delay
        // allpass_coeff = (1 - frac) / (1 + frac) approximately
        // We'll compute it per note
    }

    void note_on(uint8_t note, uint8_t velocity, float bytebeat_phase = 0) {
        // Calculate delay length for this note
        float freq = g_midi_freq[note];
        float delay_f = sample_rate_ / freq * params_.stretch;
        uint32_t delay_int = static_cast<uint32_t>(delay_f);
        frac_delay_ = delay_f - delay_int;

        if (delay_int >= KS_DELAY_MAX) delay_int = KS_DELAY_MAX - 1;
        if (delay_int < 2) delay_int = 2;

        delay_len_ = delay_int;
        write_pos_ = 0;

        // Clear delay line
        for (uint32_t i = 0; i < delay_len_; ++i) {
            delay_line_[i] = 0;
        }

        // Allpass coefficient for fractional delay interpolation
        allpass_coeff_ = (1.0f - frac_delay_) / (1.0f + frac_delay_);

        // Excitation
        float gain = params_.excite_gain * (velocity / 127.0f);
        for (uint32_t i = 0; i < delay_len_; ++i) {
            float sample = 0;
            switch (params_.excite) {
                case KsExciteType::Noise:
                    sample = (static_cast<float>(rand()) / RAND_MAX) * 2.0f - 1.0f;
                    break;
                case KsExciteType::Bytebeat:
                    // Use bytebeat phase for excitation
                    sample = sine_fast(bytebeat_phase + i * 0.01f);
                    break;
                case KsExciteType::SineBurst:
                    sample = sine_fast(i * 0.1f);
                    break;
            }
            delay_line_[i] = float_to_q16(sample * gain);
        }

        active_ = true;
    }

    void note_off() {
        active_ = false;
    }

    void set_damping(float d) { params_.damping = clamp_float(d, 0.0f, 1.0f); }
    void set_decay(float d) { params_.decay = clamp_float(d, 0.0f, 1.0f); }

    bool is_active() const { return active_; }

    // Process one sample
    q16_16 process() {
        if (!active_) return 0;

        // Read with fractional delay using allpass interpolation
        uint32_t read_pos = (write_pos_ + KS_DELAY_MAX - delay_len_) & (KS_DELAY_MAX - 1);
        uint32_t read_pos_next = (read_pos + 1) & (KS_DELAY_MAX - 1);

        q16_16 y1 = delay_line_[read_pos];
        q16_16 y2 = delay_line_[read_pos_next];

        // Allpass interpolation for fractional delay
        q16_16 frac = float_to_q16(frac_delay_);
        q16_16 interp = y1 + q16_mul(frac, y2 - y1);

        // Lowpass filter (damping) - one-pole
        static q16_16 lp_state = 0;
        q16_16 damped = lp_state + float_to_q16(params_.damping) * (interp - lp_state);
        lp_state = damped;

        // Decay
        q16_16 out = q16_mul(damped, float_to_q16(params_.decay));

        // Write back
        delay_line_[write_pos_] = out;
        write_pos_ = (write_pos_ + 1) & (KS_DELAY_MAX - 1);

        // Check for silence
        if (out == 0 && lp_state == 0) {
            active_ = false;
        }

        return out;
    }

    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process();
        }
    }

private:
    static constexpr uint32_t KS_DELAY_MAX = 512;
    q16_16 delay_line_[KS_DELAY_MAX];
    uint32_t write_pos_;
    uint32_t delay_len_;
    float frac_delay_;
    float allpass_coeff_;
    KsParams params_;
    bool active_;
    uint32_t sample_rate_ = 22050;
    uq8_24 phase_;
};

class KarplusEngine {
public:
    KarplusEngine() : voices_() {}

    void set_sample_rate(uint32_t sr) {
        for (auto& v : voices_) v.set_sample_rate(sr);
    }

    void set_voice_params(uint8_t idx, const KsParams& p) {
        if (idx < KS_NUM_VOICES) voices_[idx].set_params(p);
    }

    void note_on(uint8_t note, uint8_t velocity, float bytebeat_phase = 0) {
        // Find free voice
        int free_idx = -1;
        for (int i = 0; i < KS_NUM_VOICES; ++i) {
            if (!voices_[i].is_active()) {
                free_idx = i;
                break;
            }
        }
        if (free_idx < 0) free_idx = 0; // Steal first
        voices_[free_idx].note_on(note, velocity, bytebeat_phase);
    }

    void note_off(uint8_t note) {
        for (auto& v : voices_) v.note_off();
    }

    void all_notes_off() {
        for (auto& v : voices_) v.note_off();
    }

    void reset() {
        for (auto& v : voices_) v.note_off();
    }

    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            q16_16 sum = 0;
            for (auto& v : voices_) {
                sum += v.process();
            }
            output[i] = sum;
        }
    }

private:
    static constexpr size_t KS_NUM_VOICES = 2;
    KarplusVoice voices_[KS_NUM_VOICES];
};

} // namespace mdma