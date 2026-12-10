#pragma once
#include <stdint.h>

namespace seed {

struct AudioStats {
    uint64_t serviceTotal = 0;
    unsigned blocks = 0, serviceMax = 0, queueUnderruns = 0, rejectedBlocks = 0;
    bool primed = false, everPrimed = false, playing = false;

    void observeDepth(unsigned depth) {
        if (playing && depth >= 2) primed = everPrimed = true;
    }

    void record(bool active, unsigned depthBefore, unsigned depthAfter, bool accepted, unsigned micros) {
        if (!active || !playing) primed = false;
        playing = active;
        if (!active) return;
        if (primed && (!depthBefore || !depthAfter)) {
            ++queueUnderruns;
            primed = false;
        }
        if (!accepted) ++rejectedBlocks;
        ++blocks;
        serviceTotal += micros;
        if (micros > serviceMax) serviceMax = micros;
    }
};

} // namespace seed
