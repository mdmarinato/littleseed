#include "../firmware/src/terminal.h"
#include <cassert>
#include <cstdio>
#include <ctime>
int main() {
    seed::Terminal live(22050);
    assert(live.submit("preset acid")==seed::Reply::PresetStarted);
    for (unsigned i = 0; i < 6; ++i) assert(live.submit("tempo 140") == seed::Reply::QueuedBar);
    const auto start=std::clock();
    unsigned accepted=0;
    constexpr unsigned commands = 300000;
    for (unsigned i = 0; i < commands; ++i)
        accepted += live.submit(i % 2 ? "kick1 level 35" : "kick1 level 65") == seed::Reply::Updated;
    const double micros = 1e6 * (std::clock() - start) / CLOCKS_PER_SEC / commands;
    assert(accepted == commands && live.status().bpm == 136 && live.status().queued);
    std::printf("%u/%u accepted, %.6f CPU us per command\n", accepted, commands, micros);
}
