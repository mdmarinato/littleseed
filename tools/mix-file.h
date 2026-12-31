#pragma once

// Host-only transfer of the exact existing Session record, never a new
// session encoding, filesystem operation in firmware, or implicit load.
#include "../firmware/src/session.h"
#include "take-audition.h"
#include <vector>
#include "host-file.h"

namespace mix_file {
namespace fs=take_store::fs;

// Inspect with a fresh stopped scratch engine. The live engine, Player,
// hotkeys, plan and original bytes remain untouched.
inline bool inspect(const seed::Session& record,seed::Session::Info& info) {
    seed::Terminal scratch(seed::Sampler::wavRate);
    if(scratch.submit("stop")!=seed::Reply::Stopped) return false;
    return seed::Session::inspectStopped(scratch,record.bytes,record.size,info)==seed::Session::InfoResult::Ok;
}

// A failed read or validation never changes the selected RAM slot.
inline bool readRecord(const fs::path& path,seed::Session& output,seed::Session::Info& info) {
    seed::Session candidate;
    if(!host_file::readBounded(path,candidate.bytes,seed::Session::capacity,8,candidate.size)) return false;
    seed::Session::Info metadata{};
    if(!inspect(candidate,metadata)) return false;
    output=candidate;info=metadata;
    return true;
}

inline bool publish(const fs::path& target,const seed::Session& record,seed::Session::Info& info) {
    seed::Session::Info metadata{};
    if(!inspect(record,metadata) || !take_store::directory(take_store::parentOf(target))) return false;
    const std::vector<uint8_t> exact(record.bytes,record.bytes+record.size);
    if(!take_audition::publish(target,exact,".ls-mix-pending","mix.lsm","Mix export")) return false;
    info=metadata;
    return true;
}
} // namespace mix_file
