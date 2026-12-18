#pragma once
#include <stdint.h>

namespace seed {

constexpr unsigned audioBlockMicros = 256u * 1000000 / 22050;
constexpr unsigned audioGoalMicros = 256u * 750000 / 22050;

struct AudioStats {
    uint64_t serviceTotal = 0;
    unsigned blocks = 0, serviceMax = 0, queueUnderruns = 0, rejectedBlocks = 0;
    unsigned lateBlocks = 0, emptyBlocks = 0, overGoal = 0;
    unsigned mean() const { return blocks ? static_cast<unsigned>(serviceTotal / blocks) : 0; }
    bool primed = false, everPrimed = false, playing = false;

    void observeDepth(unsigned depth) {
        if (playing && depth >= 2) primed = everPrimed = true;
    }

    void record(bool active, unsigned depthBefore, unsigned depthAfter, bool accepted, unsigned micros) {
        // Keep counting starvation even if the queue cannot prime again.
        if (active && playing && (!depthBefore || !depthAfter)) ++emptyBlocks;
        if (!active || !playing) primed = false;
        playing = active;
        if (!active) return;
        if (primed && (!depthBefore || !depthAfter)) {
            ++queueUnderruns;
            primed = false;
        }
        if (!accepted) ++rejectedBlocks;
        if (micros >= audioGoalMicros) ++overGoal;
        if (micros > audioBlockMicros) ++lateBlocks;
        ++blocks;
        serviceTotal += micros;
        if (micros > serviceMax) serviceMax = micros;
    }
};

} // namespace seed
