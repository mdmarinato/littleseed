#pragma once

#ifndef __wasm__
#include "take_storage.h"
#include "terminal.h"

namespace seed {

// Fixed ADV SD layout and app-read-only contract. No path supplied by the
// console, no implicit mount/format/write. Target backend is opt-in only.
struct AdvTakeSd {
    static constexpr int cs=12, mosi=14, clk=40, miso=39;
    static constexpr uint32_t frequency=4000000;
    static constexpr bool formatIfEmpty=false;
    static constexpr const char* directory="/littleseed";
    static const char* stagingPath(unsigned slot) {
        static constexpr const char* names[] = {
            "/littleseed/take1.tmp", "/littleseed/take2.tmp",
            "/littleseed/take3.tmp", "/littleseed/take4.tmp"
        };
        return slot>=1 && slot<=TakeSlotBank::count ? names[slot-1] : nullptr;
    }
    static const char* path(unsigned slot) {
        static constexpr const char* names[] = {
            "/littleseed/take1.wav", "/littleseed/take2.wav",
            "/littleseed/take3.wav", "/littleseed/take4.wav"
        };
        return slot>=1 && slot<=TakeSlotBank::count ? names[slot-1] : nullptr;
    }
};

struct SdProbeRequest {
    enum class Kind { Pass, Usage, Slot, Load, List, Plan };
    Kind kind = Kind::Pass;
    unsigned slot = 0;
    static SdProbeRequest parse(const char* text) {
        if (!text) return {};
        unsigned n=0;
        while (n<lineCapacity && text[n]) ++n;
        if (n==lineCapacity) return {Kind::Usage};
        const char* end=text+n;
        auto blank=[](char c){return c==' ' || c=='\t';};
        auto matchWord=[&](const char* expected) {
            while (text<end && blank(*text)) ++text;
            const char* begin=text;
            while (text<end && !blank(*text)) ++text;
            return unsigned(text-begin)==std::strlen(expected) &&
                   !std::memcmp(begin,expected,text-begin);
        };
        if (!matchWord("sample")) return {};
        // Capture the command token once; both SD commands share the same
        // fixed numeric grammar. Only the combined build routes sdload.
        while (text<end && blank(*text)) ++text;
        const char* verb=text;
        while (text<end && !blank(*text)) ++text;
        const unsigned length=unsigned(text-verb);
        const bool load=length==6 && !std::memcmp(verb,"sdload",6);
        const bool plan=length==6 && !std::memcmp(verb,"sdplan",6);
        const bool list=length==6 && !std::memcmp(verb,"sdlist",6);
        if (list) {
            while (text<end && blank(*text)) ++text;
            return text==end ? SdProbeRequest{Kind::List} : SdProbeRequest{Kind::Usage};
        }
        if (!load && !plan && (length!=7 || std::memcmp(verb,"sdcheck",7))) return {};
        while (text<end && blank(*text)) ++text;
        if (text==end || *text<'1' || *text>'4') return {Kind::Usage};
        const unsigned slot=unsigned(*text++-'0');
        while (text<end && blank(*text)) ++text;
        return text==end ? SdProbeRequest{plan ? Kind::Plan : load ? Kind::Load : Kind::Slot,slot} : SdProbeRequest{Kind::Usage};
    }
};

// UI-only file abstraction. No filesystem write method exists. A successful
// open lends a single read-only file until close; failed open owns no file.
// read may return short; size/position checks detect length changes/truncation.
class ReadOnlyTakeSource {
public:
    using Result=TakeStorage::Result;
    virtual ~ReadOnlyTakeSource()=default;
    virtual Result open(const char* fixedPath)=0;
    virtual uint64_t size() const=0;
    virtual size_t read(uint8_t* bytes,size_t count)=0;
    virtual bool atEnd() const=0;
    virtual void close()=0;
};

class ReadOnlyTakeBank final : public TakeSlotBank {
public:
    using Buffer=TakeBuffer;
    using Result=TakeStorage::Result;
    explicit ReadOnlyTakeBank(ReadOnlyTakeSource& source):source_(source) {}
    Result read(unsigned slot,Buffer& bytes) override {
        const char* path=AdvTakeSd::path(slot);
        if (!path) return Result::Invalid;
        const auto opened=source_.open(path);
        if (opened!=Result::Ok) return opened;
        Result result=Result::Invalid;
        if (source_.size()==bytes.size()) {
            size_t pos=0;
            while (pos<bytes.size()) {
                const size_t n=source_.read(bytes.data()+pos,bytes.size()-pos);
                if (!n || n>bytes.size()-pos) break;
                pos+=n;
            }
            if (pos!=bytes.size()) result=Result::IoError;
            else if (source_.size()==bytes.size() && source_.atEnd() &&
                     Sampler::canonicalTakeWav(bytes.data(),bytes.size())) result=Result::Ok;
        }
        source_.close();
        // A failed read may have modified caller scratch; the controller
        // never lends it to the owner unless Result::Ok.
        return result;
    }
    Result write(unsigned,const Buffer&) override {
        // Deliberately incapable of publishing a take on this backend.
        return Result::Unavailable;
    }
private:
    ReadOnlyTakeSource& source_;
};

} // namespace seed
#endif
