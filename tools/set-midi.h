#pragma once
#include "set-rehearsal.h"
#include "smf.h"

namespace set_midi {
struct Event {unsigned frame;seed::ble_midi::Message message;};
struct Cue {unsigned frame=0,offset=0;};
struct Section {uint32_t startTick=0,endTick=0;unsigned notes=0;};
struct Report {
    set_rehearsal::Render render{};
    std::array<Section,set_rehearsal::maxEntries> sections{};
    unsigned notes=0;
    uint32_t endTick=0;
};
// Preallocated bounded note trace while rendering; the SMF writer runs only
// after the actual engine has completed and stopped every segment.
inline bool make(const set_rehearsal::Plan& plan,smf::Bytes& file,Report& output) {
    if(!plan.count()) return false;
    std::vector<Event> events;events.reserve(smf::maxNotes);
    std::array<Cue,set_rehearsal::maxEntries> cues{};
    unsigned count=0;
    Report report;
    const bool rendered=plan.renderMidi(report.render,[&](unsigned i,unsigned frame) {
        if(i!=count || i>=plan.count()) return false;
        cues[count++]={frame,unsigned(events.size())};return true;
    },[&](unsigned frame,seed::ble_midi::Message message) {
        if(events.size()==smf::maxNotes || frame>plan.frames() ||
           (!events.empty() && frame<events.back().frame)) return false;
        events.push_back({frame,message});return true;
    });
    if(!rendered || count!=plan.count()) return false;
    smf::Builder writer;
    uint32_t startTick=0;
    for(unsigned i=0;i<count;++i) {
        const auto& entry=plan.entry(i);
        const auto startFrame=cues[i].frame,endFrame=startFrame+entry.frames;
        const unsigned startEvent=cues[i].offset,endEvent=i+1<count?cues[i+1].offset:unsigned(events.size());
        if((i && startFrame!=cues[i-1].frame+plan.entry(i-1).frames) ||
           (!i && (startFrame || startEvent)) || endEvent<startEvent || endEvent>events.size() ||
           (!writer.tempo(startTick,entry.bpm))) return false;
        const unsigned microseconds=smf::tempoUs(entry.bpm);
        const uint32_t endTick=startTick+smf::tick(entry.frames,microseconds);
        for(unsigned j=startEvent;j<endEvent;++j) {
            const auto& event=events[j];const auto m=event.message;
            if(event.frame<startFrame || event.frame>endFrame ||
               !writer.note(startTick+smf::tick(event.frame-startFrame,microseconds),m.status,m.a,m.b)) return false;
        }
        report.sections[i]={startTick,endTick,endEvent-startEvent};
        startTick=endTick;
    }
    if(!writer.finish(startTick,file)) return false;
    report.notes=unsigned(events.size());report.endTick=startTick;output=report;return true;
}
} // namespace set_midi
