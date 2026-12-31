#pragma once
#include "take-inspect.h"
#include <cstdint>

namespace preview_stats {

// Host presentation of rendered signed PCM only. Accumulate exact integer
// counts/squares before computing any display values. Not a loudness meter.
struct Level {
    uint64_t sumSquares = 0;
    unsigned peak = 0, fullScale = 0;
    void add(int16_t sample) {
        const auto magnitude = unsigned(sample < 0 ? -sample : sample);
        if (magnitude > peak) peak = magnitude;
        sumSquares += uint64_t(magnitude)*magnitude;
        fullScale += magnitude >= 32767;
    }
};

struct Comparison {
    Level a, b;
    uint64_t differenceSquares = 0;
    unsigned changed = 0, differencePeak = 0;
    void add(int16_t x, int16_t y) {
        a.add(x);
        b.add(y);
        const int32_t difference = int32_t(y)-int32_t(x);
        const auto magnitude = unsigned(difference < 0 ? -difference : difference);
        changed += magnitude != 0;
        if (magnitude > differencePeak) differencePeak = magnitude;
        differenceSquares += uint64_t(magnitude)*magnitude;
    }
};

inline int16_t sample(const uint8_t* bytes) {
    const unsigned value = unsigned(bytes[0]) | (unsigned(bytes[1])<<8);
    return int16_t(value < 32768 ? int(value) : int(value)-65536);
}

inline Comparison compare(const uint8_t* a, const uint8_t* b, unsigned frames) {
    Comparison result;
    for (unsigned i=0; i<frames; ++i) result.add(sample(a+2*i), sample(b+2*i));
    return result;
}

inline void printLevel(const char* label, const Level& level, unsigned frames) {
    const double rms = std::sqrt(double(level.sumSquares)/frames);
    std::printf("ab-%s: frames=%u peak=%u peak_dbfs=%.3f rms=%.3f rms_dbfs=%.3f sum_squares=%llu full_scale=%u\n",
                label, frames, level.peak, take_inspect::decibels(level.peak), rms, take_inspect::decibels(rms),
                static_cast<unsigned long long>(level.sumSquares), level.fullScale);
}

inline void print(const Comparison& result, unsigned frames) {
    printLevel("a", result.a, frames);
    printLevel("b", result.b, frames);
    const double rms = std::sqrt(double(result.differenceSquares)/frames);
    std::printf("ab-diff: frames=%u changed=%u peak=%u rms=%.3f sum_squares=%llu rms_delta_db=",
                frames, result.changed, result.differencePeak, rms,
                static_cast<unsigned long long>(result.differenceSquares));
    // Both silent is mathematically undefined. A-only/B-only silence have
    // signed infinite RMS ratios; do not report a made-up finite gain.
    if (!result.a.sumSquares && !result.b.sumSquares) std::puts("undefined");
    else if (!result.a.sumSquares) std::puts("inf");
    else if (!result.b.sumSquares) std::puts("-inf");
    else std::printf("%.3f\n", 10.0*std::log10(double(result.b.sumSquares)/double(result.a.sumSquares)));
}

} // namespace preview_stats
