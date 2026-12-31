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
// Exact decimal bounds, rejecting signs, fractions, overflow and trailing
// text. Shared by both host entry points.
inline bool frame(const char*& text, unsigned& result) {
    while (*text == ' ' || *text == '\t') ++text;
    if (*text < '0' || *text > '9') return false;
    unsigned value = 0;
    do {
        const unsigned digit = unsigned(*text++ - '0');
        if (value > (seed::Sampler::size - digit) / 10) return false;
        value = value * 10 + digit;
    } while (*text >= '0' && *text <= '9');
    result = value;
    return true;
}
inline bool range(const char* first, const char* last, unsigned& start, unsigned& end) {
    return frame(first, start) && !*first && frame(last, end) && !*last && start < end;
}
inline bool range(const char* text, unsigned& start, unsigned& end) {
    if (!frame(text, start) || (*text != ' ' && *text != '\t') || !frame(text, end)) return false;
    while (*text == ' ' || *text == '\t') ++text;
    return !*text && start < end;
}

inline bool cutRadius(const char* text, unsigned& radius) {
    if (!frame(text, radius) || radius > seed::Sampler::CutPoints::maxRadius) return false;
    while (*text == ' ' || *text == '\t') ++text;
    return !*text;
}
inline bool cutRange(const char* text, unsigned& start, unsigned& end, unsigned& radius) {
    if (!frame(text, start) || (*text != ' ' && *text != '\t') || !frame(text, end) || start >= end) return false;
    if (!*text) return true;
    if (*text != ' ' && *text != '\t') return false;
    while (*text == ' ' || *text == '\t') ++text;
    return !*text || cutRadius(text, radius);
}
inline void print(const seed::Sampler::CutPoints& points) {
    const auto emit = [](const char* label, const seed::Sampler::CutPoint& point, bool start) {
        const int retained = start ? point.after : point.before;
        std::printf("cut-%s: requested=%u frame=%u shift=%d crossing=%u before=%d after=%d retained=%d\n",
                    label, point.requested, point.frame, int(point.frame)-int(point.requested),
                    unsigned(point.crossing), int(point.before), int(point.after), retained);
    };
    std::printf("cutpoints: radius=%u start=%u end=%u\n", points.radius, points.start.frame, points.end.frame);
    emit("start", points.start, true);
    emit("end", points.end, false);
}

// Fixed-scale min/max envelope (not a sample-accurate trace). Every row has
// exact frame coordinates for crop commands. Plot is presentation only.
inline void print(const seed::Sampler::Waveform& waveform) {
    std::printf("waveform: start=%u end=%u bins=%u rate=%u\n", waveform.start, waveform.end,
                waveform.count, seed::Sampler::wavRate);
    for (unsigned i = 0; i < waveform.count; ++i) {
        const auto& bin = waveform.bins[i];
        const auto column = [](int16_t sample) { return (int(sample) + 32768 + 2048) / 4096; };
        char plot[18];
        for (int x = 0; x < 17; ++x)
            plot[x] = x >= column(bin.minimum) && x <= column(bin.maximum) ? '#' : x == 8 ? '|' : '.';
        plot[17] = 0;
        std::printf("bin: start=%u end=%u min=%d max=%d plot=%s\n",
                    waveform.boundary(i), waveform.boundary(i+1), int(bin.minimum), int(bin.maximum), plot);
    }
}
} // namespace take_inspect
