#pragma once
// Host-only set draft. The audio owner, persistent mix format, and target
// Player remain unchanged. Every admitted entry is an owned byte snapshot.
#include "../firmware/src/library.h"
#include <array>
#include <cstdio>
#include <string_view>

namespace set_rehearsal {
using Slots=std::array<seed::Session,4>;
constexpr unsigned rate=22050,maxEntries=8,maxFrames=rate*60;
enum class Result {Ok,Usage,Missing,Session,SampleSource,NoClock,Bound};
inline const char* message(Result result) {
    switch(result) {
        case Result::Ok:return "ready";
        case Result::Usage:return "usage: set plan mix1:1 studyA7:2 ... (1-8 sources, 1-4 bars each)";
        case Result::Missing:return "missing mix slot";
        case Result::Session:return "invalid session";
        case Result::SampleSource:return "saved mix has sample reference; PCM not in session";
        case Result::NoClock:return "source has no sequencer clock";
        case Result::Bound:return "set exceeds 60 seconds";
    }
    return "invalid";
}
struct Entry {
    seed::Session snapshot{};
    char source[16]{};
    unsigned bars=0,bpm=0,frames=0;
    uint32_t digest=2166136261u;
};
struct Render {
    uint32_t pcm=2166136261u;
    std::array<uint32_t,maxEntries> section{};
};
class Plan {
public:
    unsigned count() const {return count_;}
    unsigned frames() const {return frames_;}
    const Entry& entry(unsigned i) const {return entries_[i];}
    // Candidate is entirely separate, so an invalid later source cannot
    // overwrite the last successful draft or mutate the live engine/slots.
    Result prepare(std::string_view text,const Slots& slots,unsigned* failedEntry=nullptr) {
        if(failedEntry) *failedEntry=0;
        Plan candidate;
        seed::Terminal scratch(rate);
        while(true) {
            const auto start=text.find_first_not_of(" \t");
            if(start==std::string_view::npos) break;
            text.remove_prefix(start);
            const auto end=text.find_first_of(" \t");
            const auto token=text.substr(0,end);
            if(end==std::string_view::npos) text={};else text.remove_prefix(end);
            if(failedEntry) *failedEntry=candidate.count_+1; // 1-based, only used on failure
            if(candidate.count_==maxEntries) return Result::Usage;
            auto& e=candidate.entries_[candidate.count_];
            const auto colon=token.find(':');
            if(colon==std::string_view::npos || colon==0 || colon>=sizeof e.source ||
               token.size()!=colon+2 || token.back()<'1' || token.back()>'4') return Result::Usage;
            const auto source=token.substr(0,colon);
            e.bars=unsigned(token.back()-'0');
            bool mixing=false;
            if(source.size()==4 && source.substr(0,3)=="mix" && source[3]>='1' && source[3]<='4') {
                mixing=true;
                const auto& slot=slots[unsigned(source[3]-'1')];
                if(!slot.size) return Result::Missing;
                if(slot.size>seed::Session::capacity) return Result::Session;
                e.snapshot=slot;
            } else {
                unsigned scene=seed::noScene;
                for(const auto& bank:seed::collections) {
                    const std::string_view name(bank.command);
                    if(source.size()!=name.size()+2 || source.substr(0,name.size())!=name) continue;
                    char pad[]={source[name.size()],source[name.size()+1],0};
                    const char* address=pad;
                    scene=seed::address(bank,address);
                    if(*address) return Result::Usage;
                    break;
                }
                if(scene==seed::noScene) return Result::Usage;
                const auto& factory=seed::scenes[scene];
                if(factory.size>seed::Session::capacity) return Result::Session;
                e.snapshot.size=factory.size;std::memcpy(e.snapshot.bytes,factory.data,factory.size);
            }
            std::memcpy(e.source,source.data(),source.size());
            if(!e.snapshot.load(scratch)) return Result::Session;
            if(mixing && requiresSample(scratch.studio())) return Result::SampleSource;
            if(scratch.submit("play")!=seed::Reply::Resumed || !scratch.midiClockState().active) return Result::NoClock;
            e.bpm=scratch.status().bpm;
            if(!e.bpm || scratch.untilBar()!=barFrames(1,e.bpm)) return Result::NoClock;
            e.frames=barFrames(e.bars,e.bpm);
            if(e.frames>maxFrames-candidate.frames_) return Result::Bound;
            candidate.frames_+=e.frames;
            for(unsigned i=0;i<e.snapshot.size;++i) e.digest=(e.digest^e.snapshot.bytes[i])*16777619u;
            ++candidate.count_;
        }
        if(!candidate.count_) return Result::Usage;
        *this=candidate;
        if(failedEntry) *failedEntry=0;
        return Result::Ok;
    }

    // Entirely offline: no files, no queue, no audio device, no output
    // while rendering. At the exact bar edge, load the next validated byte
    // snapshot via the actual Session API, with the usual tail/voice reset.
    bool rehearse(Render& output) const {return render(output,[](int16_t){return true;});}
    // Caller may write only to preallocated memory; no I/O in this sink.
    template<class Emit>
    bool render(Render& output,Emit emit) const {
        return renderImpl<false>(output,emit,[](unsigned,unsigned){return true;},
                                 [](unsigned,seed::ble_midi::Message){return true;});
    }
    // Offline note observation only: the same block/sample path, with the
    // actual LocalNotes owner enabled and drained after every sample.
    template<class Cue,class Note>
    bool renderMidi(Render& output,Cue cue,Note note) const {
        return renderImpl<true>(output,[](int16_t){return true;},cue,note);
    }
private:
    template<bool Capture,class Emit,class Cue,class Note>
    bool renderImpl(Render& output,Emit emit,Cue cue,Note note) const {
        if(!count_) return false;
        seed::Terminal scratch(rate);
        seed::Player player;
        Render result;
        unsigned position=0;
        bool noteOk=true;
        if constexpr(Capture) if(!scratch.midiLocalNotesSet(true)) return false;
        const auto drain=[&](unsigned frame) {
            if constexpr(Capture) {
                if(noteOk) noteOk=scratch.midiLocalNotesDrain([&](seed::ble_midi::Message m) {return note(frame,m);});
            }
            return noteOk;
        };
        for(unsigned i=0;i<count_;++i) {
            const auto& e=entries_[i];
            if(!seed::Session::loadBytes(scratch,e.snapshot.bytes,e.snapshot.size)) return false;
            // Session load resets the old voices. Emit their actual note
            // releases before the new tempo marker and first trigger.
            if constexpr(Capture) if(!drain(position) || !cue(i,position)) return false;
            if(scratch.submit("play")!=seed::Reply::Resumed || !scratch.midiClockState().active ||
               scratch.status().bpm!=e.bpm || scratch.untilBar()!=barFrames(1,e.bpm)) return false;
            if(!drain(position)) return false;
            auto hash=uint32_t(2166136261u);
            const auto append=[&](int16_t sample) {
                hash=(hash^uint16_t(sample))*16777619u;
                result.pcm=(result.pcm^uint16_t(sample))*16777619u;
                return emit(sample);
            };
            unsigned left=e.frames;
            while(left>=256) {
                int16_t block[256]{};
                if constexpr(Capture) player.renderObserved(scratch,block,[&](seed::ble_midi::ClockState,unsigned pos,bool){drain(position+pos);});
                else player.render(scratch,block);
                if(!noteOk) return false;
                for(auto sample:block) if(!append(sample)) return false;
                left-=256;position+=256;
            }
            while(left) {
                --left;
                int16_t one[1]{};
                if constexpr(Capture) player.renderObserved(scratch,one,[&](seed::ble_midi::ClockState,unsigned pos,bool){drain(position+pos);});
                else player.render(scratch,one);
                if(!noteOk || !append(one[0])) return false;
                ++position;
            }
            // Same edge definition as the native Player chain: previous
            // bar's final sample rendered before next scene starts.
            if(scratch.untilBar()!=0 || scratch.status().bar!=e.bars || scratch.status().bpm!=e.bpm) return false;
            result.section[i]=hash;
        }
        if(scratch.submit("stop")!=seed::Reply::Stopped || !drain(position) || position!=frames_) return false;
        output=result;return true;
    }
    std::array<Entry,maxEntries> entries_{};
    unsigned count_=0,frames_=0;
    static unsigned barFrames(unsigned bars,unsigned bpm) {
        return (rate*240u*bars+bpm-1)/bpm;
    }
    static bool requiresSample(const seed::StudioData& data) {
        // The session format deliberately never contains volatile PCM.
        // Reject even a dormant sampler patch/lock rather than silently
        // substituting the builtin vowel for an unknown user's take.
        for(const auto& lane:data.lanes) if(lane.patch[seed::Osc]>=6) return true;
        for(unsigned i=0;i<data.count;++i)
            if(data.locks[i].param==seed::Osc && data.locks[i].value>=6) return true;
        return false;
    }
};
} // namespace set_rehearsal
