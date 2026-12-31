#pragma once
#include "take-store.h"

namespace chop_map {

// V1 fixed-size sidecar, not sampler/session metadata. Eight ordered,
// non-overlapping half-open regions. CRCs detect accidental stale source
// or damaged records, not malicious tampering or cryptographic identity.
constexpr unsigned capacity = 8;
struct Region { unsigned start = 0, end = 0; };
struct Map {
    uint32_t sourceCrc = 0;
    unsigned count = 0;
    Region regions[capacity]{};
};
using Record = std::array<uint8_t, 52>;
constexpr uint8_t magic[] = {'L','S','C','H','O','P','0','1'};

inline bool valid(const Map& map) {
    if (!map.count || map.count > capacity) return false;
    unsigned previous = 0;
    for (unsigned i=0; i<map.count; ++i) {
        const auto& r = map.regions[i];
        if (r.start < previous || r.start >= r.end || r.end > seed::Sampler::size) return false;
        previous = r.end;
    }
    for (unsigned i=map.count; i<capacity; ++i)
        if (map.regions[i].start || map.regions[i].end) return false;
    return true;
}
inline void little(Record& bytes, unsigned offset, uint32_t value, unsigned length) {
    for (unsigned i=0;i<length;++i) bytes[offset+i] = uint8_t(value>>(8*i));
}
inline uint32_t little(const Record& bytes, unsigned offset, unsigned length) {
    uint32_t result = 0;
    for (unsigned i=0;i<length;++i) result |= uint32_t(bytes[offset+i])<<(8*i);
    return result;
}
inline uint32_t checksum(const Record& record) {
    uint32_t crc = 0xffffffffu;
    for (unsigned i=0;i<48;++i) {
        crc ^= record[i];
        for (unsigned bit=0;bit<8;++bit) crc = (crc>>1) ^ ((crc&1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}
inline bool encode(const Map& map, Record& record) {
    if (!valid(map)) return false;
    Record bytes{};
    std::memcpy(bytes.data(),magic,sizeof magic);
    little(bytes,8,map.sourceCrc,4);
    bytes[12] = uint8_t(map.count);
    for (unsigned i=0;i<map.count;++i) {
        little(bytes,16+4*i,map.regions[i].start,2);
        little(bytes,18+4*i,map.regions[i].end,2);
    }
    little(bytes,48,checksum(bytes),4);
    record = bytes;
    return true;
}
inline bool decode(const Record& record, uint32_t sourceCrc, Map& map) {
    if (std::memcmp(record.data(),magic,sizeof magic) ||
        little(record,8,4) != sourceCrc || record[13] || record[14] || record[15] ||
        little(record,48,4) != checksum(record)) return false;
    Map result{};
    result.sourceCrc = sourceCrc;
    result.count = record[12];
    for (unsigned i=0;i<capacity;++i)
        result.regions[i] = {little(record,16+4*i,2),little(record,18+4*i,2)};
    if (!valid(result)) return false;
    map = result;
    return true;
}

inline bool grid(Map& map, unsigned start, unsigned end, unsigned count) {
    if (start >= end || end > seed::Sampler::size || !count || count > capacity || count > end-start) return false;
    Map result{};
    result.sourceCrc = map.sourceCrc;
    result.count = count;
    for (unsigned i=0;i<count;++i)
        result.regions[i] = {start+(end-start)*i/count,start+(end-start)*(i+1)/count};
    map = result;
    return true;
}

inline bool read(const take_store::fs::path& path, uint32_t sourceCrc, Map& map) {
    Record record{};
    return take_store::readExact(path,record) && decode(record,sourceCrc,map);
}

// Reproducible sidecar, no automatic recovery. Stage exclusively and verify
// fixed bytes before no-replace link. Failed/unknown stage stays untouched.
inline bool publish(const take_store::fs::path& target, const Map& map) {
    using namespace take_store;
    Record record{};
    if (!encode(map,record) || target.filename().empty() || !pathAbsent(target)) return false;
    auto stage = target;
    stage += ".ls-chops-pending";
    std::error_code ec;
    if (!fs::create_directory(stage,ec) || ec) return false;
    const auto path = stage/"map.bin";
    Record verified{};
    Map decoded;
    if (!writeExclusive(path,record) || !readExact(path,verified) || verified != record ||
        !decode(verified,map.sourceCrc,decoded) || !syncDirectory(stage)) return false;
    fs::create_hard_link(path,target,ec);
    if (ec) return false;
    return syncDirectory(parentOf(target)) &&
           fs::remove(path,ec) && !ec && fs::remove(stage,ec) && !ec &&
           syncDirectory(parentOf(target));
}

} // namespace chop_map
