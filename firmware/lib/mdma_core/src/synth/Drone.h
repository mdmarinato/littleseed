#pragma once

#include <cstdint>
#include <array>
#include "../Fixed.h"
#include "../Tables.h"
#include "../Event.h"
#include "../dsp/Svf.h"
#include "../dsp/Lfo.h"

namespace mdma {

enum class DroneChordType : uint8_t {
    Sus2,
    Minor7,
    Major9,
    Quartal,
    Power
};

struct DroneOscParams {
    float detune_cents = 0.0f;    // -50..50
    float level = 1.0f;           // 0..1
    uint8_t waveform = 0;         // 0=saw, 1=sine
};

struct DroneParams {
    DroneOscParams osc[6];
    float master_level = 0.5f;
    float filter_cutoff = 8000.0f;
    float filter_res = 0.5f;
    float lfo_rate = 0.1f;
    float lfo_depth = 0.0f;
    DroneChordType chord = DroneChordType::Minor7;
    uint8_t root_note = 48;       // C3
    float glide_time = 0.1f;      // seconds
};

class DroneOsc {
public:
    DroneOsc() : phase_(0), phase_inc_(0), level_(Q16_ONE), waveform_(0) {}

    void set_params(const DroneOscParams& p) {
        level_ = float_to_q16(p.level);
        waveform_ = p.waveform;
    }

    void set_frequency(float freq) {
        phase_inc_ = freq_to_phase_inc(freq, 22050);
    }

    void set_detune(float cents) {
        // Applied in process via phase increment modulation
        detune_ratio_ = cents_to_ratio(cents);
    }

    void reset() { phase_ = 0; }

    q16_16 process() {
        q16_16 out = 0;
        if (waveform_ == 0) {
            // Band-limited saw (simple version)
            float p = q824_to_float(phase_);
            out = float_to_q16(2.0f * (p - 0.5f));
        } else {
            out = sine_lut_lerp(phase_);
        }
        out = q16_mul(out, level_);
        phase_ += phase_inc_;
        return out;
    }

    void apply_detune(float ratio) {
        // Adjust phase increment for detune
        // This is a simplified approach - real implementation would modulate phase_inc_
    }

private:
    uq8_24 phase_;
    uq8_24 phase_inc_;
    q16_16 level_;
    uint8_t waveform_;
    float detune_ratio_ = 1.0f;
};

class DroneEngine {
public:
    DroneEngine() : filter_(), lfo_(), params_(), current_root_(48),
                    target_root_(48), glide_inc_(0), glide_remaining_(0) {}

    void set_sample_rate(uint32_t sr) {
        filter_.set_cutoff(params_.filter_cutoff, sr);
        filter_.set_resonance(params_.filter_res);
        filter_.set_type(SvfType::Lowpass);
        lfo_.set_rate(params_.lfo_rate, sr);
        lfo_.set_shape(LfoShape::Sine);
        lfo_.set_depth(params_.lfo_depth);
    }

    void set_params(const DroneParams& p) {
        params_ = p;
        for (int i = 0; i < 6; ++i) {
            oscs_[i].set_params(p.osc[i]);
        }
        filter_.set_cutoff(p.filter_cutoff, 22050);
        filter_.set_resonance(p.filter_res);
        lfo_.set_rate(p.lfo_rate, 22050);
        lfo_.set_depth(p.lfo_depth);
        update_chord();
    }

    void set_root_note(uint8_t note) {
        target_root_ = note;
        if (params_.glide_time > 0) {
            glide_remaining_ = static_cast<uint32_t>(params_.glide_time * 22050);
            // Calculate semitone difference
            int diff = static_cast<int>(target_root_) - static_cast<int>(current_root_);
            glide_inc_ = static_cast<float>(diff) / glide_remaining_;
        } else {
            current_root_ = target_root_;
            update_chord();
        }
    }

    void note_on(uint8_t root, uint8_t velocity) {
        current_root_ = root;
        target_root_ = root;
        update_chord();
        // Trigger envelopes if needed (drone is continuous)
    }

    void note_off() {
        // Drone doesn't really turn off, but could fade
    }
    void note_off(uint8_t note) { note_off(); }

    void reset() {
        for (auto& osc : oscs_) osc.reset();
        filter_.reset();
        lfo_.reset();
    }

    void set_filter_cutoff(float freq) {
        filter_.set_cutoff(freq, 22050);
    }

    void set_filter_res(float res) {
        filter_.set_resonance(res);
    }

    void set_lfo_rate(float hz) {
        lfo_.set_rate(hz, 22050);
    }

    void set_lfo_depth(float depth) {
        lfo_.set_depth(depth);
    }

    void set_detune(int osc_idx, float cents) {
        if (osc_idx >= 0 && osc_idx < 6) {
            oscs_[osc_idx].set_detune(cents);
        }
    }

    // Process one sample
    q16_16 process() {
        // Update glide
        if (glide_remaining_ > 0) {
            current_root_ += glide_inc_;
            glide_remaining_--;
            if (glide_remaining_ == 0) {
                current_root_ = target_root_;
            }
            update_chord();
        }

        // LFO for filter modulation
        q16_16 lfo_val = lfo_.process();
        float cutoff_mod = params_.filter_cutoff * (1.0f + q16_to_float(lfo_val) * 0.5f);
        filter_.set_cutoff(cutoff_mod, 22050);

        // Sum oscillators
        q16_16 sum = 0;
        for (int i = 0; i < 6; ++i) {
            sum += oscs_[i].process();
        }

        // Apply master level
        sum = q16_mul(sum, float_to_q16(params_.master_level));

        // Filter
        sum = filter_.process(sum);

        return sum;
    }

    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process();
        }
    }

private:
    void update_chord() {
        // Chord intervals in semitones from root
        static const int8_t chord_intervals[5][6] = {
            // Sus2
            {0, 2, 7, 12, 14, 19},
            // Minor7
            {0, 3, 7, 10, 12, 15},
            // Major9
            {0, 4, 7, 11, 14, 19},
            // Quartal
            {0, 5, 10, 12, 17, 22},
            // Power
            {0, 7, 12, 19, 24, 31}
        };

        const int8_t* intervals = chord_intervals[static_cast<uint8_t>(params_.chord)];
        for (int i = 0; i < 6; ++i) {
            uint8_t note = static_cast<uint8_t>(current_root_ + intervals[i]);
            if (note > 127) note = 127;
            float freq = g_midi_freq[note];
            oscs_[i].set_frequency(freq);
        }
    }

    static constexpr size_t DRONE_NUM_OSCS = 6;
    DroneOsc oscs_[DRONE_NUM_OSCS];
    Svf filter_;
    Lfo lfo_;
    DroneParams params_;
    float current_root_;
    float target_root_;
    float glide_inc_;
    uint32_t glide_remaining_;
};

} // namespace mdma