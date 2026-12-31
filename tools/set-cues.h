#pragma once
#include "set-timing.h"
#include <cstdio>

namespace set_cues {
constexpr size_t maxBytes=8192;
struct Report {
    set_rehearsal::Render render{};
    set_timing::Timeline timeline{};
};
class Json {
public:
    template<class... Args> bool append(const char* format,Args... args) {
        if(fault_) return false;
        const int count=std::snprintf(text_.data()+used_,text_.size()-used_,format,args...);
        if(count<0 || size_t(count)>=text_.size()-used_) {fault_=true;return false;}
        used_+=size_t(count);return true;
    }
    bool finish(smf::Bytes& file) const {
        if(fault_ || !used_ || used_>maxBytes) return false;
        file.assign(text_.data(),text_.data()+used_);
        return true;
    }
private:
    std::array<char,maxBytes+1> text_{};
    size_t used_=0;
    bool fault_=false;
};
inline bool safeLabel(const char (&label)[16]) {
    // The admitted plan only uses factory pad and mix-slot tokens. Refuse
    // anything beyond the same bounded ASCII alphabet, not arbitrary paths
    // or user command strings, before writing a JSON string literal.
    if(!*label) return false;
    for(unsigned i=0;i<16;++i) {
        const char c=label[i];
        if(!c) return i!=0;
        if(!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9'))) return false;
    }
    return false;
}
inline bool make(const set_rehearsal::Plan& plan,smf::Bytes& file,Report& output) {
    Report report;
    if(!set_timing::derive(plan,report.timeline) || !plan.rehearse(report.render)) return false;
    Json json;
    if(!json.append("{\n  \"schema\":\"littleseed.set-cues.v1\",\n"
                    "  \"sample_rate_hz\":%u,\n  \"midi_ppqn\":%u,\n"
                    "  \"frames\":%u,\n  \"duration_ms_rounded\":%u,\n"
                    "  \"end_tick\":%u,\n  \"pcm_hash32\":\"%08x\",\n  \"segments\":[\n",
                    set_rehearsal::rate,smf::ppqn,plan.frames(),set_timing::roundedMs(plan.frames()),
                    unsigned(report.timeline.endTick),unsigned(report.render.pcm))) return false;
    for(unsigned i=0;i<plan.count();++i) {
        const auto& entry=plan.entry(i);
        const auto& edge=report.timeline.segments[i];
        if(!safeLabel(entry.source) ||
           !json.append("    {\"index\":%u,\"source_ref\":\"%s\",\"source_hash32\":\"%08x\",\"snapshot_bytes\":%u,"
                        "\"bars\":%u,\"bpm\":%u,\"tempo_us_per_quarter\":%u,"
                        "\"start_frame\":%u,\"end_frame_exclusive\":%u,\"duration_frames\":%u,"
                        "\"start_ms_rounded\":%u,\"end_ms_rounded\":%u,\"duration_ms_rounded\":%u,"
                        "\"start_tick\":%u,\"end_tick\":%u,\"pcm_hash32\":\"%08x\"}%s\n",
                        i+1,entry.source,unsigned(entry.digest),entry.snapshot.size,entry.bars,entry.bpm,edge.tempoUs,
                        edge.startFrame,edge.endFrame,entry.frames,set_timing::roundedMs(edge.startFrame),
                        set_timing::roundedMs(edge.endFrame),set_timing::roundedMs(entry.frames),
                        unsigned(edge.startTick),unsigned(edge.endTick),unsigned(report.render.section[i]),
                        i+1<plan.count()?",":"")) return false;
    }
    if(!json.append("  ]\n}\n") || !json.finish(file)) return false;
    output=report;return true;
}
} // namespace set_cues
