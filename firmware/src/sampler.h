#pragma once
#include <stdint.h>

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
    int16_t pcm_[size]{};
    unsigned written_ = size;
    bool useTake_ = false;
};

} // namespace seed
