#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace take_import {

// Host-only RIFF PCM input. No allocation or format conversion on the audio task.
struct Info {
    uint32_t rate = 0, frames = 0, data = 0;
    unsigned channels = 0;
};

inline unsigned le16(const uint8_t* p) { return p[0] | (unsigned(p[1]) << 8); }
inline uint32_t le32(const uint8_t* p) { return le16(p) | (uint32_t(le16(p + 2)) << 16); }
inline int signed16(const uint8_t* p) { const auto n = le16(p); return n < 32768 ? int(n) : int(n) - 65536; }
inline bool readAt(std::FILE* file, uint32_t offset, void* data, size_t n) {
    // Bound files to 512 MiB: offsets fit long on Windows and Linux.
    return !std::fseek(file, long(offset), SEEK_SET) && std::fread(data, 1, n, file) == n;
}

inline bool inspect(std::FILE* file, Info& info) {
    constexpr uint32_t maxFile = 512u * 1024 * 1024;
    uint8_t header[16];
    if (std::fseek(file, 0, SEEK_END)) return false;
    const long size = std::ftell(file);
    if (size < 12 || size > long(maxFile) || !readAt(file, 0, header, 12) ||
        std::memcmp(header, "RIFF", 4) || std::memcmp(header + 8, "WAVE", 4) ||
        le32(header + 4) != uint32_t(size - 8)) return false;
    bool format = false, data = false;
    uint32_t dataBytes = 0, pos = 12;
    unsigned chunks = 0;
    while (pos < uint32_t(size)) {
        if (++chunks > 4096 || uint32_t(size) - pos < 8 ||
            !readAt(file, pos, header, 8)) return false;
        const uint32_t n = le32(header + 4);
        const uint32_t start = pos + 8;
        if (n > uint32_t(size) - start || (n & 1u) > uint32_t(size) - start - n) return false;
        if (!std::memcmp(header, "fmt ", 4)) {
            if (format || n < 16 || !readAt(file, start, header, 16)) return false;
            info.channels = le16(header + 2);
            info.rate = le32(header + 4);
            if (le16(header) != 1 || (info.channels != 1 && info.channels != 2) ||
                info.rate < 8000 || info.rate > 192000 || le16(header + 14) != 16 ||
                le16(header + 12) != 2 * info.channels ||
                le32(header + 8) != info.rate * 2 * info.channels) return false;
            format = true;
        } else if (!std::memcmp(header, "data", 4)) {
            if (data || !n) return false;
            info.data = start;
            dataBytes = n;
            data = true;
        }
        pos = start + n + (n & 1u);
    }
    if (!format || !data || dataBytes % (2 * info.channels)) return false;
    info.frames = dataBytes / (2 * info.channels);
    return true;
}

inline double sinc(double x) {
    constexpr double pi = 3.14159265358979323846;
    return std::abs(x) < 1e-12 ? 1 : std::sin(pi * x) / (pi * x);
}

template<size_t Frames>
bool convert(std::FILE* file, uint32_t offsetMs, std::array<int16_t, Frames>& pcm, Info& info) {
    constexpr uint32_t target = 22050, half = 48;
    if (!inspect(file, info)) return false;
    const auto start64 = uint64_t(offsetMs) * info.rate / 1000;
    if (start64 >= info.frames) return false;
    const auto start = uint32_t(start64);
    const double step = double(info.rate) / target;
    const auto from = start > half ? start - half : 0;
    const auto until = uint32_t(std::min<uint64_t>(info.frames, uint64_t(start) + uint64_t(std::ceil(Frames * step)) + half + 1));
    // Only read the selected 372 ms plus filter support, not the whole file.
    const auto stride = 2 * info.channels;
    std::vector<uint8_t> bytes(size_t(until - from) * stride);
    if (!readAt(file, info.data + from * stride, bytes.data(), bytes.size())) return false;
    const auto mono = [&](uint32_t frame) {
        const auto* p = bytes.data() + size_t(frame - from) * stride;
        return info.channels == 1 ? double(signed16(p)) : (signed16(p) + signed16(p + 2)) / 2.0;
    };
    const double cutoff = 0.94 * std::min(1.0, 1.0 / step);
    for (size_t i = 0; i < Frames; ++i) {
        const double position = start + i * step;
        if (position >= info.frames) {
            pcm[i] = 0;
            continue;
        }
        double value = 0;
        if (info.rate == target) value = mono(start + uint32_t(i));
        else {
            const auto center = int64_t(position);
            double weight = 0;
            for (int64_t f = std::max<int64_t>(from, center - half + 1);
                 f < std::min<int64_t>(until, center + half + 1); ++f) {
                const double distance = f - position;
                if (std::abs(distance) >= half) continue;
                const double w = cutoff * sinc(distance * cutoff) * sinc(distance / half);
                value += w * mono(uint32_t(f));
                weight += w;
            }
            if (std::abs(weight) > 1e-9) value /= weight;
        }
        pcm[i] = int16_t(std::clamp(std::lround(value), -32768L, 32767L));
    }
    return true;
}

} // namespace take_import
