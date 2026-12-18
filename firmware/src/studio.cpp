#include "studio.h"

namespace seed {
namespace {
inline float absf(float x) { return x < 0 ? -x : x; }
inline float bound(float x) { return x < -1 ? -1 : x > 1 ? 1 : x; }
inline float wave(float p) { return p < 0.5f ? p * 4 - 1 : 3 - p * 4; }
}

// Two-integrator state variable filter. The coefficient is capped for stability
// even when envelope modulation and LFO both push the cutoff above its range.
float ChannelDSP::tone(float x, unsigned rate, const uint8_t* v, float envelope) {
    if (!v[Mode]) return x;
    float f = v[Cutoff] * 0.01f + v[Env] * 0.008f * envelope;
    if (v[Target] == 1) f += mod * 0.48f;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    const float g = (105 + 37000 * f * f * f) / rate;
    const float k = 1.88f - 0.0176f * v[Resonance];
    const float b = (band + g * (x - base)) / (1 + g * (g + k));
    const float l = base + g * b;
    band = 2 * b - band;
    base = 2 * l - base;
    return v[Mode] == 1 ? l : v[Mode] == 2 ? x - k * b - l : b;
}

float ChannelDSP::equalize(float x, unsigned rate, const uint8_t* v, float kick) {
    if (v[Low] != 50 || v[Mid] != 50 || v[High] != 50) {
        low += 1300.0f / (rate + 1300) * (x - low);
        high += 19500.0f / (rate + 19500) * (x - high);
        x = 0.02f * (v[Low] * low + v[Mid] * (high - low) + v[High] * (x - high));
    }
    if (v[Comp]) {
        const float peak = absf(x);
        follower += (peak > follower ? 600.0f : 10.0f) / rate * (peak - follower);
        float over = follower - (0.65f - 0.006f * v[Comp]);
        if (over > 0) x /= 1 + over * v[Comp] * 0.075f;
    }
    if (v[Duck]) x /= 1 + kick * v[Duck] * 0.1f;
    return x;
}

float BusDSP::process(float x, unsigned rate, const uint8_t* v, float panned) {
    if (cachedRate != rate) {
        cachedRate = rate;
        phaseStep = 0.47f / rate;
        bassPole = 1100.0f / (rate + 1100);
        dampingPole = 45000.0f / (rate + 45000);
        limiterRelease = 12.0f / rate;
    }
    side = panned;
    if (v[Distort]) {
        const float y = x * (1 + 0.09f * v[Distort]);
        x += 0.01f * v[Distort] * (y / (1 + absf(y)) - x);
    }
    if (v[Chorus] || v[Flanger] || v[Verb]) {
        phase += phaseStep;
        if (phase >= 1) --phase;
        // Fit the entire room in the ring at high rates. Scaling individual
        // reflections independently can put a late echo before the first one.
        const float roomRate = rate > 66000 ? 66000.0f : float(rate);
        auto tap = [&](float ms) {
            const float d = ms * roomRate * 0.001f;
            const unsigned i = static_cast<unsigned>(d);
            if (filled <= i) return 0.0f;
            const unsigned pos = (head - i) & 4095;
            const float first = ring[pos].read();
            return first + (ring[(pos - 1) & 4095].read() - first) * (d - i);
        };
        const float a = wave(phase), b = wave(phase < 0.75f ? phase + 0.25f : phase - 0.75f);
        const float l = tap(16 + 3 * a), r = tap(19 + 4 * b);
        const float flange = tap(2.8f + 2.1f * a);
        // Two orthogonal reflection patterns share the delay memory. Roll off
        // bass in the return and damp the top end on each trip through the room.
        const float early = tap(29.7f), second = tap(37.1f), late = tap(53.3f), last = tap(61.9f);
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
