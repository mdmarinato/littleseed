#pragma once

#include <cstdint>
#include <cmath>
#include <cstring>
#include <algorithm>

namespace mdma {

// BPM detector using onset detection + autocorrelation
class BpmDetect {
public:
    BpmDetect() : sample_rate_(11025), hop_size_(110), 
                  min_bpm_(70.0f), max_bpm_(180.0f) {
        reset();
    }

    void set_sample_rate(uint32_t sr) { sample_rate_ = sr; }
    void set_hop_size(uint32_t hop) { hop_size_ = hop; }
    void set_range(float min_bpm, float max_bpm) { min_bpm_ = min_bpm; max_bpm_ = max_bpm; }

    void reset() {
        std::fill_n(onset_buffer_, MAX_WINDOW, 0.0f);
        std::fill_n(acf_buffer_, MAX_LAG, 0.0f);
        buffer_pos_ = 0;
        frame_count_ = 0;
        last_rms_ = 0.0f;
        stable_bpm_ = 0.0f;
        stable_count_ = 0;
        confidence_ = 0.0f;
    }

    // Process one hop of audio (RMS value)
    void process_rms(float rms) {
        // Onset detection: log RMS difference
        float onset = 0;
        if (last_rms_ > 0) {
            onset = logf(rms + 1e-6f) - logf(last_rms_ + 1e-6f);
            if (onset < 0) onset = 0;
        }
        last_rms_ = rms;

        // Store in circular buffer
        onset_buffer_[buffer_pos_] = onset;
        buffer_pos_ = (buffer_pos_ + 1) % MAX_WINDOW;
        frame_count_++;

        // Process autocorrelation every ~0.5s (at 11025/110 = 100 fps -> every 50 frames)
        if (frame_count_ % 50 == 0) {
            compute_autocorrelation();
        }
    }

    // Get current BPM estimate
    float get_bpm() const { return stable_bpm_; }
    float get_confidence() const { return confidence_; }
    bool is_stable() const { return stable_count_ >= 3; }

    // Tap tempo
    void tap() {
        uint32_t now = millis_approx();
        if (last_tap_ != 0) {
            uint32_t interval = now - last_tap_;
            float bpm = 60000.0f / interval;
            if (bpm >= min_bpm_ && bpm <= max_bpm_) {
                stable_bpm_ = stable_bpm_ * 0.5f + bpm * 0.5f;
                stable_count_ = 3; // Force stable
            }
        }
        last_tap_ = now;
    }

private:
    static constexpr size_t MAX_WINDOW = 1000; // ~10 seconds at 100 fps
    static constexpr size_t MAX_LAG = 800;     // Up to 180 BPM at 100 fps = 33 lag

    uint32_t sample_rate_;
    uint32_t hop_size_;
    float min_bpm_;
    float max_bpm_;

    float onset_buffer_[MAX_WINDOW];
    float acf_buffer_[MAX_LAG];
    size_t buffer_pos_;
    uint32_t frame_count_;
    float last_rms_;

    float stable_bpm_;
    uint8_t stable_count_;
    float confidence_;
    uint32_t last_tap_;

    uint32_t millis_approx() {
        // Approximate milliseconds from frame count
        return frame_count_ * hop_size_ * 1000 / sample_rate_;
    }

    void compute_autocorrelation() {
        // Compute ACF for lags corresponding to BPM range
        float min_lag_f = 60.0f * sample_rate_ / (hop_size_ * max_bpm_);
        float max_lag_f = 60.0f * sample_rate_ / (hop_size_ * min_bpm_);
        int min_lag = static_cast<int>(min_lag_f);
        int max_lag = static_cast<int>(max_lag_f);
        if (max_lag >= MAX_LAG) max_lag = MAX_LAG - 1;

        // Mean of onset buffer
        float mean = 0;
        for (size_t i = 0; i < MAX_WINDOW; ++i) mean += onset_buffer_[i];
        mean /= MAX_WINDOW;

        // Autocorrelation
        float best_acf = -1;
        int best_lag = min_lag;

        for (int lag = min_lag; lag <= max_lag; ++lag) {
            float acf = 0;
            int count = 0;
            for (size_t i = 0; i + lag < MAX_WINDOW; ++i) {
                size_t idx1 = (buffer_pos_ + MAX_WINDOW - 1 - i) % MAX_WINDOW;
                size_t idx2 = (buffer_pos_ + MAX_WINDOW - 1 - i - lag) % MAX_WINDOW;
                acf += (onset_buffer_[idx1] - mean) * (onset_buffer_[idx2] - mean);
                count++;
            }
            if (count > 0) acf /= count;
            acf_buffer_[lag] = acf;

            // Weight: prefer 120 BPM, and multiples
            float lag_bpm = 60.0f * sample_rate_ / (hop_size_ * lag);
            float weight = expf(-(lag_bpm - 120.0f) * (lag_bpm - 120.0f) / 800.0f);
            // Boost multiples
            for (int mult = 2; mult <= 4; ++mult) {
                float mult_bpm = lag_bpm * mult;
                if (mult_bpm >= min_bpm_ && mult_bpm <= max_bpm_) {
                    weight += 0.3f * expf(-(mult_bpm - 120.0f) * (mult_bpm - 120.0f) / 800.0f);
                }
            }

            float weighted = acf * weight;
            if (weighted > best_acf) {
                best_acf = weighted;
                best_lag = lag;
            }
        }

        // Parabolic interpolation for sub-sample accuracy
        if (best_lag > min_lag && best_lag < max_lag) {
            float y1 = acf_buffer_[best_lag - 1];
            float y2 = acf_buffer_[best_lag];
            float y3 = acf_buffer_[best_lag + 1];
            float denom = 2.0f * (y1 - 2.0f * y2 + y3);
            if (fabsf(denom) > 1e-6f) {
                float delta = (y1 - y3) / denom;
                float interp_lag = best_lag + delta;
                stable_bpm_ = 60.0f * sample_rate_ / (hop_size_ * interp_lag);
            } else {
                stable_bpm_ = 60.0f * sample_rate_ / (hop_size_ * best_lag);
            }
        } else {
            stable_bpm_ = 60.0f * sample_rate_ / (hop_size_ * best_lag);
        }

        // Stability check
        if (stable_count_ > 0 && fabsf(stable_bpm_ - prev_bpm_) < 1.0f) {
            stable_count_++;
        } else {
            stable_count_ = 1;
        }
        prev_bpm_ = stable_bpm_;

        // Confidence based on peak prominence
        confidence_ = best_acf > 0 ? best_acf : 0;
    }

    float prev_bpm_ = 0;
};

} // namespace mdma