#pragma once

#ifndef __wasm__
#include "sampler.h"
#include <array>

namespace seed {

// Storage-side contracts are deliberately independent of the owner mailbox.
// The read-only target probe can validate a caller-owned buffer even on a
// compiler that cannot guarantee lock-free 32-bit C++ atomics. Never bypass
// the mailbox's stronger synchronization requirement to enable storage.
using TakeBuffer=std::array<uint8_t,Sampler::wavSize>;

// UI-owned backend bound to the selected source/destination. It must never
// retain the caller buffer, throw, access the audio engine or enter the owner task.
// A retryable write failure guarantees no final file was published and no
// recovery transaction remains; Pending/PublishedPending instead need review.
class TakeStorage {
public:
    enum class Result { NotAttempted, Ok, Missing, Invalid, Conflict, Unavailable,
                        IoError, Pending, PublishedPending };
    virtual ~TakeStorage()=default;
    virtual Result read(TakeBuffer& bytes)=0;
    virtual Result write(const TakeBuffer& bytes)=0;
};

// Backend sees only a validated numeric slot, never user-supplied paths.
// Same lifetime/thread/failure contract as TakeStorage.
class TakeSlotBank {
public:
    static constexpr unsigned count=4;
    virtual ~TakeSlotBank()=default;
    virtual TakeStorage::Result read(unsigned slot,TakeBuffer& bytes)=0;
    virtual TakeStorage::Result write(unsigned slot,const TakeBuffer& bytes)=0;
};

} // namespace seed
#endif
