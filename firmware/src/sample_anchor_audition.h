#pragma once
#ifndef __wasm__
#include "native_fifo.h"

namespace seed {

// The native audio owner may preview a completed live take only while fully
// stopped. Source bytes stay owner-local; this cursor is unrelated to tracks.
class SampleAnchorAudition {
public:
    enum class Parse { Pass, Invalid, Ready };
    struct Request {bool grain=false;uint8_t width=0;};
    static constexpr unsigned frames=2048,fade=64;
    static constexpr float gain=0.25f; // about -12 dB, before the existing speaker volume

    static Parse parse(const char* text,Request& out) {
        if (!text || std::strncmp(text,"sample audition",15)) return Parse::Pass;
        text+=15;
        if (*text!=' ') return Parse::Invalid;
        ++text;
        bool grain;
        if (!std::strncmp(text,"grain ",6)) {grain=true;text+=6;}
        else if (!std::strncmp(text,"slice ",6)) {grain=false;text+=6;}
        else return Parse::Invalid;
        if (*text<'0'||*text>'9') return Parse::Invalid;
        unsigned width=0;
        do {
            width=width*10u+unsigned(*text++-'0');
            if (width>100) return Parse::Invalid;
        } while (*text>='0'&&*text<='9');
        if (*text) return Parse::Invalid;
        out={grain,uint8_t(width)};return Parse::Ready;
    }
    static bool eligible(const Terminal& engine,unsigned rate) {
        const auto status=engine.status();
        return rate==Sampler::wavRate && status.stopped && !status.running && !status.paused && !status.queued &&
               engine.sampler().usingTake() && !engine.sampler().recording();
    }
    static bool event(Request request,uint32_t expectedRevision,NativeEvent& out) {
        if (request.width>100) return false;
        NativeEvent e{};
        e.kind=NativeEvent::Kind::TakeAudition;
        e.epoch=expectedRevision;
        e.line[0]=request.grain?'G':'S';
        e.line[1]=char(request.width);
        out=e;return true;
    }
    bool active() const {return remaining_!=0;}
    void cancel() {remaining_=0;cursor_=0;}
    enum class Service { Pass, Armed, Refused };
    Service ownerEvent(const Terminal& engine,const NativeEvent& e,uint32_t revision,unsigned rate) {
        cancel();
        if (e.kind!=NativeEvent::Kind::TakeAudition) return Service::Pass;
        return arm(engine,e,revision,rate)?Service::Armed:Service::Refused;
    }
    bool arm(const Terminal& engine,const NativeEvent& e,uint32_t revision,unsigned rate) {
        cancel();
        if (e.kind!=NativeEvent::Kind::TakeAudition || e.epoch!=revision ||
            (e.line[0]!='G' && e.line[0]!='S') || uint8_t(e.line[1])>100 ||
            !eligible(engine,rate)) return false;
        for (unsigned i=2;i<sizeof e.line;++i) if (e.line[i]) return false;
        request_={e.line[0]=='G',uint8_t(e.line[1])};
        remaining_=frames;return true;
    }
    // Render into the audio owner's existing block, not a secondary voice,
    // sampler or buffer. Do not call Player/Terminal rendering on this block.
    template<unsigned N>
    bool render(const Terminal& engine,int16_t (&block)[N],unsigned rate) {
        if (!active()) return false;
        if (!eligible(engine,rate)) {cancel();return false;}
        for (unsigned i=0;i<N;++i) {
            if (!remaining_) {block[i]=0;continue;}
            const unsigned elapsed=frames-remaining_;
            const unsigned tail=remaining_-1;
            const unsigned edge=elapsed<tail?elapsed:tail;
            const float envelope=edge<fade?float(edge)/fade:1.0f;
            const float sample=engine.sampler().play(request_.grain,request_.width,cursor_,130.81278f/float(rate),rate);
            block[i]=int16_t(sample*gain*envelope*32767.0f);
            --remaining_;
        }
        return true;
    }
private:
    Request request_{};
    unsigned remaining_=0;
    float cursor_=0;
};
static_assert(sizeof(SampleAnchorAudition)<=16,"Anchor audition metadata only");
}
#endif
