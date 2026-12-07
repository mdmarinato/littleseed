#pragma once

#include <cstdint>
#include <cstring>
#include "Fm4.h"
#include "Karplus.h"
#include "Drone.h"
#include "Granular.h"
#include "BytebeatCompiler.h"
#include "../music/Sequencer.h"
#include "../music/Scales.h"
#include "../control/ModMatrix.h"
#include "../dsp/Svf.h"
#include "../dsp/Lfo.h"
#include "../dsp/Limiter.h"
#include "../dsp/DcBlock.h"
#include "../Event.h"
#include "../Fixed.h"

namespace mdma {

struct EngineParams {
    // Master
    float master_volume = 0.8f;
    float master_tune = 0.0f; // semitones

    // Voice levels
    float fm_level = 1.0f;
    float drone_level = 1.0f;
    float ks_level = 1.0f;
    float bytebeat_level = 1.0f;
    float granular_level = 1.0f;

    // Routing
    bool fm_to_granular = true;
    bool drone_to_granular = true;
    bool ks_to_granular = true;
    bool bytebeat_to_granular = true;
    bool engine_to_granular = true;

    // Master filter
    float master_cutoff = 20000.0f;
    float master_res = 0.5f;

    // Global modulation
    float global_mod_index = 1.0f;
};

class Engine {
public:
    Engine() : params_(), mod_matrix_(), fm_engine_(), ks_engine_(), drone_engine_(),
               granular_engine_(), bytebeat_compiler_(), bytebeat_vm_(),
               master_filter_(), master_limiter_(), dc_block_(),
               lfo1_(), lfo2_(), sample_rate_(22050),
               mod_sources_(), mod_dests_(), bb_mod_value_(0) {}

    void init(uint32_t sample_rate = 22050) {
        sample_rate_ = sample_rate;

        fm_engine_.set_sample_rate(sample_rate);
        ks_engine_.set_sample_rate(sample_rate);
        drone_engine_.set_sample_rate(sample_rate);
        granular_engine_.init(2); // 2 seconds max
        granular_engine_.set_sample_rate(sample_rate);

        master_filter_.set_cutoff(params_.master_cutoff, sample_rate);
        master_filter_.set_resonance(params_.master_res);
        master_filter_.set_type(SvfType::Lowpass);

        master_limiter_.set_sample_rate(sample_rate);
        master_limiter_.set_threshold(-3.0f); // -3 dB
        master_limiter_.set_knee(6.0f);

        dc_block_.set_sample_rate(sample_rate);

        lfo1_.set_rate(0.1f, sample_rate);
        lfo1_.set_shape(LfoShape::Sine);
        lfo1_.set_depth(1.0f);

        lfo2_.set_rate(1.0f, sample_rate);
        lfo2_.set_shape(LfoShape::Triangle);
        lfo2_.set_depth(0.5f);

        // Clear modulation arrays
        for (int i = 0; i < 16; ++i) {
            mod_sources_[i] = 0;
            mod_dests_[i] = 0;
        }
    }

    void set_params(const EngineParams& p) { params_ = p; update_routing(); }

    void set_sample_rate(uint32_t sr) { init(sr); }

    // Synth engine access
    FmEngine& fm() { return fm_engine_; }
    KarplusEngine& ks() { return ks_engine_; }
    DroneEngine& drone() { return drone_engine_; }
    GranularEngine& granular() { return granular_engine_; }
    BytebeatVm& bytebeat() { return bytebeat_vm_; }
    BytebeatCompiler& bytebeat_compiler() { return bytebeat_compiler_; }

    ModMatrix& mod_matrix() { return mod_matrix_; }

    // Master controls
    void set_master_volume(float v) { params_.master_volume = clamp_float(v, 0.0f, 1.0f); }
    void set_master_tune(float semitones) { params_.master_tune = clamp_float(semitones, -12.0f, 12.0f); }

    void set_fm_level(float v) { params_.fm_level = clamp_float(v, 0.0f, 2.0f); }
    void set_drone_level(float v) { params_.drone_level = clamp_float(v, 0.0f, 2.0f); }
    void set_ks_level(float v) { params_.ks_level = clamp_float(v, 0.0f, 2.0f); }
    void set_bytebeat_level(float v) { params_.bytebeat_level = clamp_float(v, 0.0f, 2.0f); }
    void set_granular_level(float v) { params_.granular_level = clamp_float(v, 0.0f, 2.0f); }

    void set_master_filter(float cutoff, float res) {
        params_.master_cutoff = clamp_float(cutoff, 20.0f, 20000.0f);
        params_.master_res = clamp_float(res, 0.1f, 20.0f);
        master_filter_.set_cutoff(params_.master_cutoff, sample_rate_);
        master_filter_.set_resonance(params_.master_res);
    }

    void set_global_mod_index(float idx) {
        params_.global_mod_index = clamp_float(idx, 0.0f, 4.0f);
        fm_engine_.set_global_index(idx);
    }

    // Granular routing
    void set_granular_source(GrainSource src) { granular_engine_.set_source(src); }
    void set_granular_recording(bool rec) { granular_engine_.set_recording(rec); }
    void set_granular_freeze(bool freeze) { granular_engine_.set_freeze(freeze); }

    // Bytebeat
    bool compile_bytebeat(const char* expr) {
        return bytebeat_compiler_.compile(expr);
    }
    void load_bytebeat() {
        bytebeat_vm_.set_tokens(bytebeat_compiler_.get_tokens(), bytebeat_compiler_.get_token_count());
        bytebeat_vm_.set_sample_rate(sample_rate_);
    }
    void set_bytebeat_vars(int32_t a, int32_t b, int32_t c, int32_t d) {
        bytebeat_vm_.set_variables(a, b, c, d);
    }

    // LFOs
    void set_lfo1(float hz, LfoShape shape, float depth) {
        lfo1_.set_rate(hz, sample_rate_);
        lfo1_.set_shape(shape);
        lfo1_.set_depth(depth);
    }
    void set_lfo2(float hz, LfoShape shape, float depth) {
        lfo2_.set_rate(hz, sample_rate_);
        lfo2_.set_shape(shape);
        lfo2_.set_depth(depth);
    }

    // Modulation sources (called from UI/core 0)
    void set_mod_source(uint8_t idx, float val) {
        if (idx < 16) mod_sources_[idx] = static_cast<int16_t>(clamp_float(val, -1.0f, 1.0f) * 32767.0f);
    }

    // Get modulation destination value (for UI display)
    float get_mod_dest(uint8_t idx) const {
        if (idx < 16) return mod_dests_[idx] / 32768.0f;
        return 0;
    }

    // Process audio block (called from audio task)
    // input: mic input block (128 samples, int16)
    // output: output block (128 samples, int16)
    void process_block(const int16_t* mic_input, int16_t* output, size_t n) {
        // Convert mic input to Q16.16
        static q16_16 mic_q16[128];
        for (size_t i = 0; i < n; ++i) {
            mic_q16[i] = static_cast<q16_16>(mic_input[i] << 8);
        }

        // Process bytebeat (generates its own block)
        static q16_16 bb_block[128];
        bytebeat_vm_.process_block(bb_block, n);
        bb_mod_value_ = bytebeat_vm_.get_mod_value();

        // Update modulation sources from LFOs and bytebeat
        mod_sources_[MOD_SRC_LFO1] = static_cast<int16_t>(q16_to_float(lfo1_.process()) * 32767.0f);
        mod_sources_[MOD_SRC_LFO2] = static_cast<int16_t>(q16_to_float(lfo2_.process()) * 32767.0f);
        mod_sources_[MOD_SRC_BYTEBEAT] = static_cast<int16_t>(bb_mod_value_ * 32767.0f);

        // Process modulation matrix
        mod_matrix_.process(mod_sources_, mod_dests_);

        // Apply modulation destinations to engines
        apply_modulation();

        // Generate audio from each engine
        static q16_16 fm_block[128];
        static q16_16 ks_block[128];
        static q16_16 drone_block[128];
        static q16_16 grain_block[128];

        fm_engine_.process_block(fm_block, n);
        ks_engine_.process_block(ks_block, n);
        drone_engine_.process_block(drone_block, n);
        granular_engine_.process_block(mic_q16, grain_block, n); // Pass mic for recording

        // Mix engines
        static q16_16 mix_block[128];
        for (size_t i = 0; i < n; ++i) {
            q16_16 sum = 0;
            sum += q16_mul(fm_block[i], float_to_q16(params_.fm_level));
            sum += q16_mul(ks_block[i], float_to_q16(params_.ks_level));
            sum += q16_mul(drone_block[i], float_to_q16(params_.drone_level));
            sum += q16_mul(bb_block[i], float_to_q16(params_.bytebeat_level));
            sum += q16_mul(grain_block[i], float_to_q16(params_.granular_level));

            // Master volume
            sum = q16_mul(sum, float_to_q16(params_.master_volume));

            mix_block[i] = sum;
        }

        // Master filter
        master_filter_.process_block(mix_block, mix_block, n);

        // DC block
        dc_block_.process_block_inplace(mix_block, n);

        // Limiter
        master_limiter_.process_block_inplace(mix_block, n);

        // Convert to int16 output
        for (size_t i = 0; i < n; ++i) {
            int32_t sample = mix_block[i] >> 8; // Q16.16 to int16
            if (sample > 32767) sample = 32767;
            if (sample < -32768) sample = -32768;
            output[i] = static_cast<int16_t>(sample);
        }
    }

    // Event handling (from UI/sequencer/sync)
    void handle_event(const Event& ev) {
        switch (ev.type) {
            case EvType::NoteOn:
                fm_engine_.note_on(ev.b, ev.c);
                ks_engine_.note_on(ev.b, ev.c);
                drone_engine_.note_on(ev.b, ev.c);
                break;
            case EvType::NoteOff:
                fm_engine_.note_off(ev.b);
                ks_engine_.note_off(ev.b);
                drone_engine_.note_off();
                break;
            case EvType::Panic:
                fm_engine_.all_notes_off();
                ks_engine_.all_notes_off();
                drone_engine_.note_off();
                granular_engine_.clear_buffer();
                break;
            case EvType::SetParam:
                // Handle parameter changes
                break;
            case EvType::GrainFreeze:
                granular_engine_.set_freeze(ev.a != 0);
                break;
            case EvType::GrainRecord:
                granular_engine_.set_recording(ev.a != 0);
                break;
            case EvType::SetModSlot:
                mod_matrix_.set_slot(ev.a, ev.b, static_cast<int16_t>(ev.c), ev.c >> 16);
                break;
            case EvType::BbLoad:
                load_bytebeat();
                break;
        }
    }

    // Get engine stats for display
    size_t get_active_fm_voices() const { return fm_engine_.active_voice_count(); }
    size_t get_active_ks_voices() const { return 0; } // TODO
    bool is_drone_active() const { return true; } // Drone is always on
    float get_granular_buffer_usage() const {
        return static_cast<float>(granular_engine_.get_write_pos()) / granular_engine_.get_buffer_size();
    }
    float get_master_level_db() const { return master_limiter_.get_envelope_db(); }

private:
    void update_routing() {
        // Update granular engine routing based on params
        // For now, granular records from mic or engine output
    }

    void apply_modulation() {
        // Apply modulation destinations
        // MOD_DST_DRONE_PITCH -> drone pitch
        // MOD_DST_DRONE_DETUNE -> drone detune
        // MOD_DST_FILTER_CUTOFF -> master filter cutoff
        // MOD_DST_FILTER_RES -> master filter res
        // MOD_DST_FM_INDEX -> FM global index
        // MOD_DST_FM_RATIO_FINE -> FM operator fine ratio
        // MOD_DST_GR_POS -> granular position
        // MOD_DST_GR_DENS -> granular density
        // MOD_DST_GR_SIZE -> granular size
        // MOD_DST_GR_PITCH -> granular pitch
        // MOD_DST_KS_DAMP -> Karplus damping
        // MOD_DST_FB_AMT -> feedback amount
        // MOD_DST_DRONE_LFO_RATE -> drone LFO rate
        // MOD_DST_DRONE_LFO_DEPTH -> drone LFO depth
        // MOD_DST_MASTER_VOL -> master volume

        float master_vol = params_.master_volume;
        if (mod_dests_[MOD_DST_MASTER_VOL] != 0) {
            master_vol *= 1.0f + mod_dests_[MOD_DST_MASTER_VOL] / 32768.0f;
            master_vol = clamp_float(master_vol, 0.0f, 2.0f);
        }
        // Note: actual application would be in process_block for sample-accurate modulation
        // This is simplified - real implementation applies in process_block
    }

    inline float clamp_float(float v, float min_v, float max_v) {
        return v < min_v ? min_v : (v > max_v ? max_v : v);
    }

    EngineParams params_;
    ModMatrix mod_matrix_;

    FmEngine fm_engine_;
    KarplusEngine ks_engine_;
    DroneEngine drone_engine_;
    GranularEngine granular_engine_;
    BytebeatCompiler bytebeat_compiler_;
    BytebeatVm bytebeat_vm_;

    Svf master_filter_;
    Limiter master_limiter_;
    DcBlock dc_block_;

    Lfo lfo1_;
    Lfo lfo2_;

    uint32_t sample_rate_;

    // Modulation system
    int16_t mod_sources_[16];
    int16_t mod_dests_[16];
    float bb_mod_value_;
};

} // namespace mdma