#pragma once
#ifndef __wasm__
#include "terminal.h"
#include <cstdio>
#include <cstddef>
#include <cstring>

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
        valid_=true; positions_=false; stagedCount_=0;review_=0;hitsOnly_=false;undo_={};
        return true;
    }
    bool select(unsigned channel) {
        if (!valid_ || channel<1 || channel>mixerChannels) return false;
        selected_=channel-1;positions_=false;stagedCount_=0;review_=0;hitsOnly_=false;undo_={};return true;
    }
    void move(bool forward) {
        if (valid_) { selected_=(selected_+(forward?1:mixerChannels-1))%mixerChannels;positions_=false;stagedCount_=0;review_=0;hitsOnly_=false;undo_={}; }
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
        positions_=true;position_=r.width;step_=0;stagedCount_=0;review_=0;hitsOnly_=false;undo_={};
        return true;
    }
    bool positioning() const { return positions_; }
    void leavePosition() { positions_=false;stagedCount_=0;review_=0;hitsOnly_=false;undo_={}; }
    unsigned position() const { return position_; }
    bool setDraftPosition(unsigned width) {
        if (!positions_ || reviewing() || width>100)return false;
        position_=width;return true; // local edit only, Tab remains explicit
    }
    unsigned step() const { return step_; } // zero means base patch
    unsigned frame() const { return anchor(row().osc,position_); }
    bool stepBlocked() const { return row().blocked(step_); }
    // The route ACK has exact base oscillator/width, but only a combined
    // Osc/Width lock mask, not the effective values on locked steps.
    bool originalAnchorWidth(unsigned& width) const {
        const auto r=row();
        if (!valid_ || !positions_ || reviewing() || step_>r.cycle || r.blocked(step_) ||
            (r.osc!=6 && r.osc!=7))return false;
        width=r.width;return true;
    }
    void nudgePosition(bool forward) {
        if (!positions_ || reviewing()) return;
        if (forward && position_<100) ++position_;
        else if (!forward && position_) --position_;
    }
    void nudgeStep(bool forward) {
        if (!positions_ || reviewing()) return;
        const unsigned cycle=row().cycle;
        if (forward && step_<cycle) ++step_;
        else if (!forward && step_) --step_;
        recallStaged();
    }
    // The rhythm grid is already published by the real engine in MixerStatus;
    // this view never queries or changes PCM/transport or authorizes a lock.
    bool routeCurrent(const MixerStatus& latest) const {
        const auto r=row();
        const auto& c=latest.channels[selected_];
        return valid_ && r.melodic() && r.matches(c) && r.cycle==c.cycle;
    }
    bool hitsOnly() const {return hitsOnly_;}
    void toggleHitsOnly() {if (positions_ && !reviewing()) hitsOnly_=!hitsOnly_;}
    bool programmed(const MixerStatus& latest,unsigned step) const {
        if (!routeCurrent(latest) || !step || step>row().cycle || step>64) return false;
        const auto& c=latest.channels[selected_];
        return step<=32 ? bool(uint32_t(c.stepsLow)&(uint32_t(1)<<(step-1))) :
                          bool(uint32_t(c.stepsHigh)&(uint32_t(1)<<(step-33)));
    }
    unsigned freeHitCount(const MixerStatus& latest) const {
        if (!routeCurrent(latest)) return 0;
        unsigned count=0;
        for (unsigned i=1;i<=row().cycle;++i)
            if (programmed(latest,i) && !row().blocked(i)) ++count;
        return count;
    }
    // Filter affects navigation only. Base remains reachable; a rest may
    // deliberately be authored using all-step mode. Existing stage/draft
    // guards, including the authoritative owner guard, remain unchanged.
    void navigateStep(bool forward,const MixerStatus& latest) {
        if (!positions_ || reviewing()) return;
        if (!hitsOnly_) {nudgeStep(forward);return;}
        if (!routeCurrent(latest)) return;
        int candidate=int(step_);
        const int cycle=int(row().cycle);
        while (forward ? candidate<cycle : candidate>0) {
            candidate+=forward?1:-1;
            const unsigned s=unsigned(candidate);
            if (!s || (programmed(latest,s) && !row().blocked(s))) {
                step_=s;recallStaged();return;
            }
        }
    }
    unsigned stagedCount() const {return stagedCount_;}
    bool stagedHere() const {
        for (unsigned i=0;i<stagedCount_;++i) if (staged_[i].step==step_) return true;
        return false;
    }
    // Tab stages/replaces the local draft. Tab again at the same width
    // removes that pair; no owner event is sent until separate confirmation.
    bool stagePosition() {
        if (!positions_ || reviewing() || stepBlocked()) return false;
        for (unsigned i=0;i<stagedCount_;++i) if (staged_[i].step==step_) {
            if (staged_[i].width==position_) {
                undo_={UndoKind::Remove,uint8_t(i),staged_[i]};
                staged_[i]=staged_[--stagedCount_];
            } else {
                undo_={UndoKind::Replace,uint8_t(i),staged_[i]};
                staged_[i].width=uint8_t(position_);
            }
            return true;
        }
        if (stagedCount_==Terminal::SampleRoutes::mapCapacity) return false;
        const Position entry{uint8_t(step_),uint8_t(position_)};
        undo_={UndoKind::Add,uint8_t(stagedCount_),entry};
        staged_[stagedCount_++]=entry;
        return true;
    }
    bool canUndoStage() const {
        return positions_ && !reviewing() && undo_.kind!=UndoKind::None && !canRedoStage();
    }
    bool canRedoStage() const {
        return positions_ && !reviewing() && (undo_.kind==UndoKind::RedoAdd ||
               undo_.kind==UndoKind::RedoReplace || undo_.kind==UndoKind::RedoRemove);
    }
    // The same four bytes hold the next inverse. Only a successful new
    // Tab or an editor reset replaces this history. Never submit to owner.
    bool undoStage() {return canUndoStage() && reverseStage();}
    bool redoStage() {return canRedoStage() && reverseStage();}
    // Three compact rows fit in the native 240x135 display below its header.
    // Review presents the exact staged order, not an unstaged current width.
    static constexpr unsigned reviewRows=3;
    bool reviewing() const {return review_!=0;}
    bool beginReview() {
        if (!positions_ || !stagedCount_) return false;
        review_=1;return true;
    }
    void leaveReview() {review_=0;}
    unsigned reviewPage() const {return reviewing()?review_-1u:0u;}
    unsigned reviewPages() const {return (stagedCount_+reviewRows-1u)/reviewRows;}
    void moveReview(bool forward) {
        if (!reviewing()) return;
        if (forward && review_<reviewPages()) ++review_;
        else if (!forward && review_>1) --review_;
    }
    bool reviewEntry(unsigned rowIndex,unsigned& step,unsigned& width) const {
        if (!reviewing() || rowIndex>=reviewRows) return false;
        const unsigned index=reviewPage()*reviewRows+rowIndex;
        if (index>=stagedCount_) return false;
        step=staged_[index].step;width=staged_[index].width;return true;
    }
    // Select one displayed review row for editing. No owner call or
    // change to any staged pair; a subsequent Tab explicitly replaces or
    // removes the selected pair as in the ordinary position editor.
    bool editReviewEntry(unsigned rowIndex) {
        unsigned step=0,width=0;
        if (!reviewEntry(rowIndex,step,width)) return false;
        step_=step;position_=width;leaveReview();return true;
    }
    template<std::size_t N> bool draftMap(const MixerStatus& latest,char (&line)[N]) const {
        const auto r=row();
        if (!positions_ || !reviewing() || !stagedCount_ || !r.melodic() || !r.matches(latest.channels[selected_]) ||
            r.cycle!=latest.channels[selected_].cycle || (r.osc!=6 && r.osc!=7)) return false;
        for (unsigned i=0;i<stagedCount_;++i)
            if (staged_[i].step>r.cycle || r.blocked(staged_[i].step)) return false;
        // snprintf returns a signed would-have-written count, not a
        // guaranteed valid offset. Keep failed/partial drafts private.
        char draft[lineCapacity]{};
        const std::size_t capacity=N<sizeof draft?N:sizeof draft;
        const int header=std::snprintf(draft,sizeof draft,"sample routemap %u %u %u %u %u %u",
            channel(),unsigned(r.osc),unsigned(r.id),unsigned(r.instrument),unsigned(r.cycle),unsigned(r.width));
        if(header<0 || static_cast<std::size_t>(header)>=capacity) return false;
        std::size_t n=static_cast<std::size_t>(header);
        for(unsigned i=0;i<stagedCount_;++i) {
            const std::size_t remaining=capacity-n;
            const int written=std::snprintf(draft+n,remaining," %u %u",
                unsigned(staged_[i].step),unsigned(staged_[i].width));
            if(written<0 || static_cast<std::size_t>(written)>=remaining) return false;
            n+=static_cast<std::size_t>(written);
        }
        std::memcpy(line,draft,n+1);
        return true;
    }
    bool draftPosition(const MixerStatus& latest,char (&line)[lineCapacity]) const {
        const auto r=row();
        if (!positions_ || reviewing() || stagedCount_ || !r.melodic() || !r.matches(latest.channels[selected_]) ||
            r.cycle!=latest.channels[selected_].cycle || step_>r.cycle || stepBlocked()) return false;
        // The execution-time owner also verifies exact role/id/osc/step and
        // absence of conflicting step locks, even if UI snapshot is stale.
        std::snprintf(line,sizeof line,"sample routepos %u %u %u %u %u %u",channel(),step_,position_,
                      unsigned(r.osc),unsigned(r.id),unsigned(r.instrument));
        return true;
    }
private:
    bool reverseStage() {
        const unsigned i=undo_.index;
        const auto target=undo_.value;
        const auto kind=undo_.kind;
        switch (kind) {
        case UndoKind::Add:
        case UndoKind::RedoRemove:
            if (i>=stagedCount_ || staged_[i].step!=target.step ||
                staged_[i].width!=target.width) return false;
            staged_[i]=staged_[--stagedCount_];
            undo_.kind=kind==UndoKind::Add?UndoKind::RedoAdd:UndoKind::Remove;
            break;
        case UndoKind::Replace:
        case UndoKind::RedoReplace:
            if (i>=stagedCount_ || staged_[i].step!=target.step) return false;
            undo_.value=staged_[i];
            staged_[i]=target;
            undo_.kind=kind==UndoKind::Replace?UndoKind::RedoReplace:UndoKind::Replace;
            break;
        case UndoKind::Remove:
        case UndoKind::RedoAdd:
            if (i>stagedCount_ || stagedCount_==Terminal::SampleRoutes::mapCapacity) return false;
            if (i<stagedCount_) staged_[stagedCount_]=staged_[i];
            staged_[i]=target;++stagedCount_;
            undo_.kind=kind==UndoKind::Remove?UndoKind::RedoRemove:UndoKind::Add;
            break;
        default:return false;
        }
        step_=target.step;position_=target.width;
        return true;
    }
    void recallStaged() {
        for (unsigned i=0;i<stagedCount_;++i)
            if (staged_[i].step==step_) {position_=staged_[i].width;break;}
    }
    Terminal::SampleRoutes routes_{};
    struct Position {uint8_t step,width;};
    enum class UndoKind : uint8_t { None, Add, Replace, Remove, RedoAdd, RedoReplace, RedoRemove };
    struct Undo {UndoKind kind=UndoKind::None;uint8_t index=0;Position value{};};
    Position staged_[Terminal::SampleRoutes::mapCapacity]{};
    Undo undo_{};
    unsigned selected_=0,position_=0,step_=0,stagedCount_=0;
    bool valid_=false,positions_=false,hitsOnly_=false;
    uint8_t review_=0; // zero outside review; one-based page while reviewing
};
static_assert(sizeof(SampleRouteView)<=184,"Routing metadata only");
} // namespace seed
#endif
