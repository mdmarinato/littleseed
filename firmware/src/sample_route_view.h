#pragma once
#ifndef __wasm__
#include "terminal.h"
#include <cstdio>

namespace seed {

// Metadata from the owner at FIFO point, not direct UI sampler access.
// This drafts existing ordinary channel patch commands only; actual edit
// requires explicit second Enter. No transport, sample load or patch here.
class SampleRouteView {
public:
    enum class Mode { Grain, Slice };
    bool open(const Terminal::SampleRoutes& snapshot) {
        if (!snapshot.valid()) return false;
        routes_=snapshot;
        selected_=0;
        for (unsigned i=0;i<mixerChannels;++i)
            if (routes_.rows[i].melodic()) { selected_=i; break; }
        valid_=true;
        return true;
    }
    bool select(unsigned channel) {
        if (!valid_ || channel<1 || channel>mixerChannels) return false;
        selected_=channel-1;return true;
    }
    void move(bool forward) {
        if (valid_) selected_=(selected_+(forward?1:mixerChannels-1))%mixerChannels;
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
private:
    Terminal::SampleRoutes routes_{};
    unsigned selected_=0;
    bool valid_=false;
};
static_assert(sizeof(SampleRouteView)<=68,"Routing metadata only");
} // namespace seed
#endif
