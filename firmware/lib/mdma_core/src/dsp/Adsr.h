#pragma once

#include <cstdint>
#include "../Fixed.h"

namespace mdma {

enum class AdsrStage : uint8_t {
    Idle,
    Attack,
    Decay,
    Sustain,
    Release
};

struct AdsrParams {
    float attack_ms  = 10.0f;   // 0..10000 ms
    float decay_ms   = 100.0f;  // 0..10000 ms
    float sustain    = 0.7f;    // 0..1
    float release_ms = 200.0f;  // 0..10000 ms

    AdsrParams() = default;
    AdsrParams(float a, float d, float s, float r)
        : attack_ms(a), decay_ms(d), sustain(s), release_ms(r) {}
};

class Adsr {
public:
    Adsr(uint32_t sample_rate = 22050) : sample_rate_(sample_rate) {
        set_params(AdsrParams());
    }

    void set_sample_rate(uint32_t sr) { sample_rate_ = sr; update_rates(); }

    void set_params(const AdsrParams& p) {
        params_ = p;
        update_rates();
    }

    void set_attack(float ms)  { params_.attack_ms = ms; update_rates(); }
    void set_decay(float ms)   { params_.decay_ms = ms; update_rates(); }
    void set_sustain(float s)  { params_.sustain = clamp_float(s, 0.0f, 1.0f); }
    void set_release(float ms) { params_.release_ms = ms; update_rates(); }

    void note_on() {
        stage_ = AdsrStage::Attack;
        level_ = 0;
    }

    void note_off() {
        if (stage_ != AdsrStage::Idle && stage_ != AdsrStage::Release) {
            stage_ = AdsrStage::Release;
        }
    }

    void reset() {
        stage_ = AdsrStage::Idle;
        level_ = 0;
    }

    bool is_active() const { return stage_ != AdsrStage::Idle; }
    AdsrStage get_stage() const { return stage_; }

    // Process one sample, returns Q16.16 level 0..1
    q16_16 process() {
        switch (stage_) {
            case AdsrStage::Attack:
                level_ += attack_inc_;
                if (level_ >= Q16_ONE) {
                    level_ = Q16_ONE;
                    stage_ = (params_.decay_ms > 0) ? AdsrStage::Decay : AdsrStage::Sustain;
                }
                break;

            case AdsrStage::Decay: {
                q16_16 target = float_to_q16(params_.sustain);
                level_ -= decay_inc_;
                if (level_ <= target) {
                    level_ = target;
                    stage_ = AdsrStage::Sustain;
                }
                break;
            }

            case AdsrStage::Sustain:
                level_ = float_to_q16(params_.sustain);
                break;

            case AdsrStage::Release:
                level_ -= release_inc_;
                if (level_ <= 0) {
                    level_ = 0;
                    stage_ = AdsrStage::Idle;
                }
                break;

            case AdsrStage::Idle:
            default:
                level_ = 0;
                break;
        }
        return level_;
    }

    // Process block
    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            output[i] = process();
        }
    }

    // Get current level (0..1 float)
    float get_level() const {
        return q16_to_float(level_);
    }

private:
    void update_rates() {
        uint32_t sr = sample_rate_;
        attack_inc_  = (params_.attack_ms > 0)  ? float_to_q16(1000.0f / (params_.attack_ms  * sr)) : Q16_ONE;
        decay_inc_   = (params_.decay_ms > 0)   ? float_to_q16(1000.0f / (params_.decay_ms   * sr)) : Q16_ONE;
        release_inc_ = (params_.release_ms > 0) ? float_to_q16(1000.0f / (params_.release_ms * sr)) : Q16_ONE;
    }

    uint32_t sample_rate_;
    AdsrParams params_;
    AdsrStage stage_ = AdsrStage::Idle;
    q16_16 level_ = 0;
    q16_16 attack_inc_ = Q16_ONE;
    q16_16 decay_inc_ = Q16_ONE;
    q16_16 release_inc_ = Q16_ONE;
};

} // namespace mdma