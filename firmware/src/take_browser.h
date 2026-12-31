#pragma once

#ifndef __wasm__
#include "take_storage.h"
#include "terminal.h"
#include <cstdio>

namespace seed {

// Small caller-owned metadata only. Exact signed min/max over fixed bins;
// no sampler copy, renderer state, floating point or device I/O.
struct TakePreview : Sampler::TakeEnvelope {
    TakeStorage::Result result=TakeStorage::Result::NotAttempted;
};
static_assert(sizeof(TakePreview)<=80,"Take preview must not own PCM");
inline bool summarizeTake(const TakeBuffer& bytes,TakePreview& summary,Sampler::TakePlan plan={}) {
    Sampler::TakePlanContext context{};
    if (!Sampler::prepareTakePlan(bytes.data(),bytes.size(),plan,context)) return false;
    TakePreview result{};
    result.result=TakeStorage::Result::Ok;
    for (unsigned i=0;i<Sampler::size;++i)
        result.observe(i,Sampler::takePlanFrame(bytes.data(),plan,context,i));
    summary=result;
    return true;
}

// Direct frame-aligned original vs virtual plan comparison, no renderer or
// audio output. All deltas are signed PCM code differences, not loudness.
struct TakeDifference {
    uint16_t changed=0,peak=0;
    uint32_t sumAbs=0;
    void observe(int16_t a,int16_t b) {
        const int32_t signedDelta=int32_t(b)-int32_t(a);
        const unsigned delta=signedDelta<0 ? unsigned(-signedDelta) : unsigned(signedDelta);
        changed+=delta!=0;
        if (delta>peak) peak=uint16_t(delta);
        sumAbs+=delta;
    }
    unsigned mean() const { return (sumAbs+Sampler::size/2)/Sampler::size; }
    bool valid() const {
        if (changed>Sampler::size) return false;
        if (!changed) return !peak && !sumAbs;
        return peak && sumAbs>=peak && sumAbs>=changed && sumAbs<=uint32_t(peak)*changed;
    }
};
static_assert(uint64_t(Sampler::size)*65535u+Sampler::size/2<UINT32_MAX,"Difference sum fits");
struct TakeComparison {
    TakePreview original{},planned{};
    TakeDifference difference{};
    Sampler::TakePlan plan{};
};
static_assert(sizeof(TakeComparison)<=176,"A/B comparison metadata only");
inline bool compareTake(const TakeBuffer& bytes,Sampler::TakePlan plan,TakeComparison& output) {
    Sampler::TakePlanContext context{};
    if (!Sampler::prepareTakePlan(bytes.data(),bytes.size(),plan,context)) return false;
    TakeComparison comparison{};
    comparison.plan=plan;
    comparison.original.result=comparison.planned.result=TakeStorage::Result::Ok;
    for (unsigned i=0;i<Sampler::size;++i) {
        const int16_t a=Sampler::takeWavFrame(bytes.data(),i);
        const int16_t b=Sampler::takePlanFrame(bytes.data(),plan,context,i);
        comparison.original.observe(i,a);
        comparison.planned.observe(i,b);
        comparison.difference.observe(a,b);
    }
    output=comparison;
    return true;
}

class TakeBrowser {
public:
    enum class Source { None, Sd, Ram, RamCrop, RamLoop, RamNormalize, Live, RamSelect, RamCompare };
    Source source=Source::None;
    unsigned count=0;
    TakePreview rows[TakeSlotBank::count]{};
    TakeDifference difference{};
    Sampler::TakePlan comparisonPlan{};

    // One read-only bank/mount, one caller-owned scratch take reused for
    // all slots. Failures get a status row, never stale waveform metadata.
    void scan(TakeSlotBank& bank,TakeBuffer& scratch) {
        TakeBrowser result{};
        result.source=Source::Sd;
        result.count=TakeSlotBank::count;
        for (unsigned i=0;i<result.count;++i) {
            auto& row=result.rows[i];
            row.result=bank.read(i+1,scratch);
            if (row.result==TakeStorage::Result::Ok && !summarizeTake(scratch,row))
                row.result=TakeStorage::Result::Invalid;
        }
        *this=result;
    }
    bool ram(const TakePreview& summary,Source source=Source::Ram) {
        if (summary.result!=TakeStorage::Result::Ok || (source!=Source::Ram && source!=Source::RamCrop && source!=Source::RamLoop && source!=Source::RamNormalize && source!=Source::RamSelect)) return false;
        TakeBrowser result{};
        result.source=source;
        result.count=1;
        result.rows[0]=summary;
        *this=result;
        return true;
    }
    bool live(const Sampler::TakeEnvelope& envelope) {
        if (!envelope.valid()) return false;
        TakeBrowser result{};
        result.source=Source::Live;
        result.count=1;
        static_cast<Sampler::TakeEnvelope&>(result.rows[0])=envelope;
        result.rows[0].result=TakeStorage::Result::Ok;
        *this=result;
        return true;
    }
    bool compare(const TakeComparison& comparison) {
        if (!comparison.plan.valid() || comparison.plan.original() || !comparison.difference.valid() ||
            comparison.original.result!=TakeStorage::Result::Ok || comparison.planned.result!=TakeStorage::Result::Ok ||
            !comparison.original.valid() || !comparison.planned.valid()) return false;
        TakeBrowser result{};
        result.source=Source::RamCompare;
        result.count=3; // A waveform, B waveform, frame-aligned difference
        result.rows[0]=comparison.original;
        result.rows[1]=comparison.planned;
        result.difference=comparison.difference;
        result.comparisonPlan=comparison.plan;
        *this=result;
        return true;
    }
    // Selection only drafts a console command. It never mounts, queues or
    // loads; user must explicitly submit the drafted command separately.
    bool loadCommand(unsigned page,bool sdLoadEnabled,char (&command)[lineCapacity]) const {
        if (page>=count || rows[page].result!=TakeStorage::Result::Ok) return false;
        if (source==Source::Sd && sdLoadEnabled)
            std::snprintf(command,sizeof command,"sample sdload %u",page+1);
        else if (source==Source::Ram || source==Source::RamCrop || source==Source::RamLoop || source==Source::RamNormalize) std::strcpy(command,"sample ram load");
        else return false;
        return true;
    }
    static const char* label(TakeStorage::Result result) {
        using R=TakeStorage::Result;
        switch (result) {
            case R::Ok: return "Valid";
            case R::Missing: return "Missing";
            case R::Invalid: return "Invalid WAV";
            case R::Unavailable: return "Unavailable";
            case R::IoError: return "Read error";
            default: return "Not checked";
        }
    }
};
static_assert(sizeof(TakeBrowser)<=352,"Browser cache is metadata only");

} // namespace seed
#endif
