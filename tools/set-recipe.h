#pragma once
// A host-only recipe refers to admitted sources, not files or Session
// payloads. Import resolves only local RAM slots and compiled factory pads.
#include "set-rehearsal.h"
#include "host-file.h"
#include "sha256.h"
#include "take-audition.h"
#include <string>
#include <vector>

namespace set_recipe {
namespace fs=take_store::fs;
constexpr std::string_view magic="LSSET1\n";
constexpr unsigned maxLine=15+1+1+1+5+1+64+1; // ref bars size SHA-256 LF
constexpr unsigned maxBytes=magic.size()+set_rehearsal::maxEntries*maxLine;
enum class Result {Ok,Invalid,Unavailable,Source,Stale};
inline const char* message(Result result) {
    switch(result) {
        case Result::Ok:return "ready";
        case Result::Invalid:return "invalid recipe";
        case Result::Unavailable:return "unavailable or oversized recipe";
        case Result::Source:return "source missing or not admitted";
        case Result::Stale:return "source bytes do not match recipe";
    }
    return "invalid recipe";
}
struct Ref {
    std::string_view source,hash;
    unsigned bars=0,bytes=0;
};
// Bounded user-facing failure details. No path, raw record or unvalidated
// recipe text is copied. The reference has already passed strict parsing.
struct Diagnostic {
    unsigned entry=0,expectedBytes=0,actualBytes=0;
    char source[16]{};
    host_sha256::Hex expectedHash{},actualHash{};
    set_rehearsal::Result admission=set_rehearsal::Result::Ok;
    void ref(unsigned index,const Ref& value) {
        entry=index;
        std::memcpy(source,value.source.data(),value.source.size());
        expectedBytes=value.bytes;
        std::memcpy(expectedHash.data(),value.hash.data(),64);
    }
};
inline bool field(std::string_view& line,std::string_view& token) {
    const auto space=line.find(' ');
    if(space==std::string_view::npos || !space) return false;
    token=line.substr(0,space);line.remove_prefix(space+1);return true;
}
inline bool decimal(std::string_view text,unsigned low,unsigned high,unsigned& output) {
    if(text.empty() || text.size()>5 || text.front()=='0') return false;
    unsigned value=0;
    for(char c:text) {
        if(c<'0' || c>'9') return false;
        value=value*10+unsigned(c-'0');
    }
    if(value<low || value>high) return false;
    output=value;return true;
}
inline bool parse(std::string_view line,Ref& ref) {
    std::string_view bars,bytes;
    if(!field(line,ref.source) || ref.source.size()>15 || !field(line,bars) ||
       !field(line,bytes) || line.size()!=64) return false;
    for(char c:ref.source)
        if(!((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9'))) return false;
    if(!decimal(bars,1,4,ref.bars) || !decimal(bytes,8,seed::Session::capacity,ref.bytes)) return false;
    for(char c:line) if(!((c>='0' && c<='9') || (c>='a' && c<='f'))) return false;
    ref.hash=line;return true;
}
inline bool make(const set_rehearsal::Plan& plan,std::vector<uint8_t>& output) {
    if(!plan.count() || plan.count()>set_rehearsal::maxEntries) return false;
    std::string text(magic);
    for(unsigned i=0;i<plan.count();++i) {
        const auto& e=plan.entry(i);
        const auto hash=host_sha256::digest(e.snapshot.bytes,e.snapshot.size);
        text+=e.source;text+=' ';text+=std::to_string(e.bars);text+=' ';
        text+=std::to_string(e.snapshot.size);text+=' ';text+=hash.data();text+='\n';
    }
    if(text.size()>maxBytes) return false;
    output.assign(text.begin(),text.end());return true;
}
inline Result admit(std::string_view text,const set_rehearsal::Slots& slots,set_rehearsal::Plan& output,
                    Diagnostic* detail=nullptr) {
    if(detail) *detail={};
    if(text.size()>maxBytes || text.substr(0,magic.size())!=magic) return Result::Invalid;
    text.remove_prefix(magic.size());
    std::array<Ref,set_rehearsal::maxEntries> refs{};
    unsigned count=0;
    std::string request;
    while(!text.empty()) {
        if(count==refs.size()) {if(detail) detail->entry=count+1;return Result::Invalid;}
        const auto newline=text.find('\n');
        if(newline==std::string_view::npos || newline>=maxLine || !parse(text.substr(0,newline),refs[count])) {
            if(detail) detail->entry=count+1;
            return Result::Invalid;
        }
        const auto& ref=refs[count++];
        if(!request.empty()) request+=' ';
        request.append(ref.source);request+=':';request+=char('0'+ref.bars);
        text.remove_prefix(newline+1);
    }
    if(!count) return Result::Invalid;
    // Independently admit every referenced current slot/factory source, then
    // compare the immutable resolved candidate bytes to the recipe identity.
    // The user's previous plan is never assigned until all checks succeed.
    set_rehearsal::Plan candidate;
    unsigned failedEntry=0;
    const auto admission=candidate.prepare(request,slots,&failedEntry);
    if(admission!=set_rehearsal::Result::Ok || candidate.count()!=count) {
        if(detail && failedEntry && failedEntry<=count) {
            detail->ref(failedEntry,refs[failedEntry-1]);
            detail->admission=admission;
        }
        return Result::Source;
    }
    for(unsigned i=0;i<count;++i) {
        const auto& e=candidate.entry(i);
        const auto hash=host_sha256::digest(e.snapshot.bytes,e.snapshot.size);
        if(e.snapshot.size!=refs[i].bytes || std::string_view(hash.data(),64)!=refs[i].hash) {
            if(detail) {
                detail->ref(i+1,refs[i]);
                detail->actualBytes=e.snapshot.size;
                detail->actualHash=hash;
            }
            return Result::Stale;
        }
    }
    output=candidate;return Result::Ok;
}
inline Result open(const fs::path& path,const set_rehearsal::Slots& slots,set_rehearsal::Plan& output,
                   Diagnostic* detail=nullptr) {
    if(detail) *detail={};
    std::array<uint8_t,maxBytes> buffer{};
    unsigned size=0;
    if(!host_file::readBounded(path,buffer.data(),buffer.size(),magic.size()+1,size)) return Result::Unavailable;
    return admit(std::string_view(reinterpret_cast<const char*>(buffer.data()),size),slots,output,detail);
}
inline bool publish(const fs::path& path,const set_rehearsal::Plan& plan,unsigned& bytes) {
    std::vector<uint8_t> file;
    if(!take_store::directory(take_store::parentOf(path)) || !make(plan,file) ||
       !take_audition::publish(path,file,".ls-recipe-pending","set.lsset","Set recipe export")) return false;
    bytes=static_cast<unsigned>(file.size());return true;
}
} // namespace set_recipe
