#include "../firmware/src/terminal.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <ctime>

int main(int argc, char** argv) {
    const bool steps = argc == 2 && std::strcmp(argv[1], "--steps") == 0;
    if (argc > (steps ? 2 : 1)) return 2;
    seed::Terminal live(22050);
    assert(live.submit("preset acid") == seed::Reply::PresetStarted);
    const auto original = live.mixerStatus().channels[0].stepsLow;
    const auto pending = steps ? seed::Reply::Queued : seed::Reply::QueuedBar;
    for (unsigned i = 0; i < 6; ++i)
        assert(live.submit(steps ? "kick.cutoff(10-40,1s)" : "tempo 140") == pending);
    const auto start = std::clock();
    unsigned accepted = 0;
    constexpr unsigned commands = 300000;
    for (unsigned i = 0; i < commands; ++i)
        accepted += live.submit(steps ? "kick1 step 2" : (i % 2 ? "kick1 level 35" : "kick1 level 65")) == seed::Reply::Updated;
    const double micros = 1e6 * (std::clock() - start) / CLOCKS_PER_SEC / commands;
    assert(accepted == commands && live.status().bpm == 136 && live.status().queued);
    if (steps) assert(live.mixerStatus().channels[0].stepsLow == original);
    std::printf("%u/%u accepted, %.6f CPU us per command\n", accepted, commands, micros);
}
