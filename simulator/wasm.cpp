#include "../firmware/src/terminal.h"

namespace {
seed::Terminal terminal(48000);
char input[seed::lineCapacity];
float output[128];
unsigned snapshot[9];
}

#define EXPORTED(name) extern "C" __attribute__((export_name(#name)))

EXPORTED(seed_init) void seed_init(unsigned rate) { terminal = seed::Terminal(rate); }
EXPORTED(seed_input) char* seed_input() { return input; }

EXPORTED(seed_submit) const char* seed_submit() {
    input[seed::lineCapacity - 1] = '\0';
    return seed::message(terminal.submit(input));
}

EXPORTED(seed_render) float* seed_render() {
    for (auto& sample : output) sample = terminal.sample();
    return output;
}

EXPORTED(seed_status) unsigned* seed_status() {
    const auto s = terminal.status();
    snapshot[0] = s.bpm;
    snapshot[1] = s.bar;
    snapshot[2] = s.beat;
    snapshot[3] = s.cutoff;
    snapshot[4] = s.target;
    snapshot[5] = s.running;
    snapshot[6] = s.ramping;
    snapshot[7] = s.queued;
    snapshot[8] = s.hits;
    return snapshot;
}
