#pragma once

#include <cstdint>
#include <cstring>
#include "Scales.h"
#include "CellularAutomaton.h"
#include "../Fixed.h"
#include "../Event.h"

namespace mdma {

enum class SeqClockSource : uint8_t {
    Internal,
    MidiSlave,
    MidiMaster
};

struct SeqParams {
    SeqClockSource clock_src = SeqClockSource::Internal;
    float bpm = 120.0f;
    uint8_t steps_per_beat = 4;     // 4 = sixteenth notes
    uint8_t swing = 0;              // 0..50%
    uint8_t pattern_len = 16;       // 1..16
    uint8_t num_patterns = 1;       // 1..8
    uint8_t current_pattern = 0;
    uint8_t octave_range = 2;       // 1..4 octaves
};

class Sequencer {
public:
    Sequencer() : params_(), clock_(), scale_(), ca_(),
                  tick_count_(0), step_count_(0), pattern_pos_(0),
                  running_(false), last_step_time_(0) {}

    void set_params(const SeqParams& p) { params_ = p; update_timing(); }
    void set_scale(const Scale& s) { scale_ = s; }
    void set_ca(const CellularAutomaton* ca) { ca_ = ca; }

    void set_bpm(float bpm) { params_.bpm = clamp_float(bpm, 20.0f, 300.0f); update_timing(); }
    void set_clock_source(SeqClockSource src) { params_.clock_src = src; }
    void set_swing(uint8_t s) { params_.swing = clamp_int(s, 0, 50); }
    void set_pattern_len(uint8_t len) { params_.pattern_len = clamp_int(len, 1, 16); }
    void set_pattern(uint8_t p) { params_.current_pattern = clamp_int(p, 0, 7); }

    void start() { running_ = true; tick_count_ = 0; step_count_ = 0; pattern_pos_ = 0; }
    void stop() { running_ = false; }
    void reset() { tick_count_ = 0; step_count_ = 0; pattern_pos_ = 0; }

    bool is_running() const { return running_; }

    // Called from audio thread at block boundaries
    // Returns number of events generated, fills event array
    size_t process_block(Event* events, size_t max_events, const ModSnapshot& mod) {
        size_t event_count = 0;

        if (!running_) return 0;

        // Process ticks for this block (AUDIO_BLOCK_SIZE samples)
        constexpr size_t BLOCK_SAMPLES = 128;
        constexpr uint32_t SAMPLE_RATE = 22050;
        uint32_t ticks_per_block = (BLOCK_SAMPLES * clock_.ppqn * params_.bpm) / (SAMPLE_RATE * 60);

        for (uint32_t t = 0; t < ticks_per_block && event_count < max_events; ++t) {
            tick_count_++;
            
            // Check for step boundary
            if (tick_count_ >= clock_.ticks_per_step) {
                tick_count_ = 0;
                step_event(events, event_count, max_events);
                step_count_++;
                pattern_pos_ = (pattern_pos_ + 1) % params_.pattern_len;
            }
        }

        return event_count;
    }

    // External clock tick (from MIDI)
    void midi_clock_tick(Event* events, size_t max_events, size_t& event_count) {
        if (params_.clock_src != SeqClockSource::MidiSlave) return;
        
        tick_count_++;
        if (tick_count_ >= clock_.ticks_per_step) {
            tick_count_ = 0;
            step_event(events, event_count, max_events);
            step_count_++;
            pattern_pos_ = (pattern_pos_ + 1) % params_.pattern_len;
        }
    }

    // MIDI start/stop
    void midi_start() { start(); }
    void midi_stop() { stop(); }
    void midi_continue() { start(); }

    // Get current step info
    uint8_t get_pattern_pos() const { return pattern_pos_; }
    uint8_t get_step_count() const { return step_count_; }
    uint32_t get_tick_count() const { return tick_count_; }

private:
    struct Clock {
        uint32_t ppqn = 24;
        uint32_t ticks_per_step = 6; // 24 PPQN / 4 steps per beat = 6
    };

    void update_timing() {
        clock_.ticks_per_step = clock_.ppqn / params_.steps_per_beat;
    }

    void step_event(Event* events, size_t& event_count, size_t max_events) {
        if (!ca_) return;

        // Get active cells from CA at current pattern position (column)
        uint8_t ca_x[CA_WIDTH];
        uint8_t ca_y[CA_HEIGHT];
        size_t active = ca_->get_active_cells(ca_x, ca_y, CA_WIDTH * CA_HEIGHT);

        // Filter to current column (pattern position)
        for (size_t i = 0; i < active && event_count < max_events; ++i) {
            if (ca_x[i] == pattern_pos_) {
                uint8_t row = ca_y[i];
                float gate_prob = ca_->get_gate_prob(ca_x[i], ca_y[i]);
                
                // Apply gate probability
                if (static_cast<float>(rand()) / RAND_MAX < gate_prob) {
                    // Map row to scale degree
                    uint8_t note = scale_.get_note(static_cast<int>(row));
                    
                    // Apply octave range
                    int octave_shift = (rand() % params_.octave_range) * 12;
                    note = clamp_int(note + octave_shift, 0, 127);

                    // Velocity with some variation
                    uint8_t velocity = 64 + (rand() % 64);

                    events[event_count++] = Event(EvType::NoteOn, 0, note, velocity);
                    
                    // Schedule note off at next step (or based on gate length)
                    // For now, note off at next step
                    // We'll use a separate mechanism for note off
                }
            }
        }
    }

    SeqParams params_;
    Clock clock_;
    Scale scale_;
    const CellularAutomaton* ca_;
    uint32_t tick_count_;
    uint32_t step_count_;
    uint8_t pattern_pos_;
    bool running_;
    uint32_t last_step_time_;

    inline float clamp_float(float v, float min_v, float max_v) {
        return v < min_v ? min_v : (v > max_v ? max_v : v);
    }
    inline int clamp_int(int v, int min_v, int max_v) {
        return v < min_v ? min_v : (v > max_v ? max_v : v);
    }
};

// Tempo PLL for MIDI clock sync
class TempoPll {
public:
    TempoPll() : bpm_(120.0f), phase_(0), freq_(0), locked_(false), 
                 last_tick_(0), tick_interval_(0) {}

    void reset() { phase_ = 0; locked_ = false; }

    // Call on each MIDI clock tick (24 PPQN)
    void midi_tick(uint32_t micros) {
        if (last_tick_ != 0) {
            uint32_t interval = micros - last_tick_;
            // Exponential moving average
            tick_interval_ = (tick_interval_ * 7 + interval) / 8;
            
            // Calculate BPM: 24 ticks per beat, 60,000,000 us per minute
            float new_bpm = 60000000.0f / (tick_interval_ * 24.0f);
            bpm_ = bpm_ * 0.9f + new_bpm * 0.1f;
            
            // Simple lock detection
            if (fabsf(new_bpm - bpm_) < 1.0f) locked_ = true;
        }
        last_tick_ = micros;
    }

    float get_bpm() const { return bpm_; }
    bool is_locked() const { return locked_; }

    // Generate internal clock ticks
    void process_block(uint32_t block_samples, uint32_t sample_rate, Event* events, size_t& event_count, size_t max_events) {
        // Not used for now - sequencer handles timing
    }

private:
    float bpm_;
    float phase_;
    float freq_;
    bool locked_;
    uint32_t last_tick_;
    uint32_t tick_interval_;
};

} // namespace mdma