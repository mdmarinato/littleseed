#pragma once
#ifndef __wasm__
#include "read_only_take.h"

namespace seed {

// A read-only observation is never permission to write. Missing must mean
// a positive ENOENT, not simply a failed exists() call.
enum class TakePathState { Missing, Regular, Directory, Unknown };
enum class TakeSavePlan { Invalid, NoDirectory, Unavailable, Occupied, Recovery, Clear };
template<typename Stat>
TakeSavePlan planTakeSave(unsigned slot,Stat&& stat) {
    if (!AdvTakeSd::path(slot)) return TakeSavePlan::Invalid;
    const auto directory=stat(AdvTakeSd::directory);
    if (directory==TakePathState::Unknown) return TakeSavePlan::Unavailable;
    if (directory!=TakePathState::Directory) return TakeSavePlan::NoDirectory;
    const auto final=stat(AdvTakeSd::path(slot));
    const auto stage=stat(AdvTakeSd::stagingPath(slot));
    if (final==TakePathState::Unknown || stage==TakePathState::Unknown)
        return TakeSavePlan::Unavailable;
    if (stage!=TakePathState::Missing) return TakeSavePlan::Recovery;
    if (final!=TakePathState::Missing) return TakeSavePlan::Occupied;
    return TakeSavePlan::Clear;
}
inline const char* takeSavePlanMessage(TakeSavePlan plan) {
    switch (plan) {
        case TakeSavePlan::Clear: return "SD clear; writer disabled";
        case TakeSavePlan::Occupied: return "SD slot occupied";
        case TakeSavePlan::Recovery: return "SD staging needs review";
        case TakeSavePlan::NoDirectory: return "SD directory missing/invalid";
        case TakeSavePlan::Invalid: return "SD slot invalid";
        default: return "SD plan unavailable";
    }
}

// Candidate transaction protocol, host mock only. No physical implementation.
// The backend must exclusively create (never truncate), flush and close with
// observable status, compare exact bytes by readback, and rename no-replace.
// Once staging may exist, never automatically delete/retry/publish after error.
// A failed rename can be ambiguous: retain both names for manual inspection.
class TakeSaveBackend {
public:
    enum class Create { Created, Exists, Uncertain };
    virtual ~TakeSaveBackend()=default;
    virtual TakePathState stat(const char*)=0;
    virtual Create createExclusive(const char*,const TakeBuffer&)=0;
    virtual bool verifyExact(const char*,const TakeBuffer&)=0;
    virtual bool renameNoReplace(const char*,const char*)=0;
};

inline TakeStorage::Result saveTakeTransaction(TakeSaveBackend& fs,unsigned slot,const TakeBuffer& bytes) {
    using R=TakeStorage::Result;
    if (!Sampler::canonicalTakeWav(bytes.data(),bytes.size())) return R::Invalid;
    switch (planTakeSave(slot,[&](const char* path){return fs.stat(path);})) {
        case TakeSavePlan::Invalid: return R::Invalid;
        case TakeSavePlan::Occupied: return R::Conflict;
        case TakeSavePlan::Recovery: return R::Pending;
        case TakeSavePlan::Clear: break;
        default: return R::Unavailable;
    }
    const char* stage=AdvTakeSd::stagingPath(slot);
    const char* final=AdvTakeSd::path(slot);
    if (fs.createExclusive(stage,bytes)!=TakeSaveBackend::Create::Created) return R::Pending;
    if (!fs.verifyExact(stage,bytes)) return R::Pending;
    if (!fs.renameNoReplace(stage,final)) return R::Pending;
    if (!fs.verifyExact(final,bytes) || fs.stat(stage)!=TakePathState::Missing)
        return R::PublishedPending;
    return R::Ok;
}
} // namespace seed
#endif
