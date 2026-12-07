/**
 * UI Manager - Touchscreen + Keyboard Interface for Cardputer ADV
 */

#ifndef UI_MANAGER_H
#define UI_MANAGER_H

#include <Arduino.h>
#include <M5GFX.h>
#include <vector>
#include <functional>
#include "engine/fm_engine.h"
#include "midi/midi_handler.h"
#include "system/config_manager.h"

// Screen dimensions (Cardputer ADV: 240x135, rotated to landscape = 135x240)
constexpr int SCREEN_W = 240;
constexpr int SCREEN_H = 135;

// UI Pages
enum class UI_Page : uint8_t {
    MAIN_PERFORM = 0,
    SYNTH_EDIT,
    SEQUENCER,
    MIXER,
    MIDI_SETUP,
    SYSTEM_SETTINGS,
    PRESET_BROWSER,
    OTA_UPDATE,
    INFO_ABOUT
};

// UI Colors (RGB565)
namespace UI_Color {
    constexpr uint16_t BG_DARK = 0x1082;
    constexpr uint16_t BG_MED = 0x2104;
    constexpr uint16_t BG_LIGHT = 0x3186;
    constexpr uint16_t FG_WHITE = 0xFFFF;
    constexpr uint16_t FG_GRAY = 0x8410;
    constexpr uint16_t ACCENT_ORANGE = 0xFD20;
    constexpr uint16_t ACCENT_BLUE = 0x001F;
    constexpr uint16_t ACCENT_GREEN = 0x07E0;
    constexpr uint16_t ACCENT_RED = 0xF800;
    constexpr uint16_t KNOB_BG = 0x18C3;
    constexpr uint16_t KNOB_FG = 0xFD20;
    constexpr uint16_t BUTTON_BG = 0x2104;
    constexpr uint16_t BUTTON_FG = 0xFFFF;
    constexpr uint16_t BUTTON_ACTIVE = 0xFD20;
    constexpr uint16_t SLIDER_BG = 0x18C3;
    constexpr uint16_t SLIDER_FG = 0xFD20;
}

class UI_Manager {
public:
    UI_Manager();
    ~UI_Manager();
    
    bool begin(FM_Engine* engine, MIDI_Handler* midi, Config_Manager* config);
    void update(uint32_t now_ms);
    
    // Page management
    void setPage(UI_Page page);
    UI_Page getCurrentPage() const { return current_page_; }
    void nextPage();
    void prevPage();
    
    // Drawing
    void draw();
    void drawPage(UI_Page page);
    
    // Input handling
    void handleTouch(int16_t x, int16_t y, bool pressed);
    void handleKeyboard(uint8_t key, bool pressed);
    void handleScrollWheel(int8_t delta);
    void handleButtonA(bool pressed);
    void handleButtonB(bool pressed);
    
    // Notifications
    void showMessage(const char* title, const char* message, uint32_t duration_ms = 2000);
    void showError(const char* title, const char* message);
    void showOTAProgress(int progress);
    void showFactoryResetConfirm();
    bool waitForConfirm(uint32_t timeout_ms);
    
    // Parameter editing
    void beginParamEdit(const char* name, float value, float min, float max, std::function<void(float)> setter);
    void endParamEdit();
    bool isEditingParam() const { return editing_param_; }
    
    // Preset browser
    void openPresetBrowser();
    void closePresetBrowser();
    
    // Performance view helpers
    void drawKeyboard(int octave, uint8_t active_notes[16]);
    void drawKnob(int x, int y, int radius, const char* label, float value, float min, float max, bool active);
    void drawSlider(int x, int y, int w, int h, const char* label, float value, float min, float max, bool horizontal, bool active);
    void drawButton(int x, int y, int w, int h, const char* label, bool active, bool toggle);
    void drawLevelMeter(int x, int y, int w, int h, float level_l, float level_r);
    void drawScope(int x, int y, int w, int h, const int16_t* buffer, int len);
    
    // Getters
    int getCurrentOctave() const { return current_octave_; }
    uint8_t getActiveTrack() const { return active_track_; }
    
private:
    FM_Engine* fm_engine_ = nullptr;
    MIDI_Handler* midi_handler_ = nullptr;
    Config_Manager* config_manager_ = nullptr;
    M5Canvas* canvas_ = nullptr; // Offscreen buffer
    
    UI_Page current_page_ = UI_Page::MAIN_PERFORM;
    UI_Page prev_page_ = UI_Page::MAIN_PERFORM;
    
    // Input state
    int16_t touch_x_ = -1, touch_y_ = -1;
    bool touch_pressed_ = false;
    int16_t last_touch_x_ = -1, last_touch_y_ = -1;
    
    // Keyboard
    int current_octave_ = 4; // Middle C = octave 4
    uint8_t active_notes_[16] = {0};
    
    // Sequencer
    uint8_t active_track_ = 0;
    uint8_t sequencer_step_ = 0;
    bool sequencer_running_ = false;
    
    // Parameter editing
    bool editing_param_ = false;
    char param_name_[32];
    float param_value_ = 0, param_min_ = 0, param_max_ = 1;
    std::function<void(float)> param_setter_;
    
    // Message display
    char msg_title_[32];
    char msg_text_[64];
    uint32_t msg_start_ = 0;
    uint32_t msg_duration_ = 0;
    bool msg_active_ = false;
    
    // OTA Progress
    int ota_progress_ = -1;
    
    // Factory reset confirm
    bool factory_reset_confirm_ = false;
    bool factory_reset_result_ = false;
    
    // UI Components (buttons, knobs, etc.)
    struct UI_Element {
        int x, y, w, h;
        UI_Page page;
        std::function<void()> on_press;
        std::function<void(float)> on_drag;
        char label[16];
        bool active;
        bool toggle;
    };
    
    std::vector<UI_Element> elements_;
    
    // Private drawing methods
    void drawMainPerform();
    void drawSynthEdit();
    void drawSequencer();
    void drawMixer();
    void drawMIDISetup();
    void drawSystemSettings();
    void drawPresetBrowser();
    void drawOTAUpdate();
    void drawInfoAbout();
    
    void drawHeader();
    void drawFooter();
    void drawMessageOverlay();
    void drawParamEditOverlay();
    void drawFactoryResetOverlay();
    
    // Touch handling
    void processTouch();
    UI_Element* hitTest(int16_t x, int16_t y);
    void handleElementPress(UI_Element* el);
    void handleElementDrag(UI_Element* el, int16_t dx, int16_t dy);
    
    // Keyboard mapping
    uint8_t keyToNote(uint8_t key) const;
    uint8_t touchToNote(int16_t x, int16_t y) const;
};

#endif // UI_MANAGER_H