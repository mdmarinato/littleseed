#pragma once

// Explicit compile-only experimental app-read-only probe. Arduino SD.begin
// does NOT provide a block-write-protected mount; never advertise that
// guarantee. The stock build excludes this entire path.
#ifdef SEED_SD_READ_PROBE
#include "read_only_take.h"
#include "take_save_plan.h"
#include <sys/stat.h>
#include <cerrno>
#include "take_browser.h"
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <new>

namespace seed {

class SdTakeSource final : public ReadOnlyTakeSource {
public:
    Result open(const char* fixedPath) override {
        if (!SD.exists(fixedPath)) return Result::Missing;
        file_=SD.open(fixedPath,FILE_READ,false);
        if (!file_) return Result::IoError;
        if (file_.isDirectory()) {
            file_.close();
            return Result::Invalid;
        }
        return Result::Ok;
    }
    uint64_t size() const override { return file_.size(); }
    size_t read(uint8_t* bytes,size_t count) override { return file_.read(bytes,count); }
    bool atEnd() const override {
        return file_.position()==file_.size() && file_.available()==0;
    }
    void close() override { file_.close(); }
private:
    mutable fs::File file_;
};

// UI task only, explicit operation, one mount and no app writes. The
// worker closes every opened file before returning to unmount/release SPI.
template<typename Work>
bool withAdvTakeBank(Work&& work) {
    if (SD.cardType()!=CARD_NONE) return false;
    constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    constexpr unsigned reserve=24*1024;
    if (heap_caps_get_free_size(caps)<reserve) return false;
    bool completed=false;
    SPIClass sdSpi(FSPI);
    if (sdSpi.begin(AdvTakeSd::clk,AdvTakeSd::miso,AdvTakeSd::mosi,AdvTakeSd::cs)) {
        if (SD.begin(AdvTakeSd::cs,sdSpi,AdvTakeSd::frequency,"/ls-sd",1,AdvTakeSd::formatIfEmpty)) {
            SdTakeSource source;
            ReadOnlyTakeBank bank(source);
            work(bank);
            SD.end();
            completed=true;
        }
        sdSpi.end();
    }
    return completed;
}

// Caller already owns the buffer; never allocate another PCM array or
// enter the owner task. FAT mount itself is not block-write protected.
inline TakeStorage::Result readAdvTake(unsigned slot,TakeBuffer& bytes) {
    using Result=TakeStorage::Result;
    if (!AdvTakeSd::path(slot)) return Result::Invalid;
    Result result=Result::Unavailable;
    withAdvTakeBank([&](ReadOnlyTakeBank& bank){result=bank.read(slot,bytes);});
    return result;
}

// A catalogue scans all four fixed slots with one scratch take under one
// explicit mount. Only metadata survives; no caller RAM snapshot touched.
inline bool listAdvTakes(TakeBrowser& browser) {
    constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    constexpr unsigned reserve=24*1024;
    if (heap_caps_get_largest_free_block(caps)<sizeof(TakeBuffer) ||
        heap_caps_get_free_size(caps)<sizeof(TakeBuffer)+reserve) return false;
    void* storage=heap_caps_malloc(sizeof(TakeBuffer),caps);
    if (!storage) return false;
    auto* scratch=new(storage) TakeBuffer{};
    const bool complete=withAdvTakeBank([&](ReadOnlyTakeBank& bank){browser.scan(bank,*scratch);});
    heap_caps_free(storage);
    return complete;
}

// Read-only preflight only. POSIX stat preserves errno unlike SD.exists().
inline TakeSavePlan planAdvTakeSave(unsigned slot) {
    TakeSavePlan result=TakeSavePlan::Unavailable;
    if (!AdvTakeSd::path(slot)) return TakeSavePlan::Invalid;
    withAdvTakeBank([&](ReadOnlyTakeBank&) {
        result=planTakeSave(slot,[](const char* path) {
            char full[48]{};
            const int n=snprintf(full,sizeof full,"/ls-sd%s",path);
            if (n<0 || unsigned(n)>=sizeof full) return TakePathState::Unknown;
            struct stat info{};
            if (::stat(full,&info)!=0)
                return errno==ENOENT ? TakePathState::Missing : TakePathState::Unknown;
            if (S_ISDIR(info.st_mode)) return TakePathState::Directory;
            if (S_ISREG(info.st_mode)) return TakePathState::Regular;
            return TakePathState::Unknown;
        });
    });
    return result;
}

// Existing inspection command owns a disposable caller buffer. The new
// combined SD/RAM path instead calls readAdvTake with the permanent buffer.
inline const char* probeAdvTake(unsigned slot,TakeStorage::Result* outcome=nullptr) {
    using Buffer=TakeBuffer;
    using Result=TakeStorage::Result;
    if (outcome) *outcome=Result::Unavailable;
    if (!AdvTakeSd::path(slot)) {
        if (outcome) *outcome=Result::Invalid;
        return "Use sample sdcheck 1-4";
    }
    if (SD.cardType()!=CARD_NONE) return "SD check: already mounted";
    constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    constexpr unsigned reserve=24*1024;
    if (heap_caps_get_largest_free_block(caps)<sizeof(Buffer) ||
        heap_caps_get_free_size(caps)<sizeof(Buffer)+reserve) return "SD check: low heap";
    void* storage=heap_caps_malloc(sizeof(Buffer),caps);
    if (!storage) return "SD check: low heap";
    auto* bytes=new(storage) Buffer{};
    const auto result=readAdvTake(slot,*bytes);
    heap_caps_free(storage);
    if (outcome) *outcome=result;
    switch (result) {
        case Result::Ok: return "SD check: valid take";
        case Result::Missing: return "SD check: slot missing";
        case Result::Invalid: return "SD check: invalid WAV";
        case Result::Unavailable: return "SD check: unavailable";
        default: return "SD check: read failed";
    }
}

} // namespace seed
#endif
