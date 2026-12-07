#pragma once

#include <cstdint>
#include "../Fixed.h"

namespace mdma {

// DC blocking filter (highpass at ~10 Hz)
class DcBlock {
public:
    DcBlock() : x1_(0), y1_(0), coeff_(float_to_q16(0.995f)) {}

    void set_sample_rate(uint32_t sr) {
        // fc = 10 Hz, coeff = exp(-2*pi*fc/sr)
        float fc = 10.0f;
        coeff_ = float_to_q16(expf(-2.0f * 3.14159265359f * fc / sr));
    }

    void reset() { x1_ = 0; y1_ = 0; }

    // y[n] = x[n] - x[n-1] + coeff * y[n-1]
    q16_16 process(q16_16 input) {
        q16_16 y = input - x1_ + q16_mul(coeff_, y1_);
        x1_ = input;
        y1_ = y;
        return y;
    }

    void process_block(const q16_16* input, q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process(input[i]);
        }
    }

    void process_block_inplace(q16_16* data, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            data[i] = process(data[i]);
        }
    }

private:
    q16_16 x1_;
    q16_16 y1_;
    q16_16 coeff_;
};

} // namespace mdma