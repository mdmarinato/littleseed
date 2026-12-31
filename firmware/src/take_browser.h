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

class TakeBrowser {
public:
    enum class Source { None, Sd, Ram, RamCrop, RamLoop, RamNormalize, Live, RamSelect };
    Source source=Source::None;
    unsigned count=0;
    TakePreview rows[TakeSlotBank::count]{};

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
