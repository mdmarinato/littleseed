#include "Engine.h"
#include "hw/AudioIO.h"
#include "hw/MicCapture.h"
#include "hw/Imu.h"
#include "hw/Keys.h"
#include "hw/Display.h"
#include "hw/Storage.h"
#include <synth/Engine.h>
#include <Event.h>
#include <M5Cardputer.h>

namespace mdma {

FirmwareEngine::FirmwareEngine() 
    : audio_io_(), mic_capture_(), imu_(), keys_(), display_(), storage_(),
      core_engine_(), analysis_task_handle_(nullptr), ui_task_handle_(nullptr),
      audio_task_handle_(nullptr), running_(false), bpm_(120.0f), key_(0),
      sync_active_(false), battery_percent_(100) {}

bool FirmwareEngine::begin() {
    // Initialize hardware
    if (!audio_io_.begin()) return false;
    
    mic_capture_.set_audio_io(&audio_io_);
    mic_capture_.init();
    
    imu_.begin();
    keys_.begin();
    display_.begin();
    storage_.begin();
    
    // Initialize core synthesis engine
    core_engine_.init(AUDIO_SAMPLE_RATE);
    
    // Start tasks
    running_ = true;
    
    // Core 0: Analysis task (mic FFT, BPM, key detection)
    xTaskCreatePinnedToCore(
        analysis_task_wrapper, "Analysis", 4096, this, 3, &analysis_task_handle_, 0
    );
    
    // Core 0: UI task (display, keys)
    xTaskCreatePinnedToCore(
        ui_task_wrapper, "UI", 4096, this, 2, &ui_task_handle_, 0
    );
    
    // Core 1: Audio task (synthesis)
    xTaskCreatePinnedToCore(
        audio_task_wrapper, "Audio", 8192, this, 5, &audio_task_handle_, 1
    );
    
    return true;
}

void FirmwareEngine::end() {
    running_ = false;
    
    if (analysis_task_handle_) vTaskDelete(analysis_task_handle_);
    if (ui_task_handle_) vTaskDelete(ui_task_handle_);
    if (audio_task_handle_) vTaskDelete(audio_task_handle_);
    
    audio_io_.end();
    display_.end();
}

void FirmwareEngine::audio_task_wrapper(void* param) {
    static_cast<FirmwareEngine*>(param)->audio_task();
}

void FirmwareEngine::analysis_task_wrapper(void* param) {
    static_cast<FirmwareEngine*>(param)->analysis_task();
}

void FirmwareEngine::ui_task_wrapper(void* param) {
    static_cast<FirmwareEngine*>(param)->ui_task();
}

void FirmwareEngine::audio_task() {
    constexpr size_t BLOCK_SIZE = 128;
    int16_t input_block[BLOCK_SIZE];
    int16_t output_block[BLOCK_SIZE];
    
    while (running_) {
        // Read audio input (mic)
        audio_io_.readBlock(input_block, BLOCK_SIZE);
        
        // Process audio through core engine (handles int16_t directly)
        core_engine_.process_block(input_block, output_block, BLOCK_SIZE);
        
        // Write audio output
        audio_io_.writeBlock(output_block, BLOCK_SIZE);
    }
}

void FirmwareEngine::analysis_task() {
    constexpr TickType_t INTERVAL = pdMS_TO_TICKS(50); // 20 Hz
    TickType_t last_wake = xTaskGetTickCount();
    
    while (running_) {
        vTaskDelayUntil(&last_wake, INTERVAL);
        
        // Update mic capture (FFT, RMS)
        mic_capture_.process();
        
        // TODO: Add BPM detection, key detection from mic
        // For now, just update display stats
        // bpm_ = ...;
        // key_ = ...;
        // sync_active_ = ...;
    }
}

void FirmwareEngine::ui_task() {
    constexpr TickType_t INTERVAL = pdMS_TO_TICKS(33); // ~30 fps
    TickType_t last_wake = xTaskGetTickCount();
    
    while (running_) {
        vTaskDelayUntil(&last_wake, INTERVAL);
        
        // Update keys
        keys_.update();
        
        // Handle UI input
        handle_ui_input();
        
        // Render current page
        display_.start_frame();
        render_current_page();
        display_.end_frame();
    }
}

void FirmwareEngine::render_current_page() {
    // Background already cleared by start_frame()
    
    switch (current_page_) {
        case 0: render_main(); break;
        case 1: render_fm(); break;
        case 2: render_drone(); break;
        case 3: render_ks(); break;
        case 4: render_bytebeat(); break;
        case 5: render_granular(); break;
        case 6: render_ca(); break;
        case 7: render_dj(); break;
        case 8: render_midi(); break;
        case 9: render_settings(); break;
    }
    
    // Battery indicator in footer
    char buf[32];
    snprintf(buf, sizeof(buf), "Bat:%u%%", battery_percent_);
    display_.draw_footer(buf);
}

void FirmwareEngine::render_main() {
    display_.draw_header("MDMA-ADV", bpm_, key_, sync_active_, battery_percent_);
    
    // Engine status
    char buf[64];
    snprintf(buf, sizeof(buf), "FM: %u  Drone: %s  Gran: %u%%",
             core_engine_.get_active_fm_voices(),
             core_engine_.is_drone_active() ? "ON" : "OFF",
             static_cast<uint32_t>(core_engine_.get_granular_buffer_usage() * 100));
    display_.draw_text(10, 20, buf, TFT_WHITE);
    
    snprintf(buf, sizeof(buf), "Master: %d dB",
             static_cast<int>(core_engine_.get_master_level_db()));
    display_.draw_text(10, 35, buf, TFT_YELLOW);
    
    // Page indicators
    for (int i = 0; i < NUM_PAGES; ++i) {
        uint16_t color = (i == current_page_) ? TFT_GREEN : TFT_DARKGREY;
        display_.fill_rect(10 + i * 22, 115, 18, 4, color);
    }
}

void FirmwareEngine::render_fm() {
    display_.draw_header("FM SYNTH", bpm_, key_, sync_active_, battery_percent_);
    
    char buf[64];
    snprintf(buf, sizeof(buf), "Voices: %u",
             core_engine_.get_active_fm_voices());
    display_.draw_text(10, 20, buf, TFT_WHITE);
    
    snprintf(buf, sizeof(buf), "Master Vol: %d dB",
             static_cast<int>(core_engine_.get_master_level_db()));
    display_.draw_text(10, 35, buf, TFT_CYAN);
}

void FirmwareEngine::render_drone() {
    display_.draw_header("DRONE", bpm_, key_, sync_active_, battery_percent_);
    
    char buf[64];
    snprintf(buf, sizeof(buf), "Drone: %s",
             core_engine_.is_drone_active() ? "ACTIVE" : "OFF");
    display_.draw_text(10, 20, buf, TFT_WHITE);
    snprintf(buf, sizeof(buf), "Master: %d dB",
             static_cast<int>(core_engine_.get_master_level_db()));
    display_.draw_text(10, 32, buf, TFT_CYAN);
}

void FirmwareEngine::render_ks() {
    display_.draw_header("KARPLUS-STRONG", bpm_, key_, sync_active_, battery_percent_);
    
    char buf[64];
    snprintf(buf, sizeof(buf), "Active: %u",
             core_engine_.get_active_ks_voices());
    display_.draw_text(10, 20, buf, TFT_WHITE);
}

void FirmwareEngine::render_bytebeat() {
    display_.draw_header("BYTEBEAT", bpm_, key_, sync_active_, battery_percent_);
    
    char buf[64];
    snprintf(buf, sizeof(buf), "Master: %d dB",
             static_cast<int>(core_engine_.get_master_level_db()));
    display_.draw_text(10, 20, buf, TFT_WHITE);
    
    snprintf(buf, sizeof(buf), "Vars: A=0 B=0 C=0 D=0");
    display_.draw_text(10, 35, buf, TFT_CYAN);
}

void FirmwareEngine::render_granular() {
    display_.draw_header("GRANULAR", bpm_, key_, sync_active_, battery_percent_);
    
    // Draw granular buffer visualization
    display_.draw_granular_buffer(10, 40, 220, 60, core_engine_.granular());
    
    char buf[64];
    snprintf(buf, sizeof(buf), "Buffer: %u%%",
             static_cast<uint32_t>(core_engine_.get_granular_buffer_usage() * 100));
    display_.draw_text(10, 20, buf, TFT_WHITE);
}

void FirmwareEngine::render_ca() {
    display_.draw_header("CELLULAR AUTOMATON", bpm_, key_, sync_active_, battery_percent_);
    
    // Draw a placeholder CA grid
    uint8_t grid[16 * 8];
    for (int i = 0; i < 128; ++i) grid[i] = 0;
    display_.draw_ca_grid(10, 40, 10, 8, grid, 0, 0);
    
    char buf[64];
    const char* modes[] = {"Life", "Rule30", "Rule90", "Rule110", "Euclid"};
    snprintf(buf, sizeof(buf), "Mode: %s  Gen: 0  Cursor: (0,0)", modes[0]);
    display_.draw_text(10, 20, buf, TFT_WHITE);
}

void FirmwareEngine::render_dj() {
    display_.draw_header("DJ ANALYSIS", bpm_, key_, sync_active_, battery_percent_);
    
    char buf[64];
    snprintf(buf, sizeof(buf), "BPM: %.1f  Key: %d  RMS: %.3f",
             bpm_, key_, mic_capture_.get_rms());
    display_.draw_text(10, 20, buf, TFT_WHITE);
    
    // Draw magnitude spectrum as bars
    if (mic_capture_.is_fft_ready()) {
        const float* magnitude = mic_capture_.get_magnitude();
        size_t bins = mic_capture_.get_fft_bins();
        if (bins > 12) bins = 12;
        for (size_t i = 0; i < bins; ++i) {
            int h = static_cast<int>(magnitude[i] * 60);
            display_.draw_rect(10 + i * 18, 80 - h, 14, h, TFT_GREEN);
        }
    }
}

void FirmwareEngine::render_midi() {
    display_.draw_header("MIDI", bpm_, key_, sync_active_, battery_percent_);
    
    char buf[64];
    snprintf(buf, sizeof(buf), "Port: %s  Ch: %d",
             "None", 1);
    display_.draw_text(10, 20, buf, TFT_WHITE);
    
    snprintf(buf, sizeof(buf), "Clock: %s  Start: %s  CC: %s",
             "--", "--", "--");
    display_.draw_text(10, 35, buf, TFT_CYAN);
}

void FirmwareEngine::render_settings() {
    display_.draw_header("SETTINGS", bpm_, key_, sync_active_, battery_percent_);
    
    char buf[64];
    snprintf(buf, sizeof(buf), "Mic: %s  Sample Rate: %u",
             "ON", AUDIO_SAMPLE_RATE);
    display_.draw_text(10, 20, buf, TFT_WHITE);
    
    snprintf(buf, sizeof(buf), "Block Size: 128  Channels: 1");
    display_.draw_text(10, 35, buf, TFT_CYAN);
}

void FirmwareEngine::handle_ui_input() {
    // Page navigation
    if (keys_.is_pressed(Keys::KI_LEFT)) {
        select_prev_page();
    }
    if (keys_.is_pressed(Keys::KI_RIGHT)) {
        select_next_page();
    }
    
    // Parameter adjustment
    if (keys_.is_pressed(Keys::KI_UP)) {
        adjust_param(1);
    }
    if (keys_.is_pressed(Keys::KI_DOWN)) {
        adjust_param(-1);
    }
    
    // Note input
    handle_note_input();
}

void FirmwareEngine::adjust_param(int delta) {
    // TODO: Implement parameter adjustment
}

void FirmwareEngine::select_prev_page() {
    if (current_page_ > 0) current_page_--;
    else current_page_ = NUM_PAGES - 1;
}

void FirmwareEngine::select_next_page() {
    current_page_ = (current_page_ + 1) % NUM_PAGES;
}

void FirmwareEngine::handle_note_input() {
    // Map keys to notes - 56 keys (indices 0-55)
    static const uint8_t note_map[56] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0-12 (13 keys: FN, OPT, ALT, CTRL, SHIFT, TAB, UP, DOWN, LEFT, RIGHT, ENTER, BACKSPACE, SPACE)
        60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, // 13-25 (13 keys: backtick, 1-0, -, =)
        60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79, 81, // 26-38 (13 keys: Q-P, [, ], \)
        48, 50, 52, 53, 55, 57, 59, 60, 62, 64, 65, 67,     // 39-50 (12 keys: A-L, ;, ')
        36, 38, 40, 41, 43                               // 51-55 (5 keys: ENTER2, Z, X, C, V)
    };
    
    for (int i = 0; i < 56; ++i) {
        if (keys_.is_pressed(i) && note_map[i] > 0) {
            // Check for new press (simplified)
            core_engine_.fm().note_on(note_map[i], 100);
            core_engine_.ks().note_on(note_map[i], 100);
            core_engine_.drone().note_on(note_map[i], 100);
            break; // Only one note at a time for now
        }
    }
}

} // namespace mdma