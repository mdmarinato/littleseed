#pragma once

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "hw/AudioIO.h"
#include "hw/MicCapture.h"
#include "hw/Imu.h"
#include "hw/Keys.h"
#include "hw/Display.h"
#include "hw/Storage.h"
#include <synth/Engine.h>
#include <Event.h>

namespace mdma {

class FirmwareEngine {
public:
    FirmwareEngine();
    ~FirmwareEngine() = default;

    bool begin();
    void end();

    // Task functions
    void audio_task();
    void analysis_task();
    void ui_task();

    // Task wrappers for FreeRTOS
    static void audio_task_wrapper(void* param);
    static void analysis_task_wrapper(void* param);
    static void ui_task_wrapper(void* param);

private:
    // Hardware
    AudioIO audio_io_;
    MicCapture mic_capture_;
    Imu imu_;
    Keys keys_;
    Display display_;
    Storage storage_;

    // Core synthesis engine
    Engine core_engine_;

    // Task handles
    TaskHandle_t analysis_task_handle_;
    TaskHandle_t ui_task_handle_;
    TaskHandle_t audio_task_handle_;

    // State
    bool running_;
    uint8_t current_page_ = 0;
    static constexpr uint8_t NUM_PAGES = 10;

    // Analysis results
    float bpm_;
    int key_;
    bool sync_active_;
    uint8_t battery_percent_;

    // UI rendering
    void render_current_page();
    void render_main();
    void render_fm();
    void render_drone();
    void render_ks();
    void render_bytebeat();
    void render_granular();
    void render_ca();
    void render_dj();
    void render_midi();
    void render_settings();

    // Input handling
    void handle_ui_input();
    void adjust_param(int delta);
    void select_prev_page();
    void select_next_page();
    void handle_note_input();
    int key_to_midi_note(int key_idx);
};

} // namespace mdma