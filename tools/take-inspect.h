#pragma once
#include "../firmware/src/sampler.h"
#include <cmath>
#include <cstdio>
#include <limits>

namespace take_inspect {

// Host presentation only. The native owner returns exact integer counters;
// floating-point display conversion happens here, outside audio rendering.
inline double decibels(double magnitude) {
    return magnitude > 0 ? 20 * std::log10(magnitude / 32768.0)
                         : -std::numeric_limits<double>::infinity();
}

inline void print(const seed::Sampler::TakeStats& stats) {
    const double rms = std::sqrt(double(stats.sumSquares) / seed::Sampler::size);
    const double dc = double(stats.sum) / seed::Sampler::size;
    std::printf("inspect: frames=%u rate=%u peak=%u peak_pct=%.2f peak_dbfs=%.3f "
                "rms=%.3f rms_dbfs=%.3f dc=%.3f sum=%ld sum_squares=%llu "
                "leading_zeros=%u trailing_zeros=%u nonzero=%u full_scale=%u first=%d last=%d\n",
                seed::Sampler::size, seed::Sampler::wavRate, stats.peak,
                100.0 * stats.peak / 32768, decibels(stats.peak), rms, decibels(rms), dc,
                static_cast<long>(stats.sum), static_cast<unsigned long long>(stats.sumSquares),
                stats.leadingZeros, stats.trailingZeros, stats.nonzero, stats.fullScale,
                int(stats.first), int(stats.last));
}
} // namespace take_inspect
