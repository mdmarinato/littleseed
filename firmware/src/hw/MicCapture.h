#pragma once

#include <cstdint>
#include <cstring>
#include "AudioIO.h"
#include "../../../lib/mdma_core/src/dsp/Fft.h"
#include "../../../lib/mdma_core/src/Event.h"

namespace mdma {

// Mic capture for DJ analysis - runs on core 0 (analysis task)
// Decimates 22050 Hz -> 11025 Hz for analysis
class MicCapture {
public:
    MicCapture() : audio_io_(nullptr), fft_(CFG_DJ_FFT_SIZE), 
                   decimate_pos_(0), decimate_sum_(0),
                   fft_pos_(0), rms_(0), new_fft_ready_(false) {
        std::fill_n(fft_input_, CFG_DJ_FFT_SIZE, 0.0f);
        std::fill_n(fft_output_, CFG_DJ_FFT_SIZE * 2, 0.0f);
        std::fill_n(magnitude_, CFG_DJ_FFT_SIZE / 2 + 1, 0.0f);
    }

    void set_audio_io(AudioIO* io) { audio_io_ = io; }

    void init() {
        std::fill_n(fft_input_, CFG_DJ_FFT_SIZE, 0.0f);
        std::fill_n(fft_output_, CFG_DJ_FFT_SIZE * 2, 0.0f);
        std::fill_n(magnitude_, CFG_DJ_FFT_SIZE / 2 + 1, 0.0f);
        fft_pos_ = 0;
        decimate_pos_ = 0;
        decimate_sum_ = 0;
        rms_ = 0;
        new_fft_ready_ = false;
    }

    // Call from analysis task at ~100 Hz (every 110 samples at 11025 Hz)
    void process() {
        if (!audio_io_ || !audio_io_->isInitialized()) return;

        // Read mic block (128 samples at 22050 Hz)
        int16_t mic_block[128];
        size_t n = audio_io_->readBlock(mic_block, 128);
        if (n == 0) return;

        // Compute RMS for BPM detection
        float sum_sq = 0;
        for (size_t i = 0; i < n; ++i) {
            float s = mic_block[i] / 32768.0f;
            sum_sq += s * s;
        }
        rms_ = sqrtf(sum_sq / n);

        // Decimate by 2: average pairs of samples -> 11025 Hz
        for (size_t i = 0; i < n; i += 2) {
            float s1 = mic_block[i] / 32768.0f;
            float s2 = (i + 1 < n) ? mic_block[i + 1] / 32768.0f : 0;
            float decimated = (s1 + s2) * 0.5f;

            // Add to FFT buffer
            fft_input_[fft_pos_] = decimated;
            fft_pos_ = (fft_pos_ + 1) % CFG_DJ_FFT_SIZE;

            // When we have a full FFT window, compute FFT
            if (fft_pos_ == 0) {
                compute_fft();
            }
        }
    }

    float get_rms() const { return rms_; }
    bool is_fft_ready() const { return new_fft_ready_; }

    // Get magnitude spectrum for chroma analysis
    // Caller must copy immediately as buffer is reused
    const float* get_magnitude() {
        new_fft_ready_ = false;
        return magnitude_;
    }

    size_t get_fft_bins() const { return CFG_DJ_FFT_SIZE / 2 + 1; }

private:
    AudioIO* audio_io_;
    Fft fft_;

    size_t decimate_pos_;
    float decimate_sum_;

    // FFT buffers
    float fft_input_[CFG_DJ_FFT_SIZE];
    float fft_output_[CFG_DJ_FFT_SIZE * 2];
    float magnitude_[CFG_DJ_FFT_SIZE / 2 + 1];
    size_t fft_pos_;

    float rms_;
    bool new_fft_ready_;

    void compute_fft() {
        fft_.forward(fft_input_, fft_output_);
        fft_.magnitude(fft_output_, magnitude_);
        new_fft_ready_ = true;
    }
};

} // namespace mdma