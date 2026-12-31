#pragma once
#ifndef __wasm__
#include "queued_take.h"

namespace seed {

// UI-only bounded selection of the original immutable RAM WAV. Coarse
// controls address exact bin boundaries; the actual draft uses precise
// signed-PCM crossing suggestions, not the min/max envelope as audio data.
class RamCutSelection {
public:
    enum class Move { StartLeft, StartRight, EndLeft, EndRight };
    static constexpr unsigned bins=Sampler::TakeEnvelope::bins;
    static constexpr unsigned width=Sampler::size/bins;
    static constexpr unsigned radius=64, edgeFade=8;

    bool open(const QueuedTakeUi& ui,TakePreview& preview) {
        const uint32_t token=ui.originalViewToken();
        if (!token) return false;
        TakePreview summary{};
        Sampler::CutPoints cuts{};
        if (ui.preview(summary)!=QueuedTakeUi::Code::View ||
            !ui.suggestOriginalCuts(cuts,0,Sampler::size,radius)) return false;
        token_=token; start_=0; end_=bins; cuts_=cuts;
        preview=summary;
        return true;
    }
    bool current(const QueuedTakeUi& ui) const {
        return token_ && token_==ui.originalViewToken();
    }
    bool move(const QueuedTakeUi& ui,Move direction) {
        if (!current(ui)) return false;
        unsigned start=start_,end=end_;
        switch(direction) {
            case Move::StartLeft: if (start) --start; break;
            case Move::StartRight: if (start+1<end) ++start; break;
            case Move::EndLeft: if (end>start+1) --end; break;
            case Move::EndRight: if (end<bins) ++end; break;
        }
        if (start==start_ && end==end_) return true;
        Sampler::CutPoints cuts{};
        if (!ui.suggestOriginalCuts(cuts,start*width,end*width,radius)) return false;
        start_=start; end_=end; cuts_=cuts;
        return true;
    }
    const Sampler::CutPoints& cuts() const { return cuts_; }
    unsigned startBin() const { return start_; }
    unsigned endBin() const { return end_; }
    bool draft(const QueuedTakeUi& ui,char (&line)[lineCapacity]) const {
        if (!current(ui) || cuts_.start.frame>=cuts_.end.frame) return false;
        const unsigned half=(cuts_.end.frame-cuts_.start.frame)/2;
        const unsigned fade=half<edgeFade ? half : edgeFade;
        std::snprintf(line,sizeof line,"sample ram crop %u %u %u",cuts_.start.frame,cuts_.end.frame,fade);
        return true;
    }
private:
    uint32_t token_=0;
    unsigned start_=0,end_=bins;
    Sampler::CutPoints cuts_{};
};
static_assert(sizeof(RamCutSelection)<=64,"Only metadata, never PCM");
} // namespace seed
#endif
