#pragma once
#include <stdint.h>
#include <cstring>

namespace seed {

// One cycle is 64 samples at C3. Changing the harmonic weights along the
// recording makes different vowels available without any external audio.
struct Vowel {
    static constexpr unsigned frames = 8192;
    int16_t pcm[frames]{};
    static constexpr float sine(unsigned i) {
        const float x = (int(i & 31) - 16) / 16.0f;
        const float y = (1 - x*x) * (1 - 0.225f*x*x);
        return (i & 32) ? -y : y;
    }
    constexpr Vowel() {
        for (unsigned i = 0; i < frames; ++i) {
            const float a = 0.5f + 0.5f * sine(i / 80);
            const float b = 0.5f + 0.5f * sine(i / 39);
            pcm[i] = int16_t(256 * (31*sine(i) + 38*(a*sine(3*i) + (1-a)*sine(6*i)) +
                            32*(b*sine(8*i) + (1-b)*sine(13*i)) + 18*a*sine(18*i)));
        }
    }
};
inline constexpr Vowel vowel{};

class Sampler {
public:
    static constexpr unsigned size = Vowel::frames;
    void record() { written_ = 0; useTake_ = false; }
    void builtin() { written_ = size; useTake_ = false; }
    bool recording() const { return written_ != size; }
    bool usingTake() const { return useTake_; }
    void capture(float output) {
        if (recording()) {
            pcm_[written_++] = int16_t(output * 32767);
            if (written_ == size) useTake_ = true;
        }
    }
    // Owner-task snapshot/restore for a native-rate take. The caller owns
    // the fixed-size memory and any file I/O. No new data is stored in Sampler.
    static constexpr unsigned wavRate = 22050;
    static constexpr unsigned wavSize = 44 + size * 2;
    bool writeTakeWav(uint8_t* bytes, unsigned length) const {
        if (!useTake_ || !bytes || length != wavSize) return false;
        std::memcpy(bytes, wavHeader, sizeof wavHeader);
        for (unsigned i = 0; i < size; ++i) {
            const auto sample = static_cast<uint16_t>(pcm_[i]);
            bytes[44 + 2 * i] = static_cast<uint8_t>(sample);
            bytes[45 + 2 * i] = static_cast<uint8_t>(sample >> 8);
        }
        return true;
    }
    bool readTakeWav(const uint8_t* bytes, unsigned length) {
        // Accept precisely the canonical WAV format produced by export.
        // Validate completely before changing PCM or capture state.
        if (!bytes || length != wavSize || std::memcmp(bytes, wavHeader, sizeof wavHeader)) return false;
        for (unsigned i = 0; i < size; ++i) {
            const unsigned sample = bytes[44 + 2 * i] | (static_cast<unsigned>(bytes[45 + 2 * i]) << 8);
            pcm_[i] = static_cast<int16_t>(sample < 0x8000 ? static_cast<int>(sample) :
                                                          static_cast<int>(sample) - 0x10000);
        }
        written_ = size;
        useTake_ = true;
        return true;
    }
    // Owner-task edit of the complete volatile take. No new memory or
    // playback-mode state; reversing twice restores the exact signed PCM.
    bool reverseTake() {
        if (!useTake_ || recording()) return false;
        for (unsigned i = 0; i < size / 2; ++i) {
            const auto first = pcm_[i];
            pcm_[i] = pcm_[size - 1 - i];
            pcm_[size - 1 - i] = first;
        }
        return true;
    }
    // The first head fades out while the second fades in. Restart a head
    // only at zero weight. Slice mode instead reads once to a faded end.
    float play(bool grains, unsigned position, float& cursor, float increment, unsigned rate) const {
        const int16_t* data = useTake_ ? pcm_ : vowel.pcm;
        const float speed = increment * (useTake_ ? rate / 130.81278f : 64.0f);
        auto read = [&](float index) {
            const unsigned i = unsigned(index);
            return (data[i] + (data[i + 1] - data[i]) * (index - i)) / 32768.0f;
        };
        if (!grains) {
            const float start = (size - 1024) * position / 100;
            const float index = start + cursor;
            if (index >= size - 1) return 0;
            cursor += speed;
            const float left = size - 1 - index;
            return read(index) * (left < 64 ? left / 64 : 1.0f);
        }
        constexpr unsigned window = 1024, half = window / 2;
        const float start = (size - window - 129) * position / 100;
        // Oscillator locks can switch from a one-shot mid-note.
        if (cursor >= window) cursor -= unsigned(cursor / window) * window;
        const float other = cursor < half ? cursor + half : cursor - half;
        const float weight = cursor < half ? cursor / half : 2 - cursor / half;
        const float sample = read(start + cursor) * weight + read(start + 128 + other) * (1 - weight);
        cursor += speed;
        return sample;
    }
private:
    static constexpr unsigned pcmBytes = size * 2;
    static constexpr unsigned riffBytes = 36 + pcmBytes;
    static constexpr unsigned byteRate = wavRate * 2;
    static_assert(pcmBytes < 65536 && riffBytes < 65536 && byteRate < 65536);
    inline static constexpr uint8_t wavHeader[] = {
        'R', 'I', 'F', 'F', uint8_t(riffBytes), uint8_t(riffBytes >> 8), 0, 0,
        'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
        uint8_t(wavRate), uint8_t(wavRate >> 8), 0, 0,
        uint8_t(byteRate), uint8_t(byteRate >> 8), 0, 0, 2, 0, 16, 0,
        'd', 'a', 't', 'a', uint8_t(pcmBytes), uint8_t(pcmBytes >> 8), 0, 0,
    };
    static_assert(sizeof wavHeader + pcmBytes == wavSize);
    int16_t pcm_[size]{};
    unsigned written_ = size;
    bool useTake_ = false;
};

} // namespace seed
