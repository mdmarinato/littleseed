#pragma once
// Shared host-only exact bounded file reader. No final link following;
// ancestor paths are user-selected, not a filesystem sandbox.
#include "take-store.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <sys/stat.h>
#endif

namespace host_file {
namespace fs=take_store::fs;
// Read from one opened regular-file handle, without following a final
// symlink/reparse point or trusting a path's size after a separate open.
// Size is bounded before reading. Require exact EOF and a successful close.
inline bool readBounded(const fs::path& path,uint8_t* bytes,unsigned capacity,unsigned minimum,unsigned& outputSize) {
    unsigned size=0;
    if(!bytes || !capacity || minimum>capacity) return false;
#ifdef _WIN32
    const auto file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION stat{};
    bool ok=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&stat) &&
        !(stat.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) &&
        !stat.nFileSizeHigh && stat.nFileSizeLow>=minimum && stat.nFileSizeLow<=capacity;
    if(ok) size=stat.nFileSizeLow;
    unsigned pos=0;
    while(ok && pos<size) {
        DWORD got=0;
        ok=ReadFile(file,bytes+pos,size-pos,&got,nullptr) && got!=0;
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
    bool ok=fstat(file,&st)==0 && S_ISREG(st.st_mode) && st.st_size>=static_cast<decltype(st.st_size)>(minimum) &&
        st.st_size<=static_cast<decltype(st.st_size)>(capacity);
    if(ok) size=static_cast<unsigned>(st.st_size);
    unsigned pos=0;
    while(ok && pos<size) {
        const auto got=::read(file,bytes+pos,size-pos);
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
    if(!ok || !closed) return false;
    outputSize=size;
    return true;
}
} // namespace host_file
