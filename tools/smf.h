#pragma once
// Bounded host-only Standard MIDI File type 0 writer. Shared by the
// native one-tempo trace and immutable set tempo-map exporter.
#include "../firmware/src/ble_midi.h"
#include <vector>
#include <cstdint>
#include <utility>

namespace smf {
using Bytes=std::vector<uint8_t>;
constexpr unsigned ppqn=960,maxNotes=32768,maxTempos=8;
constexpr size_t maxBytes=14+8+maxTempos*10+maxNotes*7+7;
inline void bigEndian(Bytes& bytes,uint32_t n,unsigned width) {
    while(width) {--width;bytes.push_back(uint8_t(n>>(width*8)));}
}
inline bool vlq(Bytes& bytes,uint32_t n) {
    if(n>0x0fffffffu) return false;
    uint8_t reverse[4]{};unsigned count=0;
    do {reverse[count++]=uint8_t(n&127);n>>=7;} while(n);
    while(count) {--count;bytes.push_back(uint8_t(reverse[count]|(count?0x80:0)));}
    return true;
}
inline unsigned tempoUs(unsigned bpm) {return (60000000u+bpm/2)/bpm;}
inline uint32_t tick(unsigned frame,unsigned microseconds,unsigned rate=22050) {
    const uint64_t denominator=uint64_t(rate)*microseconds;
    return uint32_t((uint64_t(frame)*ppqn*1000000u+denominator/2)/denominator);
}
class Builder {
public:
    Builder() {track_.reserve(maxBytes-22);}
    // In this exporter each tempo segment is explicitly reset: previous
    // note releases must already have been collected by the real engine.
    bool tempo(uint32_t at,unsigned bpm) {
        if(failed_ || finished_ || bpm<40 || bpm>240 || tempos_==maxTempos || keys_.count() ||
           (!tempos_ && at) || at<previous_ || !vlq(track_,at-previous_)) return reject();
        track_.insert(track_.end(),{0xff,0x51,3});bigEndian(track_,tempoUs(bpm),3);
        previous_=at;++tempos_;return true;
    }
    bool note(uint32_t at,uint8_t status,uint8_t a,uint8_t b) {
        const unsigned kind=status&0xf0,ch=status&15;
        const bool on=kind==0x90 && b;
        if(failed_ || finished_ || !tempos_ || notes_==maxNotes || (kind!=0x80 && kind!=0x90) ||
           a>127 || b>127 || keys_.held(ch,a)==on || at<previous_ ||
           !vlq(track_,at-previous_)) return reject();
        keys_.apply({0,status,a,b});
        track_.insert(track_.end(),{status,a,b});previous_=at;++notes_;return true;
    }
    bool finish(uint32_t end,Bytes& file) {
        if(failed_ || finished_ || !tempos_ || !notes_ || keys_.count() || end<previous_ ||
           !vlq(track_,end-previous_)) return reject();
        track_.insert(track_.end(),{0xff,0x2f,0});
        if(track_.size()+22>maxBytes) return reject();
        Bytes out={'M','T','h','d',0,0,0,6,0,0,0,1};
        bigEndian(out,ppqn,2);
        out.insert(out.end(),{'M','T','r','k'});bigEndian(out,uint32_t(track_.size()),4);
        out.insert(out.end(),track_.begin(),track_.end());
        file=std::move(out);finished_=true;return true;
    }
private:
    Bytes track_;
    seed::ble_midi::Keys keys_;
    unsigned notes_=0,tempos_=0;
    uint32_t previous_=0;
    bool failed_=false,finished_=false;
    bool reject() {failed_=true;return false;}
};
} // namespace smf
