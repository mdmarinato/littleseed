// Offline endurance test. Target scheduling and DMA require the actual ADV.
#include "../firmware/src/terminal.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

int main() {
    using seed::Reply;
    constexpr unsigned rate = 22050;
    seed::Terminal engine(rate);
    assert(engine.submit("vol 30") == Reply::Updated);
    assert(engine.submit("clip soft") == Reply::Updated);
    assert(engine.submit("tempo 240") == Reply::Updated);
    for (unsigned id = 1; id <= 8; ++id) {
        const auto cmd = "pad" + std::to_string(id) + " pulse house2";
        assert(engine.submit(cmd.c_str()) == (id == 1 ? Reply::Started : Reply::QueuedBar));
    }
    assert(engine.submit("drone1 additive cosmic1 voices 6 space 100 bloom 100 journey 1") == Reply::DroneStarted);
    assert(engine.submit("drone2 additive cosmic2 voices 6 space 100 bloom 100 journey 1") == Reply::DroneStarted);
    assert(engine.submit("bus verb 75") == Reply::Updated);
    float peak = 0;
    unsigned clipped = 0;
    auto start = std::chrono::steady_clock::now();
    for (unsigned sec = 0; sec < 3600; ++sec) {
        float level = 0;
        for (unsigned i = 0; i < rate; ++i) {
            float v = std::abs(engine.sample());
            assert(std::isfinite(v) && v <= 1);
            clipped += v == 1;
            level = std::max(level, v);
        }
        peak = std::max(peak, level);
        assert(level > 0.001f);
        assert(engine.droneStatus().active && engine.droneStatus(true).active);
        if (sec > 0) {
            const auto mixer = engine.mixerStatus();
            for (unsigned i = 0; i < 8; ++i) assert(mixer.channels[i].trackId == i + 1);
        }
    }
    std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    std::printf("%u frames, peak %.5f, %u full-scale samples, %zu bytes per Terminal, %.2fs on host\n",
                rate * 3600, peak, clipped, sizeof engine, elapsed.count());
}
