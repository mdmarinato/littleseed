#pragma once

// Host-only transfer of the exact existing Session record, never a new
// session encoding, filesystem operation in firmware, or implicit load.
#include "../firmware/src/session.h"
#include "take-audition.h"
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <sys/stat.h>
#endif

namespace mix_file {
namespace fs=take_store::fs;

// Inspect with a fresh stopped scratch engine. The live engine, Player,
// hotkeys, plan and original bytes remain untouched.
inline bool inspect(const seed::Session& record,seed::Session::Info& info) {
    seed::Terminal scratch(seed::Sampler::wavRate);
    if(scratch.submit("stop")!=seed::Reply::Stopped) return false;
    return seed::Session::inspectStopped(scratch,record.bytes,record.size,info)==seed::Session::InfoResult::Ok;
}

// Read from one opened regular-file handle, without following a final
// symlink/reparse point or trusting a path's size after a separate open.
// Size is bounded before reading. Require exact EOF and a successful close.
inline bool readRecord(const fs::path& path,seed::Session& output,seed::Session::Info& info) {
    seed::Session candidate;
#ifdef _WIN32
    const auto file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION stat{};
    bool ok=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&stat) &&
        !(stat.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) &&
        !stat.nFileSizeHigh && stat.nFileSizeLow>=8 && stat.nFileSizeLow<=seed::Session::capacity;
    if(ok) candidate.size=stat.nFileSizeLow;
    unsigned pos=0;
    while(ok && pos<candidate.size) {
        DWORD got=0;
        ok=ReadFile(file,candidate.bytes+pos,candidate.size-pos,&got,nullptr) && got!=0;
        if(ok) pos+=got;
    }
    uint8_t extra=0;DWORD got=0;
    if(ok) ok=ReadFile(file,&extra,1,&got,nullptr) && got==0;
    const bool closed=CloseHandle(file)!=0;
#else
    // O_NONBLOCK prevents a hostile FIFO substitution from blocking open;
    // fstat is authoritative, not the preceding path metadata.
    const int file=open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(file<0) return false;
    struct stat st{};
    bool ok=fstat(file,&st)==0 && S_ISREG(st.st_mode) && st.st_size>=8 &&
        st.st_size<=seed::Session::capacity;
    if(ok) candidate.size=static_cast<unsigned>(st.st_size);
    unsigned pos=0;
    while(ok && pos<candidate.size) {
        const auto got=::read(file,candidate.bytes+pos,candidate.size-pos);
        if(got<0 && errno==EINTR) continue;
        ok=got>0;
        if(ok) pos+=static_cast<unsigned>(got);
    }
    if(ok) {
        uint8_t extra=0;ssize_t got=0;
        do {got=::read(file,&extra,1);} while(got<0 && errno==EINTR);
        ok=got==0;
    }
    const bool closed=close(file)==0;
#endif
    seed::Session::Info metadata{};
    if(!ok || !closed || !inspect(candidate,metadata)) return false;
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
