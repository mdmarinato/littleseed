#include "studio.h"

namespace seed {
namespace {
inline float absf(float x) { return x < 0 ? -x : x; }
inline float bound(float x) { return x < -1 ? -1 : x > 1 ? 1 : x; }
inline float wave(float p) { return p < 0.5f ? p * 4 - 1 : 3 - p * 4; }
}

// Two-integrator state variable filter. The coefficient is capped for stability
// even when envelope modulation and LFO both push the cutoff above its range.
SEED_HOT float ChannelDSP::tone(float x, unsigned rate, const uint8_t* v, float envelope) {
    if (!v[Mode]) return x;
    if (!x && !base && !band) return 0;
    float g, k, denominator;
    if (!v[Env] && (v[Target] != 1 || !mod)) {
        if (toneRate != rate || toneCutoff != v[Cutoff] || toneResonance != v[Resonance]) {
            toneRate = rate;
            toneCutoff = v[Cutoff];
            toneResonance = v[Resonance];
            const float f = toneCutoff * 0.01f;
            fixedG = (105 + 37000 * f * f * f) / rate;
            fixedK = 1.88f - 0.0176f * toneResonance;
            fixedDenominator = 1 + fixedG * (fixedG + fixedK);
        }
        g = fixedG;
        k = fixedK;
        denominator = fixedDenominator;
    } else {
        float f = v[Cutoff] * 0.01f + v[Env] * 0.008f * envelope;
        if (v[Target] == 1) f += mod * 0.48f;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        g = (105 + 37000 * f * f * f) / rate;
        k = 1.88f - 0.0176f * v[Resonance];
        denominator = 1 + g * (g + k);
    }
    const float b = (band + g * (x - base)) / denominator;
    const float l = base + g * b;
    band = 2 * b - band;
    base = 2 * l - base;
    // Retire only a decayed tail with no incoming signal. Preserve quiet attacks.
    if (!x && absf(band) < 1e-18f && absf(base) < 1e-18f) base = band = 0;
    return v[Mode] == 1 ? l : v[Mode] == 2 ? x - k * b - l : b;
}

SEED_HOT float ChannelDSP::equalize(float x, unsigned rate, const uint8_t* v, float kick) {
    if (eqRate != rate) {
        eqRate = rate;
        lowPole = 1300.0f / (rate + 1300);
        highPole = 19500.0f / (rate + 19500);
        attack = 600.0f / rate;
        release = 10.0f / rate;
    }
    if (v[Low] != 50 || v[Mid] != 50 || v[High] != 50) {
        low += lowPole * (x - low);
        high += highPole * (x - high);
        x = 0.02f * (v[Low] * low + v[Mid] * (high - low) + v[High] * (x - high));
    }
    if (v[Comp]) {
        const float peak = absf(x);
        follower += (peak > follower ? attack : release) * (peak - follower);
        float over = follower - (0.65f - 0.006f * v[Comp]);
        if (over > 0) x /= 1 + over * v[Comp] * 0.075f;
    }
    if (v[Duck]) x /= 1 + kick * v[Duck] * 0.1f;
    return x;
}

SEED_HOT float BusDSP::process(float x, unsigned rate, const uint8_t* v, float panned) {
    if (cachedRate != rate) {
        cachedRate = rate;
        phaseStep = 0.47f / rate;
        bassPole = 1100.0f / (rate + 1100);
        dampingPole = 45000.0f / (rate + 45000);
        limiterRelease = 12.0f / rate;
        // Preserve the order of reflections when the rate exceeds ring capacity.
        const float roomRate = rate > 66000 ? 66000.0f : float(rate);
        constexpr float times[] = {29.7f, 37.1f, 53.3f, 61.9f};
        for (unsigned i = 0; i < 4; ++i)
            reflections[i].set(times[i] * roomRate * 0.001f);
    }
    side = panned;
    if (v[Distort]) {
        const float y = x * (1 + 0.09f * v[Distort]);
        x += 0.01f * v[Distort] * (y / (1 + absf(y)) - x);
    }
    if (v[Chorus] || v[Flanger] || v[Verb]) {
        phase += phaseStep;
        if (phase >= 1) --phase;
        const auto read = [&](const Tap& tap) {
            if (filled <= tap.offset) return 0.0f;
            const unsigned pos = (head - tap.offset) & 4095;
            const float first = ring[pos].read();
            return first + (ring[(pos - 1) & 4095].read() - first) * tap.fraction;
        };
        float l = 0, r = 0, flange = 0;
        if (v[Chorus] || v[Flanger]) {
            const float roomRate = rate > 66000 ? 66000.0f : float(rate);
            auto modulated = [&](float ms) {
                Tap t;
                t.set(ms * roomRate * 0.001f);
                return read(t);
            };
            const float a = wave(phase);
            if (v[Chorus]) {
                const float b = wave(phase < 0.75f ? phase + 0.25f : phase - 0.75f);
                l = modulated(16 + 3 * a);
                r = modulated(19 + 4 * b);
            }
            if (v[Flanger]) flange = modulated(2.8f + 2.1f * a);
        }
        // Two orthogonal reflection patterns share the delay memory. Roll off
        // bass in the return and damp the top end on each trip through the room.
        const float early = read(reflections[0]), second = read(reflections[1]);
        const float late = read(reflections[2]), last = read(reflections[3]);
        const auto reflect = [this](float input, float& low, float& damped) {
            low += bassPole * (input - low);
            damped += dampingPole * (input - low - damped);
            return damped;
        };
        const float room = reflect((early + second + late - last) * 0.25f, roomLow, roomDamped);
        const float width = reflect((early - second - late - last) * 0.25f, widthLow, widthDamped);
        ring[head].write(bound(x + 0.0082f * v[Verb] * room + 0.003f * v[Flanger] * flange));
        head = (head + 1) & 4095;
        if (filled < 4096) ++filled;
        side += (l - r) * 0.003f * v[Chorus] + 0.008f * v[Verb] * width;
        x += (l + r) * 0.003f * v[Chorus] + 0.008f * v[Flanger] * flange + 0.012f * v[Verb] * room;
    } else if (filled) clearRoom();
    if (v[Limit]) {
        const float ceiling = 1 - v[Limit] * 0.005f;
        // max(abs(L), abs(R)) in mid/side space. Link the gain so a loud
        // hard-panned hit stays in its original channel.
        const float peak = absf(x) + absf(side);
        const float target = peak > ceiling ? ceiling / peak : 1;
        limiter += (target < limiter ? 1 : limiterRelease) * (target - limiter);
        side *= limiter;
        x *= limiter;
    } else limiter = 1;
    return x;
}
} // namespace seed
