#pragma once

#include <cstdint>
#include <cmath>
#include <cstring>
#include "../Fixed.h"

namespace mdma {

// Simple FFT for real-valued input
// Size must be power of 2
class Fft {
public:
    explicit Fft(size_t n = 4096) : n_(n), log2n_(0) {
        init(n);
    }

    ~Fft() {
        delete[] bitrev_;
        delete[] sintab_;
        delete[] costab_;
        delete[] window_;
    }

    void init(size_t n) {
        if (n == n_) return;

        delete[] bitrev_;
        delete[] sintab_;
        delete[] costab_;
        delete[] window_;

        n_ = n;
        log2n_ = 0;
        while ((1u << log2n_) < n_) ++log2n_;

        bitrev_ = new uint16_t[n_];
        sintab_ = new float[n_ / 2];
        costab_ = new float[n_ / 2];
        window_ = new float[n_];

        // Bit-reversal permutation
        for (size_t i = 0; i < n_; ++i) {
            uint16_t rev = 0;
            for (size_t j = 0; j < log2n_; ++j) {
                rev = (rev << 1) | ((i >> j) & 1);
            }
            bitrev_[i] = rev;
        }

        // Sine/cosine tables
        for (size_t i = 0; i < n_ / 2; ++i) {
            float angle = -2.0f * 3.14159265359f * i / n_;
            sintab_[i] = sinf(angle);
            costab_[i] = cosf(angle);
        }

        // Hann window
        for (size_t i = 0; i < n_; ++i) {
            window_[i] = 0.5f * (1.0f - cosf(2.0f * 3.14159265359f * i / (n_ - 1)));
        }
    }

    // In-place real FFT: input is n_ real samples, output is n_/2+1 complex bins
    // Output format: [re0, im0, re1, im1, ..., reN/2, imN/2] (im0 and imN/2 are always 0)
    void forward(const float* input, float* output) {
        // Apply window and copy to complex buffer (real/imag interleaved)
        for (size_t i = 0; i < n_; ++i) {
            output[2 * i] = input[i] * window_[i];
            output[2 * i + 1] = 0.0f;
        }

        // Bit-reversal permutation
        for (size_t i = 0; i < n_; ++i) {
            size_t j = bitrev_[i];
            if (j > i) {
                std::swap(output[2 * i], output[2 * j]);
                std::swap(output[2 * i + 1], output[2 * j + 1]);
            }
        }

        // Cooley-Tukey FFT
        for (size_t len = 2; len <= n_; len <<= 1) {
            size_t half = len >> 1;
            size_t step = n_ / len;
            for (size_t i = 0; i < n_; i += len) {
                for (size_t j = 0; j < half; ++j) {
                    size_t u = i + j;
                    size_t v = i + j + half;
                    size_t k = j * step;

                    float re_u = output[2 * u];
                    float im_u = output[2 * u + 1];
                    float re_v = output[2 * v];
                    float im_v = output[2 * v + 1];

                    float c = costab_[k];
                    float s = sintab_[k];

                    float re_t = c * re_v - s * im_v;
                    float im_t = s * re_v + c * im_v;

                    output[2 * u] = re_u + re_t;
                    output[2 * u + 1] = im_u + im_t;
                    output[2 * v] = re_u - re_t;
                    output[2 * v + 1] = im_u - im_t;
                }
            }
        }
    }

    // Get magnitude spectrum (n_/2 + 1 bins)
    void magnitude(const float* complex_in, float* mag_out) {
        size_t bins = n_ / 2 + 1;
        mag_out[0] = fabsf(complex_in[0]); // DC
        for (size_t i = 1; i < bins - 1; ++i) {
            float re = complex_in[2 * i];
            float im = complex_in[2 * i + 1];
            mag_out[i] = sqrtf(re * re + im * im);
        }
        mag_out[bins - 1] = fabsf(complex_in[2 * (bins - 1)]); // Nyquist
    }

    // Get magnitude spectrum in dB
    void magnitude_db(const float* complex_in, float* db_out, float floor_db = -96.0f) {
        size_t bins = n_ / 2 + 1;
        float re = complex_in[0];
        db_out[0] = re > 0 ? 20.0f * log10f(re) : floor_db;
        for (size_t i = 1; i < bins - 1; ++i) {
            float re = complex_in[2 * i];
            float im = complex_in[2 * i + 1];
            float mag = sqrtf(re * re + im * im);
            db_out[i] = mag > 0 ? 20.0f * log10f(mag) : floor_db;
        }
        re = complex_in[2 * (bins - 1)];
        db_out[bins - 1] = re > 0 ? 20.0f * log10f(re) : floor_db;
    }

    // Frequency of bin k
    float bin_freq(size_t k, float sample_rate) const {
        return k * sample_rate / n_;
    }

    // Bin index for frequency
    size_t freq_bin(float freq, float sample_rate) const {
        return static_cast<size_t>(freq * n_ / sample_rate);
    }

    size_t size() const { return n_; }
    size_t bins() const { return n_ / 2 + 1; }

private:
    size_t n_;
    size_t log2n_;
    uint16_t* bitrev_;
    float* sintab_;
    float* costab_;
    float* window_;
};

} // namespace mdma