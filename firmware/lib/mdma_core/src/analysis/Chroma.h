#pragma once

#include <cstdint>
#include <cmath>
#include <cstring>

namespace mdma {

// Chroma vector (12 pitch classes) with exponential decay
class Chroma {
public:
    Chroma() : decay_tau_(8.0f), sample_rate_(11025), hop_size_(110) {
        reset();
    }

    void set_sample_rate(uint32_t sr) { sample_rate_ = sr; }
    void set_hop_size(uint32_t hop) { hop_size_ = hop; }
    void set_decay_tau(float tau) { decay_tau_ = tau; }

    void reset() {
        std::fill_n(chroma_, 12, 0.0f);
        frame_count_ = 0;
    }

    // Process FFT magnitude spectrum (bins 0..N/2)
    // Assumes FFT size 4096 at 11025 Hz -> 2.7 Hz/bin
    // Maps bins 65 Hz..2000 Hz to chroma
    void process_fft(const float* magnitude, size_t fft_bins) {
        // Frequency range: 65 Hz (C2) to 2000 Hz (B6)
        float bin_freq = static_cast<float>(sample_rate_) / (fft_bins * 2);
        int start_bin = static_cast<int>(65.0f / bin_freq);
        int end_bin = static_cast<int>(2000.0f / bin_freq);
        if (end_bin >= static_cast<int>(fft_bins)) end_bin = fft_bins - 1;

        // Decay existing chroma
        float decay = expf(-static_cast<float>(hop_size_) / (sample_rate_ * decay_tau_));
        for (int i = 0; i < 12; ++i) {
            chroma_[i] *= decay;
        }

        // Accumulate energy into pitch classes
        for (int bin = start_bin; bin <= end_bin; ++bin) {
            float mag = magnitude[bin];
            if (mag <= 0) continue;

            float freq = bin * bin_freq;
            // Convert to MIDI note number
            float midi = 69.0f + 12.0f * log2f(freq / 440.0f);
            int pc = static_cast<int>(roundf(midi)) % 12;
            if (pc < 0) pc += 12;

            chroma_[pc] += mag;
        }

        frame_count_++;
    }

    // Get chroma vector (normalized)
    void get_chroma(float* out) const {
        float sum = 0;
        for (int i = 0; i < 12; ++i) sum += chroma_[i];
        if (sum > 0) {
            for (int i = 0; i < 12; ++i) out[i] = chroma_[i] / sum;
        } else {
            for (int i = 0; i < 12; ++i) out[i] = 0;
        }
    }

    // Correlate with key profiles
    // Returns best key index (0..23) and confidence (0..1)
    // 0..11 = Major keys (C, C#, D, ...), 12..23 = Minor keys
    void correlate_keys(int& best_key, float& confidence) const {
        float chroma_norm[12];
        get_chroma(chroma_norm);

        // Krumhansl-Kessler profiles
        constexpr float major_profile[12] = {
            6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f
        };
        constexpr float minor_profile[12] = {
            6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f
        };

        float best_corr = -1;
        int best_idx = 0;

        for (int key = 0; key < 24; ++key) {
            const float* profile = (key < 12) ? major_profile : minor_profile;
            int rot = key % 12;

            float corr = 0;
            for (int i = 0; i < 12; ++i) {
                corr += chroma_norm[i] * profile[(i + rot) % 12];
            }

            if (corr > best_corr) {
                best_corr = corr;
                best_idx = key;
            }
        }

        best_key = best_idx;
        confidence = best_corr; // 0..1 roughly
    }

    // Get key name string
    static void key_to_string(int key, char* buf, size_t buf_size) {
        static const char* note_names[12] = {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        int pc = key % 12;
        bool major = key < 12;
        snprintf(buf, buf_size, "%s%s", note_names[pc], major ? "Maj" : "Min");
    }

    // Get Camelot notation
    static void key_to_camelot(int key, char* buf, size_t buf_size) {
        static const uint8_t camelot_major[12] = {8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1};
        static const uint8_t camelot_minor[12] = {5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10};
        int pc = key % 12;
        bool major = key < 12;
        uint8_t num = major ? camelot_major[pc] : camelot_minor[pc];
        snprintf(buf, buf_size, "%d%s", num, major ? "B" : "A");
    }

private:
    float chroma_[12];
    float decay_tau_;
    uint32_t sample_rate_;
    uint32_t hop_size_;
    uint32_t frame_count_;
};

} // namespace mdma