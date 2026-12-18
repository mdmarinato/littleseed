#pragma once
#include <stdint.h>

namespace seed {

constexpr unsigned audioBlockMicros = 256u * 1000000 / 22050;
constexpr unsigned audioGoalMicros = 256u * 750000 / 22050;

struct AudioStats {
    uint64_t serviceTotal = 0;
    unsigned blocks = 0, serviceMax = 0, queueUnderruns = 0, rejectedBlocks = 0;
    unsigned lateBlocks = 0, emptyBlocks = 0, overGoal = 0;
    uint64_t commandTime = 0, renderTime = 0, snapshotTime = 0, waitTime = 0;
    unsigned buckets[33]{}, peakScene = ~0u;
    // 500 us bins up to 16 ms. The overflow bin uses the actual maximum.
    unsigned p99() const {
        unsigned left = blocks - blocks / 100;
        for (unsigned i = 0; i < 32; ++i) {
            if (left <= buckets[i]) return serviceMax < (i+1)*500 ? serviceMax : (i+1)*500;
            left -= buckets[i];
        }
        return serviceMax;
    }
    unsigned mean() const { return blocks ? static_cast<unsigned>(serviceTotal / blocks) : 0; }
    bool primed = false, everPrimed = false, playing = false;

    void observeDepth(unsigned depth) {
        if (playing && depth >= 2) primed = everPrimed = true;
    }

    void record(bool active, unsigned depthBefore, unsigned depthAfter, bool accepted, unsigned micros,
                unsigned scene = ~0u, unsigned commands = 0, unsigned render = 0,
                unsigned snapshot = 0, unsigned wait = 0) {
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
        commandTime += commands;
        renderTime += render;
        snapshotTime += snapshot;
        waitTime += wait;
        ++buckets[micros >= 16000 ? 32 : micros / 500];
        if (micros > serviceMax) { serviceMax = micros; peakScene = scene; }
    }
};

} // namespace seed
