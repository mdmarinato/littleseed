#pragma once
#include "set-rehearsal.h"
#include "smf.h"

namespace set_timing {
// One shared offline frame/tempo/tick map for cue and MIDI exports.
// Absolute frame edges are exact admitted sample positions; ticks use
// the same segment-local rounding as the single-tempo native SMF export.
struct Segment {
    unsigned startFrame=0,endFrame=0,tempoUs=0;
    uint32_t startTick=0,endTick=0;
};
struct Timeline {
    std::array<Segment,set_rehearsal::maxEntries> segments{};
    uint32_t endTick=0;
};
inline unsigned roundedMs(unsigned frames) {
    return unsigned((uint64_t(frames)*1000+set_rehearsal::rate/2)/set_rehearsal::rate);
}
inline bool derive(const set_rehearsal::Plan& plan,Timeline& output) {
    if(!plan.count() || plan.count()>set_rehearsal::maxEntries || plan.frames()>set_rehearsal::maxFrames) return false;
    Timeline map;
    unsigned frame=0;
    uint32_t tick=0;
    for(unsigned i=0;i<plan.count();++i) {
        const auto& entry=plan.entry(i);
        if(entry.bpm<40 || entry.bpm>240 || !entry.frames || entry.frames>plan.frames()-frame) return false;
        const auto us=smf::tempoUs(entry.bpm);
        const auto ticks=smf::tick(entry.frames,us,set_rehearsal::rate);
        if(!ticks || ticks>UINT32_MAX-tick) return false;
        map.segments[i]={frame,frame+entry.frames,us,tick,tick+ticks};
        frame+=entry.frames;tick+=ticks;
    }
    if(frame!=plan.frames()) return false;
    map.endTick=tick;output=map;return true;
}
} // namespace set_timing
