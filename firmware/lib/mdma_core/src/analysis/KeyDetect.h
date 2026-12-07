#pragma once

#include <cstdint>
#include <cmath>
#include <cstring>
#include "Chroma.h"
#include "BpmDetect.h"
#include "../Event.h"

namespace mdma {

struct KeyEstimate {
    int key = 0;          // 0..23 (0..11 major, 12..23 minor)
    float confidence = 0; // 0..1
    bool major = true;
    uint8_t pitch_class = 0; // 0..11

    void get_name(char* buf, size_t buf_size) const {
        static const char* note_names[12] = {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        snprintf(buf, buf_size, "%s%s", note_names[pitch_class], major ? "Maj" : "Min");
    }

    void get_camelot(char* buf, size_t buf_size) const {
        static const uint8_t camelot_major[12] = {8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1};
        static const uint8_t camelot_minor[12] = {5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10};
        uint8_t num = major ? camelot_major[pitch_class] : camelot_minor[pitch_class];
        snprintf(buf, buf_size, "%d%s", num, major ? "B" : "A");
    }
};

struct BpmEstimate {
    float bpm = 120.0f;
    float confidence = 0.0f;
    bool stable = false;
};

class KeyDetect {
public:
    KeyDetect() : chroma_(), bpm_detect_(), last_key_(0), key_stable_count_(0),
                  mic_rms_(0), output_rms_(0), auto_listen_(false) {}

    void set_sample_rate(uint32_t sr) {
        chroma_.set_sample_rate(sr / 2); // Decimated
        bpm_detect_.set_sample_rate(sr / 2);
    }

    void set_hop_size(uint32_t hop) {
        chroma_.set_hop_size(hop);
        bpm_detect_.set_hop_size(hop);
    }

    void reset() {
        chroma_.reset();
        bpm_detect_.reset();
        last_key_ = 0;
        key_stable_count_ = 0;
    }

    // Process decimated mic input (11025 Hz)
    // Call with blocks of DECIMATED_HOP_SIZE samples
    void process_mic_block(const int16_t* samples, size_t n, float output_rms) {
        output_rms_ = output_rms;
        
        // Compute RMS for this block
        float sum_sq = 0;
        for (size_t i = 0; i < n; ++i) {
            float s = samples[i] / 32768.0f;
            sum_sq += s * s;
        }
        mic_rms_ = sqrtf(sum_sq / n);

        // Check for auto-listen (mic picking up own output)
        auto_listen_ = (output_rms_ > 0.01f && mic_rms_ > output_rms_ * 0.3f);

        if (!auto_listen_) {
            // Process BPM
            bpm_detect_.process_rms(mic_rms_);

            // TODO: FFT and chroma processing would go here
            // For now, this is a placeholder - the FFT would be done externally
            // and passed to chroma_.process_fft()
        }
    }

    // Process FFT magnitude for chroma (call from analysis task)
    void process_fft(const float* magnitude, size_t bins) {
        if (!auto_listen_) {
            chroma_.process_fft(magnitude, bins);
        }
    }

    // Get current estimates
    void get_estimates(KeyEstimate& key_out, BpmEstimate& bpm_out) {
        // Key
        int best_key = 0;
        float key_conf = 0;
        chroma_.correlate_keys(best_key, key_conf);

        key_out.key = best_key;
        key_out.confidence = key_conf;
        key_out.major = best_key < 12;
        key_out.pitch_class = best_key % 12;

        // Hysteresis: only change key if confidence is significantly higher
        if (key_out.key != last_key_) {
            if (key_conf > last_key_conf_ + 0.05f) {
                key_stable_count_++;
                if (key_stable_count_ >= 3) {
                    last_key_ = key_out.key;
                    last_key_conf_ = key_conf;
                    key_stable_count_ = 0;
                }
            } else {
                key_stable_count_ = 0;
                key_out.key = last_key_;
                key_out.confidence = last_key_conf_;
                key_out.major = last_key_ < 12;
                key_out.pitch_class = last_key_ % 12;
            }
        } else {
            key_stable_count_ = 0;
            last_key_conf_ = key_conf;
        }

        // BPM
        bpm_out.bpm = bpm_detect_.get_bpm();
        bpm_out.confidence = bpm_detect_.get_confidence();
        bpm_out.stable = bpm_detect_.is_stable();
    }

    void tap_tempo() { bpm_detect_.tap(); }

    float get_mic_rms() const { return mic_rms_; }
    bool is_auto_listen() const { return auto_listen_; }

    // KeyFollow: estimate key from received MIDI notes
    void midi_note_received(uint8_t note) {
        // Simple histogram-based key follow
        pitch_histogram_[note % 12] += 1.0f;
        // Decay all
        for (int i = 0; i < 12; ++i) pitch_histogram_[i] *= 0.99f;
    }

    void get_key_follow(KeyEstimate& key_out) {
        // Correlate histogram with key profiles
        float best_corr = -1;
        int best_key = 0;

        constexpr float major_profile[12] = {
            6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f
        };
        constexpr float minor_profile[12] = {
            6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f
        };

        for (int key = 0; key < 24; ++key) {
            const float* profile = (key < 12) ? major_profile : minor_profile;
            int rot = key % 12;
            float corr = 0;
            for (int i = 0; i < 12; ++i) {
                corr += pitch_histogram_[i] * profile[(i + rot) % 12];
            }
            if (corr > best_corr) {
                best_corr = corr;
                best_key = key;
            }
        }

        key_out.key = best_key;
        key_out.confidence = best_corr;
        key_out.major = best_key < 12;
        key_out.pitch_class = best_key % 12;
    }

private:
    Chroma chroma_;
    BpmDetect bpm_detect_;
    int last_key_;
    float last_key_conf_ = 0;
    uint8_t key_stable_count_;
    float mic_rms_;
    float output_rms_;
    bool auto_listen_;
    float pitch_histogram_[12] = {0};
};

} // namespace mdma