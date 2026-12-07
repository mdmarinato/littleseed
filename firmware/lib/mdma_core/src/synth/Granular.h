#pragma once

#include <cstdint>
#include <cstring>
#include <algorithm>
#include "../Fixed.h"
#include "../Tables.h"

namespace mdma {

enum class GrainSource : uint8_t {
    Mic,
    Engine,
    Bytebeat
};

struct Grain {
    uint32_t pos;           // Read position in buffer (Q16.16 for fractional)
    uint32_t pos_inc;       // Phase increment (pitch)
    uint32_t size;          // Grain size in samples
    uint32_t remaining;     // Samples left in this grain
    float pan;              // -1..1
    float amp;              // 0..1
    bool active;
    bool forward;           // Play direction

    Grain() : pos(0), pos_inc(0), size(0), remaining(0), pan(0), amp(0), active(false), forward(true) {}
};

struct GranularParams {
    GrainSource source = GrainSource::Mic;
    float grain_size_ms = 100.0f;    // 20..300
    float density = 10.0f;           // Grains per second
    float pitch = 0.0f;              // -24..24 semitones
    float pos_jitter = 0.0f;         // 0..1
    float pitch_jitter = 0.0f;       // 0..1
    float feedback = 0.0f;           // 0..0.9
    bool freeze = false;
    bool recording = false;
};

class GranularEngine {
public:
    GranularEngine() : buffer_(), write_pos_(0), buffer_size_(0),
                       params_(), next_grain_time_(0), grain_timer_(0) {}

    ~GranularEngine() {
        delete[] buffer_;
    }

    void init(size_t max_seconds = 2) {
        buffer_size_ = static_cast<size_t>(22050 * max_seconds);
        buffer_ = new q16_16[buffer_size_];
        std::fill_n(buffer_, buffer_size_, 0);
        write_pos_ = 0;
    }

    void set_sample_rate(uint32_t sr) { sample_rate_ = sr; }

    void set_params(const GranularParams& p) { params_ = p; }

    void set_source(GrainSource s) { params_.source = s; }
    void set_grain_size(float ms) { params_.grain_size_ms = clamp_float(ms, 20.0f, 300.0f); }
    void set_density(float d) { params_.density = clamp_float(d, 0.1f, 100.0f); }
    void set_pitch(float semitones) { params_.pitch = clamp_float(semitones, -24.0f, 24.0f); }
    void set_pos_jitter(float j) { params_.pos_jitter = clamp_float(j, 0.0f, 1.0f); }
    void set_pitch_jitter(float j) { params_.pitch_jitter = clamp_float(j, 0.0f, 1.0f); }
    void set_feedback(float f) { params_.feedback = clamp_float(f, 0.0f, 0.9f); }
    void set_freeze(bool f) { params_.freeze = f; }
    void set_recording(bool r) { params_.recording = r; }

    // Write input sample to buffer (for mic/engine/bytebeat input)
    void write_input(q16_16 sample) {
        if (params_.recording && !params_.freeze) {
            buffer_[write_pos_] = sample;
            write_pos_ = (write_pos_ + 1) % buffer_size_;
        }
    }

    void process_block(const q16_16* input, q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process_sample(input[i]);
        }
    }

    q16_16 process_sample(q16_16 input) {
        // Write to buffer if recording
        write_input(input);

        // Generate new grains
        grain_timer_++;
        float grain_interval = sample_rate_ / params_.density;
        if (grain_timer_ >= grain_interval && !params_.freeze) {
            grain_timer_ = 0;
            spawn_grain();
        }

        // Process active grains
        q16_16 sum = 0;
        for (auto& grain : grains_) {
            if (grain.active) {
                sum += process_grain(grain);
            }
        }

        // Apply feedback (write output back to buffer)
        if (params_.feedback > 0 && !params_.freeze) {
            q16_16 fb = q16_mul(sum, float_to_q16(params_.feedback));
            // Soft clip
            if (fb > Q16_ONE) fb = Q16_ONE;
            if (fb < -Q16_ONE) fb = -Q16_ONE;
            buffer_[write_pos_] = q16_mul(buffer_[write_pos_], float_to_q16(0.5f)) + fb;
        }

        return sum;
    }

    void clear_buffer() {
        std::fill_n(buffer_, buffer_size_, 0);
        for (auto& g : grains_) g.active = false;
    }

    size_t get_buffer_size() const { return buffer_size_; }
    size_t get_write_pos() const { return write_pos_; }

    // Get buffer for display
    void get_buffer_display(float* out, size_t n) const {
        if (n > buffer_size_) n = buffer_size_;
        size_t start = (write_pos_ + buffer_size_ - n) % buffer_size_;
        for (size_t i = 0; i < n; ++i) {
            out[i] = q16_to_float(buffer_[(start + i) % buffer_size_]);
        }
    }

private:
    static constexpr size_t MAX_GRAINS = 16;
    q16_16* buffer_;
    size_t buffer_size_;
    size_t write_pos_;
    uint32_t sample_rate_ = 22050;

    GranularParams params_;
    Grain grains_[MAX_GRAINS];
    float grain_timer_;
    float next_grain_time_;

    void spawn_grain() {
        // Find free grain slot
        for (auto& grain : grains_) {
            if (!grain.active) {
                init_grain(grain);
                return;
            }
        }
        // Steal oldest (first active)
        for (auto& grain : grains_) {
            if (grain.active) {
                init_grain(grain);
                return;
            }
        }
    }

    void init_grain(Grain& grain) {
        grain.active = true;
        grain.forward = (rand() & 1) == 0;

        // Random position in buffer (with jitter)
        float pos_frac = static_cast<float>(rand()) / RAND_MAX;
        pos_frac += (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 2.0f * params_.pos_jitter;
        pos_frac = fmaxf(0.0f, fminf(1.0f, pos_frac));
        grain.pos = static_cast<uint32_t>(pos_frac * buffer_size_) << 16;

        // Grain size
        uint32_t size_samples = static_cast<uint32_t>(params_.grain_size_ms * sample_rate_ / 1000.0f);
        grain.size = size_samples;
        grain.remaining = size_samples;

        // Pitch
        float pitch_ratio = semitones_to_ratio(params_.pitch);
        pitch_ratio *= 1.0f + (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 2.0f * params_.pitch_jitter;
        grain.pos_inc = static_cast<uint32_t>(pitch_ratio * 65536.0f);

        // Amplitude with Hann window
        grain.amp = 1.0f;
        grain.pan = (static_cast<float>(rand()) / RAND_MAX) * 2.0f - 1.0f;
    }

    q16_16 process_grain(Grain& grain) {
        if (grain.remaining == 0) {
            grain.active = false;
            return 0;
        }

        // Read with linear interpolation
        uint32_t idx = grain.pos >> 16;
        uint32_t frac = grain.pos & 0xFFFF;
        uint32_t idx_next = (idx + 1) % buffer_size_;

        q16_16 s1 = buffer_[idx];
        q16_16 s2 = buffer_[idx_next];
        q16_16 sample = s1 + q16_mul(s2 - s1, static_cast<q16_16>(frac));

        // Apply Hann window
        float window_phase = 1.0f - static_cast<float>(grain.remaining) / grain.size;
        float window = hann_lut(window_phase);
        sample = q16_mul(sample, float_to_q16(window * grain.amp));

        // Advance position
        if (grain.forward) {
            grain.pos += grain.pos_inc;
        } else {
            if (grain.pos >= grain.pos_inc) {
                grain.pos -= grain.pos_inc;
            } else {
                grain.pos = 0;
            }
        }

        grain.remaining--;
        if (grain.remaining == 0) {
            grain.active = false;
        }

        return sample;
    }
};

} // namespace mdma