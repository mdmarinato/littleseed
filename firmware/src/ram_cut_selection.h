#pragma once
#ifndef __wasm__
#include "queued_take.h"

namespace seed {

// UI-only selection of immutable original RAM WAV, not virtual plan output.
// Overview 512-frame steps; detail 64-frame steps; exact single-frame
// positioning. Zoom caches signed min/max only, no PCM copy or owner event.
class RamCutSelection {
public:
    enum class Move { StartLeft, StartRight, EndLeft, EndRight };
    enum class Resolution { Overview, Detail, Exact };
    enum class Draft { Crop, Loop };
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
        token_=token; requestedStart_=0; requestedEnd_=Sampler::size; cuts_=cuts;
        resolution_=Resolution::Overview; focusStart_=true; window_={};
        preview=summary;
        return true;
    }
    bool current(const QueuedTakeUi& ui) const {
        return token_ && token_==ui.originalViewToken();
    }
    Resolution resolution() const { return resolution_; }
    unsigned step() const { return stepFor(resolution_); }
    bool focusedStart() const { return focusStart_; }
    const Sampler::Waveform& window() const { return window_; }
    // Switching resolution never jumps either displayed boundary. Subsequent
    // movement begins at the exact selected frames, not the old coarse grid.
    bool setResolution(const QueuedTakeUi& ui,Resolution resolution) {
        if (!current(ui) || !validResolution(resolution)) return false;
        if (resolution==resolution_) return true;
        Sampler::Waveform window{};
        if (!makeWindow(ui,resolution,focusStart_?cuts_.start.frame:cuts_.end.frame,window)) return false;
        requestedStart_=cuts_.start.frame; requestedEnd_=cuts_.end.frame;
        resolution_=resolution;window_=window;
        return true;
    }
    bool move(const QueuedTakeUi& ui,Move direction) {
        if (!current(ui)) return false;
        unsigned start=requestedStart_,end=requestedEnd_;
        const unsigned increment=step();
        // Do not collapse a range when switching from fine to coarse.
        const unsigned gap=end-start;
        const unsigned minimum=gap<increment ? gap : increment;
        const bool startSide=direction==Move::StartLeft || direction==Move::StartRight;
        switch(direction) {
            case Move::StartLeft: start=start>increment ? start-increment : 0; break;
            case Move::StartRight: {
                const unsigned limit=end-minimum;
                start=increment>limit-start ? limit : start+increment;
                break;
            }
            case Move::EndLeft: {
                const unsigned limit=start+minimum;
                end=increment>end-limit ? limit : end-increment;
                break;
            }
            case Move::EndRight: end+=increment>Sampler::size-end ? Sampler::size-end : increment; break;
        }
        auto cuts=cuts_;
        if (startSide && start!=requestedStart_) {
            // Keep the other *displayed* boundary unchanged even if snap
            // originally moved it off the requested grid.
            if (start>=cuts.end.frame) start=cuts.end.frame-1;
            Sampler::CutPoints suggested{};
            if (!ui.suggestOriginalCuts(suggested,start,cuts.end.frame,radiusFor(resolution_))) return false;
            cuts.start=suggested.start;
        } else if (!startSide && end!=requestedEnd_) {
            if (end<=cuts.start.frame) end=cuts.start.frame+1;
            Sampler::CutPoints suggested{};
            if (!ui.suggestOriginalCuts(suggested,cuts.start.frame,end,radiusFor(resolution_))) return false;
            cuts.end=suggested.end;
        }
        if (cuts.start.frame>=cuts.end.frame || start>=end) return false;
        Sampler::Waveform window{};
        if (!makeWindow(ui,resolution_,startSide?cuts.start.frame:cuts.end.frame,window)) return false;
        cuts.radius=radiusFor(resolution_);
        requestedStart_=start; requestedEnd_=end; cuts_=cuts; focusStart_=startSide; window_=window;
        return true;
    }
    const Sampler::CutPoints& cuts() const { return cuts_; }
    unsigned startBin() const { return requestedStart_/width; }
    unsigned endBin() const { return requestedEnd_/width; }
    bool draft(const QueuedTakeUi& ui,char (&line)[lineCapacity],Draft kind=Draft::Crop) const {
        if (!current(ui) || cuts_.start.frame>=cuts_.end.frame ||
            (kind!=Draft::Crop && kind!=Draft::Loop)) return false;
        const unsigned half=(cuts_.end.frame-cuts_.start.frame)/2;
        unsigned fade=half<edgeFade ? half : edgeFade;
        if (kind==Draft::Loop && fade==1) fade=0; // one-frame crossfade invalid
        std::snprintf(line,sizeof line,"sample ram %s %u %u %u",kind==Draft::Loop?"loop":"crop",
                      cuts_.start.frame,cuts_.end.frame,fade);
        return true;
    }
private:
    static bool validResolution(Resolution r) {
        return r==Resolution::Overview || r==Resolution::Detail || r==Resolution::Exact;
    }
    static unsigned stepFor(Resolution r) {
        return r==Resolution::Overview ? width : r==Resolution::Detail ? 64 : 1;
    }
    static unsigned radiusFor(Resolution r) {
        return r==Resolution::Overview ? radius : r==Resolution::Detail ? 8 : 0;
    }
    static bool makeWindow(const QueuedTakeUi& ui,Resolution r,unsigned focus,Sampler::Waveform& window) {
        if (r==Resolution::Overview) return true;
        const unsigned span=r==Resolution::Detail ? 1024 : 128;
        unsigned first=focus>span/2 ? focus-span/2 : 0;
        if (first>Sampler::size-span) first=Sampler::size-span;
        return ui.inspectOriginalWaveform(window,first,first+span);
    }
    uint32_t token_=0;
    unsigned requestedStart_=0,requestedEnd_=Sampler::size;
    Sampler::CutPoints cuts_{};
    Resolution resolution_=Resolution::Overview;
    bool focusStart_=true;
    Sampler::Waveform window_{};
};
static_assert(sizeof(RamCutSelection)<=224,"Only fixed metadata, never PCM");
} // namespace seed
#endif
