/**
 * FM Engine Implementation
 * Optimized for ESP32-S3 with DSP instructions
 */

#include "fm_engine.h"
#include <math.h>
#include <string.h>
#include <algorithm>

// ============================================================================
// FM Algorithms (DX7-style 4-op algorithms)
// ============================================================================

const FM_Algorithm FM_Engine::algorithms_[MAX_ALGORITHMS] = {
    // Algorithm 0: 4-op stack (classic DX7 algo 1)
    {0, "4-OP STACK", {{5,5},{0,5},{1,5},{2,5}}, 0x08},
    // Algorithm 1: 3-op stack + 1 parallel
    {1, "3+1 PARALLEL", {{5,5},{0,5},{1,5},{5,5}}, 0x0C},
    // Algorithm 2: 2+2 parallel stacks
    {2, "2+2 PARALLEL", {{5,5},{0,5},{5,5},{2,5}}, 0x0A},
    // Algorithm 3: 2-op stack + 2 parallel
    {3, "2+1+1 PAR", {{5,5},{0,5},{5,5},{5,5}}, 0x0E},
    // Algorithm 4: 4 parallel (additive)
    {4, "4 PARALLEL", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    // Algorithm 5: 4-op with feedback on op1
    {5, "4-OP FB OP1", {{4,5},{0,5},{1,5},{2,5}}, 0x08},
    // Algorithm 6: Dual 2-op with cross modulation
    {6, "DUAL 2-OP XMOD", {{5,5},{0,3},{5,5},{1,2}}, 0x0A},
    // Algorithm 7: Operator 4 modulates all others
    {7, "OP4 MOD ALL", {{3,5},{3,5},{3,5},{5,5}}, 0x0F},
    // Algorithm 8: Ring modulation pair
    {8, "RING MOD PAIR", {{5,5},{0,5},{5,5},{2,5}}, 0x0A},
    // Algorithm 9: Complex feedback loop
    {9, "FB LOOP", {{4,5},{0,3},{1,5},{2,1}}, 0x08},
    // Algorithm 10: FM + AM hybrid
    {10, "FM+AM HYBRID", {{5,5},{0,5},{1,3},{2,5}}, 0x0C},
    // Algorithm 11: Parallel pairs with cross
    {11, "PAR PAIRS X", {{5,5},{0,5},{5,5},{2,1}}, 0x0A},
    // Algorithm 12: Cascade 1->2->3->4
    {12, "CASCADE", {{5,5},{0,5},{1,5},{2,5}}, 0x08},
    // Algorithm 13: Two independent 2-op FM
    {13, "DUAL 2OP FM", {{5,5},{0,5},{5,5},{2,5}}, 0x0A},
    // Algorithm 14: Op1 self-feedback + parallel 3
    {14, "FB OP1 + 3PAR", {{4,5},{5,5},{5,5},{5,5}}, 0x0F},
    // Algorithm 15: All modulate each other (complex)
    {15, "ALL XMOD", {{3,2},{0,3},{1,0},{2,1}}, 0x0F},
    // Algorithms 16-31: User/custom algorithms
    {16, "USER 0", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {17, "USER 1", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {18, "USER 2", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {19, "USER 3", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {20, "USER 4", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {21, "USER 5", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {22, "USER 6", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {23, "USER 7", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {24, "USER 8", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {25, "USER 9", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {26, "USER 10", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {27, "USER 11", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {28, "USER 12", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {29, "USER 13", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {30, "USER 14", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
    {31, "USER 15", {{5,5},{5,5},{5,5},{5,5}}, 0x0F},
};

// ============================================================================
// Constructor / Destructor
// ============================================================================

FM_Engine::FM_Engine() {
    // Initialize engine params with defaults
    engine_params_ = {
        .master_volume = 100,
        .master_tuning = 64,
        .stereo_enabled = true,
        .reverb_send = 0,
        .chorus_send = 0,
        .pitch_bend_range = 2,
        .midi_thru = false
    };
    
    // Clear voice bank
    for (auto& voice : voice_bank_) {
        memset(&voice, 0, sizeof(Voice_Params));
        strcpy(voice.name, "INIT");
        voice.algorithm = 0;
        voice.polyphony = 1;
        voice.transpose = 64; // Middle C = 60, transpose 64 = no transpose
        for (auto& op : voice.ops) {
            op.freq_ratio = 0x10000; // 1.0
            op.total_level = 0;
            op.attack_rate = 31;
            op.decay1_rate = 31;
            op.decay2_rate = 31;
            op.sustain_level = 31;
            op.release_rate = 31;
            op.waveform = Waveform::SINE;
        }
    }
    
    // Clear voice states
    for (auto& vs : voice_states_) {
        vs.active = false;
    }
}

FM_Engine::~FM_Engine() {
    shutdown();
    
    // Free user wavetables
    for (int i = 0; i < 16; i++) {
        if (user_wavetables_[i]) {
            free(user_wavetables_[i]);
            user_wavetables_[i] = nullptr;
        }
    }
}

// ============================================================================
// Initialization
// ============================================================================

bool FM_Engine::begin() {
    Serial.println("[FM_ENGINE] Initializing...");
    
    initWavetables();
    initEnvelopeTables();
    
    // Set default LFO
    lfo_phase_inc_ = (q31_t)(0x100000000LL * 5.0 / SAMPLE_RATE); // 5 Hz default
    
    Serial.println("[FM_ENGINE] Initialized successfully");
    return true;
}

void FM_Engine::shutdown() {
    allNotesOff();
    Serial.println("[FM_ENGINE] Shutdown complete");
}

// ============================================================================
// Wavetable Generation
// ============================================================================

void FM_Engine::initWavetables() {
    // Sine table
    for (uint16_t i = 0; i < WAVETABLE_SIZE; i++) {
        float phase = 2.0f * M_PI * i / WAVETABLE_SIZE;
        sine_table_[i] = (q16_t)(sinf(phase) * 32767.0f);
    }
    
    // User wavetables initialized to null
    memset(user_wavetables_, 0, sizeof(user_wavetables_));
    memset(user_wavetable_sizes_, 0, sizeof(user_wavetable_sizes_));
}

void FM_Engine::initEnvelopeTables() {
    // Attack table (exponential)
    for (uint16_t i = 0; i < ENV_TABLE_SIZE; i++) {
        float x = (float)i / ENV_TABLE_SIZE;
        attack_table_[i] = (q16_t)((1.0f - expf(-6.0f * x)) * 32767.0f);
    }
    
    // Decay table (exponential)
    for (uint16_t i = 0; i < ENV_TABLE_SIZE; i++) {
        float x = (float)i / ENV_TABLE_SIZE;
        decay_table_[i] = (q16_t)(expf(-6.0f * x) * 32767.0f);
    }
}

// ============================================================================
// Audio Processing (Real-time critical - NO allocations, NO locks!)
// ============================================================================

void FM_Engine::processAudioBlock(int16_t* output_l, int16_t* output_r, uint16_t frames) {
    uint32_t start_cycles = ESP.getCycleCount();
    
    // Clear output buffers
    memset(output_l, 0, frames * sizeof(int16_t));
    if (output_r && engine_params_.stereo_enabled) {
        memset(output_r, 0, frames * sizeof(int16_t));
    }
    
    // Update LFO once per block
    updateLFO(frames);
    
    // Process each active voice
    for (int8_t v = 0; v < MAX_VOICES; v++) {
        Voice_State& vs = voice_states_[v];
        if (!vs.active) continue;
        
        const Voice_Params& vp = voice_bank_[vs.voice_id];
        const FM_Algorithm& algo = algorithms_[vp.algorithm];
        
        // Update envelopes for this voice
        updateEnvelopes(v, frames);
        
        // Compute each operator
        q16_t op_outputs[MAX_OPERATORS][BLOCK_SIZE];
        
        for (uint8_t op = 0; op < MAX_OPERATORS; op++) {
            computeOperator(v, op, op_outputs[op], frames);
        }
        
        // Mix operators according to algorithm output mask
        for (uint16_t f = 0; f < frames; f++) {
            q31_t sum = 0;
            for (uint8_t op = 0; op < MAX_OPERATORS; op++) {
                if (algo.output_ops & (1 << op)) {
                    sum += op_outputs[op][f];
                }
            }
            
            // Apply master volume and voice level
            sum = (sum * engine_params_.master_volume * vp.ops[0].total_level) >> 14;
            
            // Clamp and write
            int16_t sample = (sum > 32767) ? 32767 : (sum < -32768) ? -32768 : (int16_t)sum;
            output_l[f] = (output_l[f] + sample) > 32767 ? 32767 : 
                          (output_l[f] + sample) < -32768 ? -32768 : output_l[f] + sample;
            
            if (output_r && engine_params_.stereo_enabled) {
                // Simple stereo spread based on voice index
                int16_t sample_r = (v & 1) ? -sample : sample;
                output_r[f] = (output_r[f] + sample_r) > 32767 ? 32767 : 
                              (output_r[f] + sample_r) < -32768 ? -32768 : output_r[f] + sample_r;
            }
        }
    }
    
    // CPU monitoring
    audio_callback_cycles_ += ESP.getCycleCount() - start_cycles;
    audio_callback_count_++;
}

// ============================================================================
// Operator Computation
// ============================================================================

void FM_Engine::computeOperator(int8_t voice_idx, uint8_t op_idx, q16_t* output, uint16_t frames) {
    Voice_State& vs = voice_states_[voice_idx];
    const Voice_Params& vp = voice_bank_[vs.voice_id];
    const Operator_Params& op = vp.ops[op_idx];
    const FM_Algorithm& algo = algorithms_[vp.algorithm];
    
    q31_t phase = vs.phase[op_idx];
    q31_t phase_inc = vs.phase_inc[op_idx];
    
    // Get modulator inputs
    q16_t mod_input = 0;
    if (algo.connections[op_idx][0] < 4) {
        // Modulated by another operator
        // This is simplified - in reality would need previous operator's output
        // For now, using feedback path
    }
    
    // Self-feedback
    if (algo.connections[op_idx][0] == 4) {
        mod_input = (output[0] * op.feedback) >> 3; // Simplified
    }
    
    // External modulation (LFO, pitch env, etc.)
    q31_t total_phase_inc = phase_inc;
    if (op.lfo_sens > 0) {
        total_phase_inc += (lfo_value_ * op.lfo_sens) >> 4;
    }
    
    // Select wavetable
    q16_t* wavetable = sine_table_;
    uint16_t wt_size = WAVETABLE_SIZE;
    if (op.waveform >= Waveform::USER_WAVE_0 && op.waveform <= Waveform::USER_WAVE_MAX) {
        uint8_t wt_idx = (uint8_t)op.waveform - (uint8_t)Waveform::USER_WAVE_0;
        if (user_wavetables_[wt_idx]) {
            wavetable = user_wavetables_[wt_idx];
            wt_size = user_wavetable_sizes_[wt_idx];
        }
    }
    
    // Generate samples
    for (uint16_t f = 0; f < frames; f++) {
        // Phase accumulator
        phase += total_phase_inc;
        
        // Wavetable lookup with linear interpolation
        uint32_t index = (phase >> 16) & (wt_size - 1);
        uint32_t next_index = (index + 1) & (wt_size - 1);
        uint16_t frac = phase & 0xFFFF;
        
        q31_t sample = wavetable[index];
        sample += ((q31_t)(wavetable[next_index] - sample) * frac) >> 16;
        
        // Apply envelope
        sample = (sample * vs.env_level[op_idx]) >> 15;
        
        output[f] = (q16_t)sample;
    }
    
    vs.phase[op_idx] = phase;
}

// ============================================================================
// Envelope Processing
// ============================================================================

void FM_Engine::updateEnvelopes(int8_t voice_idx, uint16_t frames) {
    Voice_State& vs = voice_states_[voice_idx];
    const Voice_Params& vp = voice_bank_[vs.voice_id];
    
    for (uint8_t op = 0; op < MAX_OPERATORS; op++) {
        const Operator_Params& opp = vp.ops[op];
        
        switch (vs.env_stage[op]) {
            case 0: // Off
                vs.env_level[op] = 0;
                break;
                
            case 1: // Attack
                vs.env_counter[op] += frames;
                if (vs.env_counter[op] >= vs.env_target[op]) {
                    vs.env_stage[op] = 2; // Decay 1
                    vs.env_counter[op] = 0;
                    vs.env_level[op] = 32767; // Full level
                    // Setup decay target
                    vs.env_target[op] = (uint32_t)(opp.decay1_rate * 100); // Simplified
                    vs.env_increment[op] = -1; // Decaying
                } else {
                    // Exponential attack
                    float progress = (float)vs.env_counter[op] / vs.env_target[op];
                    vs.env_level[op] = (q16_t)(attack_table_[(uint16_t)(progress * ENV_TABLE_SIZE)]);
                }
                break;
                
            case 2: // Decay 1
                vs.env_counter[op] += frames;
                if (vs.env_level[op] <= (opp.sustain_level * 32767 / 63)) {
                    vs.env_stage[op] = 3; // Decay 2 / Sustain
                    vs.env_counter[op] = 0;
                } else {
                    vs.env_level[op] += vs.env_increment[op] * frames;
                }
                break;
                
            case 3: // Decay 2 / Sustain
                // Hold at sustain level
                vs.env_level[op] = (opp.sustain_level * 32767 / 63);
                break;
                
            case 4: // Sustain (same as 3 for now)
                vs.env_level[op] = (opp.sustain_level * 32767 / 63);
                break;
                
            case 5: // Release
                vs.env_counter[op] += frames;
                if (vs.env_level[op] <= 0) {
                    vs.env_stage[op] = 0;
                    vs.env_level[op] = 0;
                    vs.active = false; // Voice done
                } else {
                    vs.env_level[op] -= (opp.release_rate * frames) >> 4;
                }
                break;
        }
    }
}

// ============================================================================
// LFO Processing
// ============================================================================

void FM_Engine::updateLFO(uint16_t frames) {
    lfo_phase_ += lfo_phase_inc_ * frames;
    // Simple triangle LFO
    uint32_t phase_idx = (lfo_phase_ >> 16) & 0xFFFF;
    if (phase_idx < 32768) {
        lfo_value_ = (q16_t)((phase_idx * 65535) / 32768);
    } else {
        lfo_value_ = (q16_t)(((65535 - phase_idx) * 65535) / 32768);
    }
}

// ============================================================================
// Note Handling
// ============================================================================

void FM_Engine::noteOn(uint8_t channel, uint8_t note, uint8_t velocity) {
    if (velocity == 0) {
        noteOff(channel, note);
        return;
    }
    
    // Find voice for this channel (use voice 0 for now, polyphony handled by allocation)
    int8_t voice_idx = allocateVoice(channel, note, velocity);
    if (voice_idx < 0) return;
    
    Voice_State& vs = voice_states_[voice_idx];
    const Voice_Params& vp = voice_bank_[vs.voice_id];
    
    // Initialize voice state
    vs.active = true;
    vs.channel = channel;
    vs.note = note;
    vs.velocity = velocity;
    
    // Calculate phase increments for each operator
    int16_t pitch_bend = 0; // Would come from MIDI handler
    for (uint8_t op = 0; op < MAX_OPERATORS; op++) {
        vs.phase_inc[op] = calcPhaseIncrement(note, vp.ops[op].detune, vp.ops[op].freq_ratio, pitch_bend);
        vs.phase[op] = 0;
        
        // Start envelope
        vs.env_stage[op] = 1; // Attack
        vs.env_counter[op] = 0;
        vs.env_target[op] = (uint32_t)(vp.ops[op].attack_rate * 100); // Simplified
        vs.env_level[op] = 0;
    }
    
    Serial.printf("[FM_ENGINE] NoteOn ch=%d note=%d vel=%d voice=%d\n", channel, note, velocity, voice_idx);
}

void FM_Engine::noteOff(uint8_t channel, uint8_t note) {
    int8_t voice_idx = findVoice(channel, note);
    if (voice_idx < 0) return;
    
    Voice_State& vs = voice_states_[voice_idx];
    
    // Start release on all operators
    for (uint8_t op = 0; op < MAX_OPERATORS; op++) {
        if (vs.env_stage[op] != 0) {
            vs.env_stage[op] = 5; // Release
            vs.env_counter[op] = 0;
        }
    }
    
    Serial.printf("[FM_ENGINE] NoteOff ch=%d note=%d voice=%d\n", channel, note, voice_idx);
}

void FM_Engine::allNotesOff(uint8_t channel) {
    for (int8_t v = 0; v < MAX_VOICES; v++) {
        Voice_State& vs = voice_states_[v];
        if (vs.active && (channel == 0xFF || vs.channel == channel)) {
            for (uint8_t op = 0; op < MAX_OPERATORS; op++) {
                if (vs.env_stage[op] != 0) {
                    vs.env_stage[op] = 5; // Release
                    vs.env_counter[op] = 0;
                }
            }
        }
    }
}

// ============================================================================
// Control Changes
// ============================================================================

void FM_Engine::handleCC(uint8_t channel, uint8_t cc, uint8_t value) {
    // Standard MIDI CC mapping for FM parameters
    switch (cc) {
        case 1:   // Modulation wheel -> LFO depth
            // Map to LFO PM depth
            break;
        case 7:   // Volume
            engine_params_.master_volume = value;
            break;
        case 10:  // Pan
            // Stereo positioning
            break;
        case 74:  // Brightness -> Filter cutoff (map to operator level)
            break;
        case 91:  // Reverb send
            engine_params_.reverb_send = value;
            break;
        case 93:  // Chorus send
            engine_params_.chorus_send = value;
            break;
        case 121: // Reset all controllers
            // Reset CCs
            break;
        case 123: // All notes off
            allNotesOff(channel);
            break;
    }
}

void FM_Engine::handlePitchBend(uint8_t channel, int16_t value) {
    // Update pitch bend for active voices on this channel
    // Value is -8192 to +8191 (14-bit)
    for (int8_t v = 0; v < MAX_VOICES; v++) {
        if (voice_states_[v].active && voice_states_[v].channel == channel) {
            // Recalculate phase increments with pitch bend
            // Implementation would go here
        }
    }
}

void FM_Engine::handleChannelPressure(uint8_t channel, uint8_t pressure) {
    // Aftertouch - could modulate LFO depth or operator levels
}

void FM_Engine::handlePolyPressure(uint8_t channel, uint8_t note, uint8_t pressure) {
    // Polyphonic aftertouch
}

// ============================================================================
// Program Change
// ============================================================================

void FM_Engine::programChange(uint8_t channel, uint8_t program) {
    // Load voice from preset bank
    // For now, just select voice bank entry
    // In practice, would map program to voice preset
}

// ============================================================================
// Parameter Access
// ============================================================================

void FM_Engine::setVoiceParams(uint8_t voice_id, const Voice_Params& params) {
    if (voice_id < 128) {
        voice_bank_[voice_id] = params;
    }
}

const Voice_Params& FM_Engine::getVoiceParams(uint8_t voice_id) const {
    static Voice_Params empty;
    if (voice_id < 128) return voice_bank_[voice_id];
    return empty;
}

void FM_Engine::setEngineParams(const Engine_Params& params) {
    engine_params_ = params;
}

const Engine_Params& FM_Engine::getEngineParams() const {
    return engine_params_;
}

// ============================================================================
// Preset Management (stub - would use SPIFFS/LittleFS)
// ============================================================================

bool FM_Engine::loadPresets(const char* path) {
    // TODO: Load from SPIFFS
    Serial.printf("[FM_ENGINE] Loading presets from %s\n", path);
    return true;
}

bool FM_Engine::savePresets(const char* path) {
    // TODO: Save to SPIFFS
    Serial.printf("[FM_ENGINE] Saving presets to %s\n", path);
    return true;
}

bool FM_Engine::loadPreset(uint8_t slot, const char* filename) {
    return true;
}

bool FM_Engine::savePreset(uint8_t slot, const char* filename) {
    return true;
}

void FM_Engine::clearPresets() {
    memset(voice_bank_, 0, sizeof(voice_bank_));
}

uint8_t FM_Engine::getNumPresets() const {
    return 128;
}

const char* FM_Engine::getPresetName(uint8_t slot) const {
    return voice_bank_[slot].name;
}

// ============================================================================
// Runtime Update
// ============================================================================

void FM_Engine::update(uint32_t now_ms) {
    // Periodic tasks: parameter smoothing, etc.
    static uint32_t last_cpu_report = 0;
    if (now_ms - last_cpu_report > 5000) {
        float cpu = getCPULoad();
        Serial.printf("[FM_ENGINE] CPU Load: %.1f%%\n", cpu);
        last_cpu_report = now_ms;
    }
}

// ============================================================================
// Voice Allocation
// ============================================================================

int8_t FM_Engine::allocateVoice(uint8_t channel, uint8_t note, uint8_t velocity) {
    // Find free voice
    for (int8_t v = 0; v < MAX_VOICES; v++) {
        if (!voice_states_[v].active) {
            voice_states_[v].voice_id = channel % 128; // Simple mapping
            return v;
        }
    }
    
    // Voice stealing: find oldest release or lowest priority
    return stealVoice(channel, note, velocity);
}

int8_t FM_Engine::stealVoice(uint8_t channel, uint8_t note, uint8_t velocity) {
    // Simple: steal first active voice
    for (int8_t v = 0; v < MAX_VOICES; v++) {
        if (voice_states_[v].active) {
            // Force release
            for (uint8_t op = 0; op < MAX_OPERATORS; op++) {
                voice_states_[v].env_stage[op] = 5; // Release
            }
            voice_states_[v].voice_id = channel % 128;
            return v;
        }
    }
    return -1;
}

void FM_Engine::releaseVoice(int8_t voice_idx) {
    if (voice_idx >= 0 && voice_idx < MAX_VOICES) {
        voice_states_[voice_idx].active = false;
    }
}

int8_t FM_Engine::findVoice(uint8_t channel, uint8_t note) const {
    for (int8_t v = 0; v < MAX_VOICES; v++) {
        if (voice_states_[v].active && voice_states_[v].channel == channel && voice_states_[v].note == note) {
            return v;
        }
    }
    return -1;
}

// ============================================================================
// Getters
// ============================================================================

uint8_t FM_Engine::getActiveVoiceCount() const {
    uint8_t count = 0;
    for (int8_t v = 0; v < MAX_VOICES; v++) {
        if (voice_states_[v].active) count++;
    }
    return count;
}

float FM_Engine::getCPULoad() const {
    if (audio_callback_count_ == 0) return 0.0f;
    
    uint32_t avg_cycles = audio_callback_cycles_ / audio_callback_count_;
    uint32_t cycles_per_block = (F_CPU / SAMPLE_RATE) * BLOCK_SIZE;
    return (float)avg_cycles / cycles_per_block * 100.0f;
}

// ============================================================================
// Algorithm Access
// ============================================================================

const FM_Algorithm* FM_Engine::getAlgorithm(uint8_t id) {
    if (id < MAX_ALGORITHMS) return &algorithms_[id];
    return &algorithms_[0];
}

const FM_Algorithm* FM_Engine::getAlgorithms(uint8_t& count) {
    count = MAX_ALGORITHMS;
    return algorithms_;
}

// ============================================================================
// UI Helper Methods
// ============================================================================

uint8_t FM_Engine::getCurrentAlgorithm() const {
    // Return the algorithm of the first voice (or default voice 0)
    return voice_bank_[0].algorithm;
}

void FM_Engine::setAlgorithm(uint8_t algo) {
    if (algo >= MAX_ALGORITHMS) algo = 0;
    // Update all voice presets (or just the current one)
    for (auto& voice : voice_bank_) {
        voice.algorithm = algo;
    }
}

void FM_Engine::setOpParam(uint8_t op, const char* param, float value) {
    if (op >= MAX_OPERATORS) return;
    
    Operator_Params& o = voice_bank_[0].ops[op];
    
    if (strcmp(param, "ratio") == 0) {
        o.freq_ratio = (q16_t)(value * 65536.0f);
    } else if (strcmp(param, "level") == 0) {
        o.total_level = (uint8_t)constrain(value, 0, 127);
    } else if (strcmp(param, "attack") == 0) {
        o.attack_rate = (uint8_t)constrain(value, 0, 63);
    } else if (strcmp(param, "decay") == 0) {
        o.decay1_rate = (uint8_t)constrain(value, 0, 63);
    } else if (strcmp(param, "sustain") == 0) {
        o.sustain_level = (uint8_t)constrain(value, 0, 63);
    } else if (strcmp(param, "release") == 0) {
        o.release_rate = (uint8_t)constrain(value, 0, 63);
    } else if (strcmp(param, "wave") == 0) {
        o.waveform = (Waveform)(uint8_t)constrain(value, 0, 31);
    } else if (strcmp(param, "feedback") == 0) {
        o.feedback = (uint8_t)constrain(value, 0, 7);
    } else if (strcmp(param, "detune") == 0) {
        o.detune = (int8_t)constrain(value, -7, 7);
    }
}

// ============================================================================
// Frequency Calculation
// ============================================================================

q31_t FM_Engine::calcPhaseIncrement(uint8_t note, int8_t detune, q16_t freq_ratio, int16_t pitch_bend) const {
    // Base frequency for MIDI note (A4 = 440Hz = note 69)
    float freq = 440.0f * powf(2.0f, (note - 69 + engine_params_.master_tuning / 128.0f) / 12.0f);
    
    // Apply detune (-7 to +7, ~1 cent per step)
    freq *= powf(2.0f, detune / 1200.0f);
    
    // Apply freq ratio
    freq *= (float)freq_ratio / 65536.0f;
    
    // Apply pitch bend
    if (pitch_bend != 0) {
        float bend_semitones = (float)pitch_bend / 8192.0f * engine_params_.pitch_bend_range;
        freq *= powf(2.0f, bend_semitones / 12.0f);
    }
    
    // Convert to phase increment (Q16.16 fixed point)
    // phase_inc = freq * 2^32 / sample_rate
    return (q31_t)((freq * 4294967296.0) / SAMPLE_RATE);
}