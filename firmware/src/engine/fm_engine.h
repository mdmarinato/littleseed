/**
 * FM Engine - Core FM Synthesis for CARDPUTER ADV
 * 
 * 4-operator FM synthesis with DX7-style algorithms
 * Optimized for ESP32-S3 with DSP extensions
 */

#ifndef FM_ENGINE_H
#define FM_ENGINE_H

#include <Arduino.h>
#include <vector>
#include <array>
#include <functional>

// Fixed-point types for DSP (Q16.16)
using q16_t = int32_t;
using q31_t = int32_t;

// Constants
constexpr uint8_t MAX_VOICES = 16;
constexpr uint8_t MAX_OPERATORS = 4;
constexpr uint8_t MAX_ALGORITHMS = 32;
constexpr uint8_t MAX_CHANNELS = 16;
constexpr uint16_t SAMPLE_RATE = 44100;
constexpr uint16_t BLOCK_SIZE = 256;

// Operator waveform types
enum class Waveform : uint8_t {
    SINE = 0,
    HALF_SINE,
    ABS_SINE,
    PULSE_25,
    PULSE_50,
    PULSE_75,
    SAW,
    TRIANGLE,
    NOISE,
    USER_WAVE_0 = 16,  // User wavetables start at 16
    USER_WAVE_MAX = 31
};

// FM Algorithm (operator interconnection)
struct FM_Algorithm {
    uint8_t id;
    char name[16];
    // Connection matrix: [op][input] = source operator (0-3 = ops, 4 = self-feedback, 5 = external)
    uint8_t connections[MAX_OPERATORS][2];
    uint8_t output_ops;  // Bitmask of operators that go to output
};

// Operator parameters
struct Operator_Params {
    // Frequency
    q16_t freq_ratio;        // Ratio to base freq (Q16.16, 1.0 = 0x10000)
    int8_t detune;           // -7 to +7
    bool fixed_freq;         // Fixed frequency mode
    uint16_t fixed_freq_hz;  // Fixed frequency in Hz
    
    // Envelope (ADSSR - Attack, Decay, Sustain, Sustain2, Release)
    uint8_t attack_rate;     // 0-63
    uint8_t decay1_rate;     // 0-63
    uint8_t decay2_rate;     // 0-63 (DX7 style: D2R)
    uint8_t sustain_level;   // 0-63
    uint8_t release_rate;    // 0-63
    
    // Level & Scaling
    uint8_t total_level;     // 0-127 (output level)
    uint8_t key_scale;       // Keyboard scaling 0-3
    uint8_t amp_mod_sens;    // AM sensitivity 0-3
    bool key_velocity;       // Key velocity sensitivity
    
    // Waveform
    Waveform waveform;       // Waveform selector
    uint8_t feedback;        // Self-feedback 0-7
    
    // LFO/Modulation
    uint8_t lfo_sens;        // LFO pitch modulation sensitivity
    uint8_t pitch_env_sens;  // Pitch envelope sensitivity
};

// Voice parameters (4 operators + common)
struct Voice_Params {
    char name[16];
    uint8_t algorithm;       // 0-31
    uint8_t feedback;        // Algorithm feedback 0-7
    uint8_t lfo_speed;       // LFO speed 0-63
    uint8_t lfo_delay;       // LFO delay 0-63
    uint8_t lfo_pm_depth;    // LFO pitch mod depth
    uint8_t lfo_am_depth;    // LFO amp mod depth
    uint8_t pitch_env_rate[4]; // Pitch envelope rates
    uint8_t pitch_env_level[4]; // Pitch envelope levels
    uint8_t transpose;       // -24 to +24 semitones
    uint8_t polyphony;       // 1-16 (max voices per note)
    Operator_Params ops[MAX_OPERATORS];
};

// Voice state (runtime)
struct Voice_State {
    bool active = false;
    uint8_t channel = 0;
    uint8_t note = 0;
    uint8_t velocity = 0;
    uint8_t voice_id = 0;
    q31_t phase[MAX_OPERATORS] = {0};
    q31_t phase_inc[MAX_OPERATORS] = {0};
    // Envelope state per operator
    uint8_t env_stage[MAX_OPERATORS] = {0}; // 0=off, 1=attack, 2=decay1, 3=decay2, 4=sustain, 5=release
    q16_t env_level[MAX_OPERATORS] = {0};
    uint32_t env_counter[MAX_OPERATORS] = {0};
    uint32_t env_target[MAX_OPERATORS] = {0};
    int8_t env_increment[MAX_OPERATORS] = {0};
};

// Global engine parameters
struct Engine_Params {
    uint8_t master_volume;      // 0-127
    uint8_t master_tuning;      // 0-127 (cents offset from A440)
    bool stereo_enabled;        // Stereo output
    uint8_t reverb_send;        // Global reverb send
    uint8_t chorus_send;        // Global chorus send
    int8_t pitch_bend_range;    // +/- semitones
    bool midi_thru;             // Pass MIDI through
};

class FM_Engine {
public:
    FM_Engine();
    ~FM_Engine();
    
    // Initialization
    bool begin();
    void shutdown();
    
    // Audio callback (called from I2S DMA interrupt context - MUST be fast!)
    void processAudioBlock(int16_t* output_l, int16_t* output_r, uint16_t frames);
    
    // Note handling
    void noteOn(uint8_t channel, uint8_t note, uint8_t velocity);
    void noteOff(uint8_t channel, uint8_t note);
    void allNotesOff(uint8_t channel = 0xFF);
    
    // Control changes
    void handleCC(uint8_t channel, uint8_t cc, uint8_t value);
    void handlePitchBend(uint8_t channel, int16_t value);
    void handleChannelPressure(uint8_t channel, uint8_t pressure);
    void handlePolyPressure(uint8_t channel, uint8_t note, uint8_t pressure);
    
    // Program change
    void programChange(uint8_t channel, uint8_t program);
    
    // Parameter access
    void setVoiceParams(uint8_t voice_id, const Voice_Params& params);
    const Voice_Params& getVoiceParams(uint8_t voice_id) const;
    void setEngineParams(const Engine_Params& params);
    const Engine_Params& getEngineParams() const;
    
    // Preset management
    bool loadPresets(const char* path);
    bool savePresets(const char* path);
    bool loadPreset(uint8_t slot, const char* filename);
    bool savePreset(uint8_t slot, const char* filename);
    void clearPresets();
    uint8_t getNumPresets() const;
    const char* getPresetName(uint8_t slot) const;
    
    // Runtime update (called from main loop)
    void update(uint32_t now_ms);
    
    // Voice allocation
    int8_t allocateVoice(uint8_t channel, uint8_t note, uint8_t velocity);
    void releaseVoice(int8_t voice_idx);
    
    // Getters for UI
    uint8_t getActiveVoiceCount() const;
    float getCPULoad() const;
    uint8_t getCurrentAlgorithm() const;
    void setAlgorithm(uint8_t algo);
    void setOpParam(uint8_t op, const char* param, float value);
    
    // Algorithms
    static const FM_Algorithm* getAlgorithm(uint8_t id);
    static const FM_Algorithm* getAlgorithms(uint8_t& count);
    
private:
    // Internal state
    Voice_Params voice_bank_[128];  // 128 voice slots
    Voice_State voice_states_[MAX_VOICES];
    Engine_Params engine_params_;
    
    // Wavetables
    static constexpr uint16_t WAVETABLE_SIZE = 1024;
    q16_t sine_table_[WAVETABLE_SIZE];
    q16_t* user_wavetables_[16];
    uint16_t user_wavetable_sizes_[16];
    
    // Envelope tables (precomputed for speed)
    static constexpr uint16_t ENV_TABLE_SIZE = 1024;
    q16_t attack_table_[ENV_TABLE_SIZE];
    q16_t decay_table_[ENV_TABLE_SIZE];
    
    // LFO state
    q31_t lfo_phase_ = 0;
    q31_t lfo_phase_inc_ = 0;
    q16_t lfo_value_ = 0;
    
    // CPU monitoring
    uint32_t audio_callback_cycles_ = 0;
    uint32_t audio_callback_count_ = 0;
    
    // Private methods
    void initWavetables();
    void initEnvelopeTables();
    void computeOperator(int8_t voice_idx, uint8_t op_idx, q16_t* output, uint16_t frames);
    void updateEnvelopes(int8_t voice_idx, uint16_t frames);
    void updateLFO(uint16_t frames);
    int8_t findVoice(uint8_t channel, uint8_t note) const;
    int8_t stealVoice(uint8_t channel, uint8_t note, uint8_t velocity);
    
    // Frequency calculation
    q31_t calcPhaseIncrement(uint8_t note, int8_t detune, q16_t freq_ratio, int16_t pitch_bend) const;
    
    // Friends for callbacks
    friend class Audio_Output;
};

#endif // FM_ENGINE_H