#include "key_analysis.h"
#include "pitch.h"

namespace seed {
namespace {
constexpr float tau = 6.283185307f;

float cosine(float x) {
    const float square = x * x;
    return 1 - square * (0.5f - square * (0.041666667f - square * (0.001388889f -
           square * (0.000024802f - square * 0.000000276f))));
}

constexpr unsigned majorDegrees[] = {0, 2, 4, 5, 7, 9, 11};
constexpr unsigned minorDegrees[] = {0, 2, 3, 5, 7, 8, 10};

} // namespace

void KeyAnalysis::start() {
    stride_ = (rate_ + 4095) / 4096;
    decimated_ = silentWindows_ = windows_ = 0;
    candidateTonic_ = 12;
    candidateMode_ = Uncertain;
    consistent_ = 0;
    for (auto& source : sources_) source = Source{};
    for (unsigned i = 0; i < bins; ++i) {
        const float angle = tau * midiFrequency(firstNote + i) * stride_ / rate_;
        coefficients_[i] = 2 * cosine(angle);
    }
    for (auto& pitch : chroma_) pitch = 0;
    for (auto& note : noteHistory_) note = 0;
    state_ = {1, 128, 12, Uncertain, 0};
    resetWindow();
}

void KeyAnalysis::freeze() { state_.listening = 0; }

void KeyAnalysis::resetWindow() {
    cosine_ = 1;
    sine_ = 0;
    frames_ = 0;
    for (auto& source : sources_) {
        source.energy = 0;
        for (unsigned i = 0; i < bins; ++i) source.previous[i] = source.before[i] = 0;
    }
}

void KeyAnalysis::add(float bass, float lead, float pad) {
    if (!state_.listening) return;
    const float weight = 6250.0f / (rate_ + 6250.0f);
    const float audio[] = {bass, lead, pad};
    for (unsigned channel = 0; channel < 3; ++channel) {
        auto& source = sources_[channel];
        source.low += weight * (audio[channel] - source.low);
        source.low2 += weight * (source.low - source.low2);
        source.sum += source.low2;
    }
    if (++decimated_ < stride_) return;
    const float hann = (0.5f - 0.5f * cosine_) / stride_;
    decimated_ = 0;
    // Rotate the Hann window phase without a trigonometric call per sample.
    constexpr float angle = tau / (window - 1);
    constexpr float sinStep = angle * (1 - angle * angle / 6);
    constexpr float cosStep = 1 - angle * angle / 2;
    const float nextCosine = cosine_ * cosStep - sine_ * sinStep;
    sine_ = sine_ * cosStep + cosine_ * sinStep;
    cosine_ = nextCosine;
    for (auto& source : sources_) {
        const float sample = source.sum * hann;
        source.sum = 0;
        if (!sample && !source.energy) continue;
        source.energy += sample * sample;
        for (unsigned i = 0; i < bins; ++i) {
            const float next = sample + coefficients_[i] * source.previous[i] - source.before[i];
            source.before[i] = source.previous[i];
            source.previous[i] = next;
        }
    }
    if (++frames_ == window) {
        estimate();
        resetWindow();
    }
}

void KeyAnalysis::estimate() {
    float notes[12]{};
    float dominant = 0, sum = 0;
    unsigned note = 128;
    for (unsigned channel = 0; channel < 3; ++channel) {
        const auto& source = sources_[channel];
        if (source.energy < 0.00003f) continue;
        float power[bins]{};
        float highest = 0;
        for (unsigned i = 0; i < bins; ++i) {
            const float previous = source.previous[i], before = source.before[i];
            power[i] = previous * previous + before * before - coefficients_[i] * previous * before;
            if (power[i] > highest) highest = power[i];
        }
        float peaks[12]{}, totalPeaks = 0, strongest = 0;
        unsigned strongestNote = 128;
        for (unsigned i = 0; i < bins; ++i) {
            if (power[i] <= highest * 0.045f || (i && power[i - 1] > power[i]) ||
                (i + 1 < bins && power[i + 1] > power[i])) continue;
            // Discount common harmonics when a strong lower partial supports them.
            constexpr unsigned harmonics[] = {12, 19, 24, 28};
            float contribution = power[i];
            for (unsigned offset : harmonics) {
                if (i >= offset && power[i - offset] > power[i] * 2) {
                    contribution *= 0.16f;
                    break;
                }
            }
            const unsigned midi = firstNote + i;
            if (contribution > strongest) {
                strongest = contribution;
                strongestNote = midi;
            }
            peaks[midi % 12] += contribution;
            totalPeaks += contribution;
        }
        if (!totalPeaks) continue;
        if (strongest > dominant) {
            dominant = strongest;
            note = strongestNote;
        }
        // A Little Seed bass voice is monophonic. Keep its fundamental so its
        // oscillator harmonics cannot manufacture an apparent chord.
        if (!channel) notes[strongestNote % 12] += 1;
        else for (unsigned pitch = 0; pitch < 12; ++pitch) notes[pitch] += peaks[pitch] / totalPeaks;
        ++sum;
    }
    if (!sum) {
        if (++silentWindows_ >= 3) {
            windows_ = consistent_ = 0;
            candidateTonic_ = 12;
            candidateMode_ = Uncertain;
            state_ = {1, 128, 12, Uncertain, 0};
            for (auto& pitch : chroma_) pitch = 0;
            for (auto& pitch : noteHistory_) pitch = 0;
        }
        return;
    }
    silentWindows_ = 0;
    ++windows_;
    unsigned stableNote = 0;
    for (unsigned i = 0; i < bins; ++i) {
        noteHistory_[i] *= 0.76f;
        if (firstNote + i == note) noteHistory_[i] += 0.24f;
        if (noteHistory_[i] > noteHistory_[stableNote]) stableNote = i;
    }
    state_.note = firstNote + stableNote;
    float total = 0;
    for (unsigned i = 0; i < 12; ++i) {
        chroma_[i] = 0.77f * chroma_[i] + 0.23f * notes[i] / sum;
        total += chroma_[i];
    }

    unsigned strong = 0;
    for (float pitch : chroma_) if (pitch > total * 0.065f) ++strong;
    unsigned bestTonic = 12, bestMode = Uncertain;
    float best = 0, second = 0;
    if (strong >= 3) {
        for (unsigned root = 0; root < 12; ++root) {
            for (unsigned mode = KeyMajor; mode <= KeyMinor; ++mode) {
                const auto& degrees = mode == KeyMajor ? majorDegrees : minorDegrees;
                float inScale = 0;
                for (unsigned degree : degrees) inScale += chroma_[(root + degree) % 12];
                const float tonic = chroma_[root], third = chroma_[(root + degrees[2]) % 12];
                const float fifth = chroma_[(root + 7) % 12];
                if (tonic < total * 0.09f || third < total * 0.06f || fifth < total * 0.055f ||
                    inScale < total * 0.74f) continue;
                const float score = (0.50f * inScale + 0.26f * tonic + 0.13f * third + 0.11f * fifth) / total;
                if (score > best) {
                    second = best;
                    best = score;
                    bestTonic = root;
                    bestMode = mode;
                } else if (score > second) second = score;
            }
        }
    }
    const float margin = best - second;
    if (margin < 0.025f) {
        bestTonic = 12;
        bestMode = Uncertain;
    }
    if (bestTonic != candidateTonic_ || bestMode != candidateMode_) {
        candidateTonic_ = bestTonic;
        candidateMode_ = bestMode;
        consistent_ = 0;
    }
    ++consistent_;
    state_.tonic = consistent_ >= 2 ? bestTonic : 12;
    state_.mode = consistent_ >= 2 ? bestMode : static_cast<unsigned>(Uncertain);
    const float evidence = strong < 6 ? strong / 6.0f : 1;
    const float strength = margin * 225 * evidence;
    state_.confidence = state_.mode == Uncertain ? 0 : strength > 100 ? 100 : static_cast<unsigned>(strength + 0.5f);
}

} // namespace seed
