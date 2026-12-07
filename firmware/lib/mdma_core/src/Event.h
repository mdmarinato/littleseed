#pragma once

#include <cstdint>

namespace mdma {

enum class EvType : uint8_t {
    NoteOn,
    NoteOff,
    Panic,
    SetParam,
    SetAlgo,
    SetChord,
    SetScale,
    SetKey,
    Transport,
    SetBpm,
    BbLoad,
    GrainFreeze,
    GrainRecord,
    SetModSlot,
    SyncClock,
    SyncStart,
    SyncStop,
    KeyFollow,
    BpmFollow
};

// 8-byte event structure for SPSC rings
struct Event {
    EvType type;
    uint8_t  a;      // voice/channel/param index
    int16_t  b;      // note/value/amount
    int32_t  c;      // velocity/frequency/extra data

    Event() : type(EvType::NoteOn), a(0), b(0), c(0) {}
    Event(EvType t, uint8_t a_, int16_t b_, int32_t c_ = 0)
        : type(t), a(a_), b(b_), c(c_) {}
};

// Modulation source snapshot - written by UI core, read by audio core
struct ModSnapshot {
    // Q15 format: -32768..32767 maps to -1.0..1.0
    std::atomic<int16_t> src[16];

    ModSnapshot() {
        for (int i = 0; i < 16; ++i) src[i].store(0, std::memory_order_relaxed);
    }

    inline float get(uint8_t idx) const {
        if (idx >= 16) return 0.0f;
        return src[idx].load(std::memory_order_acquire) * (1.0f / 32768.0f);
    }

    inline void set(uint8_t idx, float val) {
        if (idx >= 16) return;
        int16_t q = static_cast<int16_t>(val * 32767.0f);
        src[idx].store(q, std::memory_order_release);
    }
};

// Modulation source indices
enum ModSource : uint8_t {
    MOD_SRC_IMU_ROLL       = 0,
    MOD_SRC_IMU_PITCH      = 1,
    MOD_SRC_IMU_GYRO_Z     = 2,
    MOD_SRC_LFO1           = 3,
    MOD_SRC_LFO2           = 4,
    MOD_SRC_CA_DENSITY     = 5,
    MOD_SRC_MIC_RMS        = 6,
    MOD_SRC_BYTEBEAT       = 7,
    MOD_SRC_ENV_FOLLOW     = 8,
    MOD_SRC_STEP_RAND      = 9,
    MOD_SRC_KEY_PRESSURE   = 10,
    MOD_SRC_EXPRESSION     = 11,
    MOD_SRC_RESERVED_12    = 12,
    MOD_SRC_RESERVED_13    = 13,
    MOD_SRC_RESERVED_14    = 14,
    MOD_SRC_RESERVED_15    = 15
};

// Modulation destination indices
enum ModDest : uint8_t {
    MOD_DST_DRONE_PITCH     = 0,
    MOD_DST_DRONE_DETUNE    = 1,
    MOD_DST_FILTER_CUTOFF   = 2,
    MOD_DST_FILTER_RES      = 3,
    MOD_DST_FM_INDEX        = 4,
    MOD_DST_FM_RATIO_FINE   = 5,
    MOD_DST_GR_POS          = 6,
    MOD_DST_GR_DENS         = 7,
    MOD_DST_GR_SIZE         = 8,
    MOD_DST_GR_PITCH        = 9,
    MOD_DST_KS_DAMP         = 10,
    MOD_DST_FB_AMT          = 11,
    MOD_DST_DRONE_LFO_RATE  = 12,
    MOD_DST_DRONE_LFO_DEPTH = 13,
    MOD_DST_MASTER_VOL      = 14,
    MOD_DST_RESERVED_15     = 15
};

struct ModSlot {
    uint8_t src;      // ModSource
    uint8_t dst;      // ModDest
    int16_t amount;   // Q15: -32768..32767
    uint8_t curve;    // 0=linear, 1=exp, 2=log, 3=s-curve

    ModSlot() : src(0), dst(0), amount(0), curve(0) {}
    ModSlot(uint8_t s, uint8_t d, int16_t a, uint8_t c = 0)
        : src(s), dst(d), amount(a), curve(c) {}
};

} // namespace mdma