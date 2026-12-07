#pragma once

#include <cstdint>
#include <cstring>

namespace mdma {

// Sync packet structure for MIDI/ESP-NOW communication
// Packed for transmission

#pragma pack(push, 1)

struct SyncPkt {
    enum Type : uint8_t {
        Clock = 0xF8,
        Start = 0xFA,
        Continue = 0xFB,
        Stop = 0xFC,
        ActiveSensing = 0xFE,
        SystemReset = 0xFF,
        // Custom types
        KeyInfo = 0x70,     // Key + scale info
        BpmInfo = 0x71,     // BPM info
        PatternInfo = 0x72, // Pattern/sequence info
        ParamSync = 0x73,   // Parameter sync
        DeviceInfo = 0x74   // Device identification
    };

    uint8_t type;
    uint8_t device_id;     // 0..15
    uint8_t seq;           // Sequence number
    union {
        // Clock: no payload
        // Start/Continue/Stop: no payload
        struct {
            uint8_t key;       // 0..23
            uint8_t scale;     // Scale type
            uint8_t root;      // Root note
        } key_info;
        struct {
            uint16_t bpm_x100; // BPM * 100
            uint8_t source;    // 0=internal, 1=MIDI, 2=DJ
        } bpm_info;
        struct {
            uint8_t pattern;
            uint8_t length;
            uint8_t step;
        } pattern_info;
        struct {
            uint8_t param_id;
            int16_t value;     // Q15
        } param_sync;
        struct {
            uint8_t version_major;
            uint8_t version_minor;
            uint8_t capabilities; // Bitfield
        } device_info;
        uint8_t raw[7];
    } payload;
    uint8_t checksum;      // XOR of all bytes except checksum
};

#pragma pack(pop)

constexpr size_t SYNC_PKT_SIZE = sizeof(SyncPkt);

// Compute checksum
inline uint8_t sync_checksum(const SyncPkt& pkt) {
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&pkt);
    uint8_t sum = 0;
    for (size_t i = 0; i < SYNC_PKT_SIZE - 1; ++i) {
        sum ^= bytes[i];
    }
    return sum;
}

// Validate checksum
inline bool sync_validate(const SyncPkt& pkt) {
    return sync_checksum(pkt) == pkt.checksum;
}

// Create common packets
inline SyncPkt make_clock(uint8_t device_id, uint8_t seq) {
    SyncPkt pkt{};
    pkt.type = SyncPkt::Clock;
    pkt.device_id = device_id;
    pkt.seq = seq;
    pkt.checksum = sync_checksum(pkt);
    return pkt;
}

inline SyncPkt make_start(uint8_t device_id, uint8_t seq) {
    SyncPkt pkt{};
    pkt.type = SyncPkt::Start;
    pkt.device_id = device_id;
    pkt.seq = seq;
    pkt.checksum = sync_checksum(pkt);
    return pkt;
}

inline SyncPkt make_stop(uint8_t device_id, uint8_t seq) {
    SyncPkt pkt{};
    pkt.type = SyncPkt::Stop;
    pkt.device_id = device_id;
    pkt.seq = seq;
    pkt.checksum = sync_checksum(pkt);
    return pkt;
}

inline SyncPkt make_key_info(uint8_t device_id, uint8_t seq, uint8_t key, uint8_t scale, uint8_t root) {
    SyncPkt pkt{};
    pkt.type = SyncPkt::KeyInfo;
    pkt.device_id = device_id;
    pkt.seq = seq;
    pkt.payload.key_info.key = key;
    pkt.payload.key_info.scale = scale;
    pkt.payload.key_info.root = root;
    pkt.checksum = sync_checksum(pkt);
    return pkt;
}

inline SyncPkt make_bpm_info(uint8_t device_id, uint8_t seq, float bpm, uint8_t source) {
    SyncPkt pkt{};
    pkt.type = SyncPkt::BpmInfo;
    pkt.device_id = device_id;
    pkt.seq = seq;
    pkt.payload.bpm_info.bpm_x100 = static_cast<uint16_t>(bpm * 100.0f);
    pkt.payload.bpm_info.source = source;
    pkt.checksum = sync_checksum(pkt);
    return pkt;
}

inline SyncPkt make_param_sync(uint8_t device_id, uint8_t seq, uint8_t param_id, float value) {
    SyncPkt pkt{};
    pkt.type = SyncPkt::ParamSync;
    pkt.device_id = device_id;
    pkt.seq = seq;
    pkt.payload.param_sync.param_id = param_id;
    pkt.payload.param_sync.value = static_cast<int16_t>(value * 32767.0f);
    pkt.checksum = sync_checksum(pkt);
    return pkt;
}

} // namespace mdma