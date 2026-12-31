#pragma once
#ifndef __wasm__
#include "terminal.h"
#include <cstdio>

namespace seed {

// Metadata from the owner at FIFO point, not direct UI sampler access.
// Drafts only; actual owner command requires explicit submission.
class SampleRouteView {
public:
    enum class Mode { Grain, Slice };
    bool open(const Terminal::SampleRoutes& snapshot) {
        if (!snapshot.valid()) return false;
        routes_=snapshot;
        selected_=0;
        for (unsigned i=0;i<mixerChannels;++i)
            if (routes_.rows[i].melodic()) { selected_=i; break; }
        valid_=true; positions_=false;
        return true;
    }
    bool select(unsigned channel) {
        if (!valid_ || channel<1 || channel>mixerChannels) return false;
        selected_=channel-1;positions_=false;return true;
    }
    void move(bool forward) {
        if (valid_) { selected_=(selected_+(forward?1:mixerChannels-1))%mixerChannels;positions_=false; }
    }
    unsigned channel() const { return selected_+1; }
    Terminal::SampleRoutes::Row row() const { return routes_.rows[selected_]; }
    Terminal::SampleRoutes::Source source() const { return routes_.source; }
    bool draft(const MixerStatus& latest,Mode mode,char (&line)[lineCapacity]) const {
        const auto r=row();
        if (!valid_ || !r.melodic() || !r.matches(latest.channels[selected_]) ||
            (mode!=Mode::Grain && mode!=Mode::Slice)) return false;
        std::snprintf(line,sizeof line,"patch %u osc %u",channel(),mode==Mode::Grain?6u:7u);
        return true;
    }
    // Exact integer anchor formula used in Sampler::play. Grain voices also
    // address their overlapping window heads; this is anchor, not first read.
    static unsigned anchor(unsigned osc,unsigned position) {
        if ((osc!=6 && osc!=7) || position>100) return Sampler::size;
        return (Sampler::size-1024-(osc==6?129:0))*position/100;
    }
    bool beginPosition() {
        const auto r=row();
        if (!valid_ || !r.melodic() || (r.osc!=6 && r.osc!=7)) return false;
        positions_=true;position_=r.width;step_=0;
        return true;
    }
    bool positioning() const { return positions_; }
    void leavePosition() { positions_=false; }
    unsigned position() const { return position_; }
    unsigned step() const { return step_; } // zero means base patch
    unsigned frame() const { return anchor(row().osc,position_); }
    bool stepBlocked() const { return row().blocked(step_); }
    void nudgePosition(bool forward) {
        if (!positions_) return;
        if (forward && position_<100) ++position_;
        else if (!forward && position_) --position_;
    }
    void nudgeStep(bool forward) {
        if (!positions_) return;
        const unsigned cycle=row().cycle;
        if (forward && step_<cycle) ++step_;
        else if (!forward && step_) --step_;
    }
    bool draftPosition(const MixerStatus& latest,char (&line)[lineCapacity]) const {
        const auto r=row();
        if (!positions_ || !r.melodic() || !r.matches(latest.channels[selected_]) ||
            r.cycle!=latest.channels[selected_].cycle || step_>r.cycle || stepBlocked()) return false;
        // The execution-time owner also verifies exact role/id/osc/step and
        // absence of conflicting step locks, even if UI snapshot is stale.
        std::snprintf(line,sizeof line,"sample routepos %u %u %u %u %u %u",channel(),step_,position_,
                      unsigned(r.osc),unsigned(r.id),unsigned(r.instrument));
        return true;
    }
private:
    Terminal::SampleRoutes routes_{};
    unsigned selected_=0,position_=0,step_=0;
    bool valid_=false,positions_=false;
};
static_assert(sizeof(SampleRouteView)<=160,"Routing metadata only");
} // namespace seed
#endif
