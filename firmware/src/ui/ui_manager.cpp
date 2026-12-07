/**
 * UI Manager Implementation - Touchscreen + Keyboard Interface for Cardputer ADV
 */

#include "ui/ui_manager.h"
#include <M5GFX.h>

UI_Manager::UI_Manager() {
    // Constructor - initialization in begin()
}

UI_Manager::~UI_Manager() {
    if (canvas_) {
        delete canvas_;
        canvas_ = nullptr;
    }
}

bool UI_Manager::begin(FM_Engine* engine, MIDI_Handler* midi, Config_Manager* config) {
    fm_engine_ = engine;
    midi_handler_ = midi;
    config_manager_ = config;
    
    // Create offscreen canvas for double buffering
    canvas_ = new M5Canvas(&M5.Display);
    canvas_->setColorDepth(16);
    canvas_->createSprite(SCREEN_W, SCREEN_H);
    canvas_->setTextDatum(MC_DATUM);
    
    // Setup default UI elements for each page
    setupUIElements();
    
    return true;
}

void UI_Manager::update(uint32_t now_ms) {
    // Update message display
    if (msg_active_ && now_ms - msg_start_ >= msg_duration_) {
        msg_active_ = false;
    }
    
    // Update OTA progress
    // Handled by drawOTAUpdate
    
    // Handle parameter editing timeout
    if (editing_param_ && now_ms - msg_start_ > 30000) {
        endParamEdit();
    }
}

void UI_Manager::setupUIElements() {
    elements_.clear();
    
    // MAIN_PERFORM page elements
    elements_.push_back({10, 10, 60, 30, UI_Page::MAIN_PERFORM, 
        [this]() { setPage(UI_Page::SYNTH_EDIT); }, nullptr, "EDIT", false, false});
    elements_.push_back({80, 10, 60, 30, UI_Page::MAIN_PERFORM,
        [this]() { setPage(UI_Page::SEQUENCER); }, nullptr, "SEQ", false, false});
    elements_.push_back({150, 10, 80, 30, UI_Page::MAIN_PERFORM,
        [this]() { setPage(UI_Page::MIXER); }, nullptr, "MIXER", false, false});
    
    // SYNTH_EDIT page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::SYNTH_EDIT,
        [this]() { setPage(UI_Page::MAIN_PERFORM); }, nullptr, "BACK", false, false});
    elements_.push_back({120, 10, 110, 30, UI_Page::SYNTH_EDIT,
        [this]() { fm_engine_->setAlgorithm((fm_engine_->getCurrentAlgorithm() + 1) % 32); }, nullptr, "ALGO+", false, false});
    
    // Operator parameter knobs
    for (int op = 0; op < 4; op++) {
        int y = 50 + op * 20;
        elements_.push_back({10, y, 100, 18, UI_Page::SYNTH_EDIT, nullptr,
            [this, op](float v) { fm_engine_->setOpParam(op, "ratio", v); }, "RATIO", false, false});
        elements_.push_back({120, y, 100, 18, UI_Page::SYNTH_EDIT, nullptr,
            [this, op](float v) { fm_engine_->setOpParam(op, "level", v); }, "LEVEL", false, false});
    }
    
    // SEQUENCER page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::SEQUENCER,
        [this]() { setPage(UI_Page::MAIN_PERFORM); }, nullptr, "BACK", false, false});
    elements_.push_back({120, 10, 110, 30, UI_Page::SEQUENCER,
        [this]() { sequencer_running_ = !sequencer_running_; }, nullptr, "PLAY", true, true});
    
    // MIXER page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::MIXER,
        [this]() { setPage(UI_Page::MAIN_PERFORM); }, nullptr, "BACK", false, false});
    
    // MIDI_SETUP page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::MIDI_SETUP,
        [this]() { setPage(UI_Page::MAIN_PERFORM); }, nullptr, "BACK", false, false});
    elements_.push_back({120, 10, 110, 30, UI_Page::MIDI_SETUP,
        [this]() { midi_handler_->setUSBDeviceEnabled(!midi_handler_->isUSBDeviceConnected()); }, nullptr, "USB DEV", true, true});
    elements_.push_back({10, 50, 110, 30, UI_Page::MIDI_SETUP,
        [this]() { midi_handler_->setUSBHostEnabled(!midi_handler_->isUSBHostConnected()); }, nullptr, "USB HOST", true, true});
    elements_.push_back({120, 50, 110, 30, UI_Page::MIDI_SETUP,
        [this]() { midi_handler_->setBLEEnabled(!midi_handler_->isBLEConnected()); }, nullptr, "BLE", true, true});
    elements_.push_back({10, 90, 110, 30, UI_Page::MIDI_SETUP,
        [this]() { midi_handler_->setThruEnabled(!midi_handler_->getThruEnabled()); }, nullptr, "THRU", true, true});
    
    // SYSTEM_SETTINGS page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::SYSTEM_SETTINGS,
        [this]() { setPage(UI_Page::MAIN_PERFORM); }, nullptr, "BACK", false, false});
    elements_.push_back({120, 10, 110, 30, UI_Page::SYSTEM_SETTINGS,
        [this]() { showFactoryResetConfirm(); }, nullptr, "RESET", false, false});
    
    // PRESET_BROWSER page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::PRESET_BROWSER,
        [this]() { closePresetBrowser(); }, nullptr, "BACK", false, false});
    elements_.push_back({120, 10, 110, 30, UI_Page::PRESET_BROWSER,
        [this]() { fm_engine_->savePreset(0); }, nullptr, "SAVE", false, false});
    
    // OTA_UPDATE page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::OTA_UPDATE,
        [this]() { setPage(UI_Page::MAIN_PERFORM); }, nullptr, "BACK", false, false});
    elements_.push_back({120, 10, 110, 30, UI_Page::OTA_UPDATE,
        [this]() { /* trigger OTA check */ }, nullptr, "CHECK", false, false});
    
    // INFO_ABOUT page elements
    elements_.push_back({10, 10, 100, 30, UI_Page::INFO_ABOUT,
        [this]() { setPage(UI_Page::MAIN_PERFORM); }, nullptr, "BACK", false, false});
}

void UI_Manager::setPage(UI_Page page) {
    prev_page_ = current_page_;
    current_page_ = page;
}

void UI_Manager::nextPage() {
    int next = static_cast<int>(current_page_) + 1;
    if (next > static_cast<int>(UI_Page::INFO_ABOUT)) next = 0;
    setPage(static_cast<UI_Page>(next));
}

void UI_Manager::prevPage() {
    int prev = static_cast<int>(current_page_) - 1;
    if (prev < 0) prev = static_cast<int>(UI_Page::INFO_ABOUT);
    setPage(static_cast<UI_Page>(prev));
}

void UI_Manager::draw() {
    canvas_->fillScreen(UI_Color::BG_DARK);
    drawPage(current_page_);
    drawHeader();
    drawFooter();
    drawMessageOverlay();
    if (editing_param_) drawParamEditOverlay();
    if (factory_reset_confirm_) drawFactoryResetOverlay();
    canvas_->pushSprite(0, 0);
}

void UI_Manager::drawPage(UI_Page page) {
    switch (page) {
        case UI_Page::MAIN_PERFORM: drawMainPerform(); break;
        case UI_Page::SYNTH_EDIT: drawSynthEdit(); break;
        case UI_Page::SEQUENCER: drawSequencer(); break;
        case UI_Page::MIXER: drawMixer(); break;
        case UI_Page::MIDI_SETUP: drawMIDISetup(); break;
        case UI_Page::SYSTEM_SETTINGS: drawSystemSettings(); break;
        case UI_Page::PRESET_BROWSER: drawPresetBrowser(); break;
        case UI_Page::OTA_UPDATE: drawOTAUpdate(); break;
        case UI_Page::INFO_ABOUT: drawInfoAbout(); break;
    }
}

void UI_Manager::drawHeader() {
    canvas_->fillRect(0, 0, SCREEN_W, 28, UI_Color::BG_MED);
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    const char* page_names[] = {
        "PERFORM", "SYNTH", "SEQ", "MIXER", "MIDI", "SYSTEM", "PRESETS", "OTA", "ABOUT"
    };
    canvas_->drawString(page_names[static_cast<int>(current_page_)], 10, 14);
    
    // Battery indicator
    if (config_manager_) {
        uint8_t bat = 100; // Would get from power manager
        char bat_str[16];
        snprintf(bat_str, sizeof(bat_str), "%d%%", bat);
        canvas_->drawRightString(bat_str, SCREEN_W - 10, 14);
    }
    
    // MIDI activity indicator
    if (midi_handler_ && midi_handler_->getRxMessageCount() > 0) {
        canvas_->fillCircle(SCREEN_W - 40, 14, 3, UI_Color::ACCENT_GREEN);
    }
}

void UI_Manager::drawFooter() {
    canvas_->fillRect(0, SCREEN_H - 24, SCREEN_W, 24, UI_Color::BG_MED);
    canvas_->setTextColor(UI_Color::FG_GRAY);
    canvas_->setTextSize(1);
    canvas_->drawString("A:BACK B:EDIT WHL:NAV", SCREEN_W / 2, SCREEN_H - 12);
}

void UI_Manager::drawMainPerform() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(2);
    
    // Algorithm display
    if (fm_engine_) {
        char algo_str[32];
        snprintf(algo_str, sizeof(algo_str), "ALGO: %d", fm_engine_->getCurrentAlgorithm());
        canvas_->drawString(algo_str, SCREEN_W / 2, 45);
    }
    
    // Preset name
    canvas_->setTextSize(1);
    canvas_->drawString("Preset: Init", SCREEN_W / 2, 70);
    
    // Keyboard visualization
    drawKeyboard(current_octave_, active_notes_);
    
    // Active voices
    if (fm_engine_) {
        char voices_str[32];
        snprintf(voices_str, sizeof(voices_str), "Voices: %d/%d", fm_engine_->getActiveCount(), 16);
        canvas_->drawString(voices_str, SCREEN_W / 2, SCREEN_H - 50);
    }
}

void UI_Manager::drawSynthEdit() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("ALGORITHM EDIT", SCREEN_W / 2, 35);
    
    if (fm_engine_) {
        char algo_str[32];
        snprintf(algo_str, sizeof(algo_str), "Algorithm: %d", fm_engine_->getCurrentAlgorithm());
        canvas_->drawString(algo_str, SCREEN_W / 2, 55);
    }
    
    // Operator parameters
    for (int op = 0; op < 4; op++) {
        int y = 80 + op * 20;
        canvas_->setTextColor(UI_Color::FG_GRAY);
        char op_label[16];
        snprintf(op_label, sizeof(op_label), "OP%d", op + 1);
        canvas_->drawString(op_label, 10, y);
        
        canvas_->setTextColor(UI_Color::FG_WHITE);
        // Values would be read from fm_engine_
        canvas_->drawString("Ratio: 1.00", 50, y);
        canvas_->drawString("Level: 99", 150, y);
    }
}

void UI_Manager::drawSequencer() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("SEQUENCER", SCREEN_W / 2, 35);
    
    // Step grid (16 steps x 4 tracks)
    const int grid_x = 10;
    const int grid_y = 50;
    const int cell_w = 14;
    const int cell_h = 14;
    
    for (int track = 0; track < 4; track++) {
        for (int step = 0; step < 16; step++) {
            int x = grid_x + step * (cell_w + 2);
            int y = grid_y + track * (cell_h + 2);
            
            uint16_t color = UI_Color::BG_LIGHT;
            if (track == active_track_) color = UI_Color::ACCENT_ORANGE;
            if (step == sequencer_step_ && sequencer_running_) color = UI_Color::ACCENT_GREEN;
            
            canvas_->fillRect(x, y, cell_w, cell_h, color);
            canvas_->drawRect(x, y, cell_w, cell_h, UI_Color::FG_GRAY);
        }
    }
    
    // Track labels
    const char* track_names[] = {"TRK1", "TRK2", "TRK3", "TRK4"};
    for (int t = 0; t < 4; t++) {
        canvas_->setTextColor(t == active_track_ ? UI_Color::ACCENT_ORANGE : UI_Color::FG_GRAY);
        canvas_->drawString(track_names[t], 2, grid_y + t * (cell_h + 2) + 7);
    }
    
    // BPM
    char bpm_str[16];
    snprintf(bpm_str, sizeof(bpm_str), "BPM: %d", 120); // Would get from sequencer
    canvas_->drawString(bpm_str, SCREEN_W / 2, SCREEN_H - 50);
}

void UI_Manager::drawMixer() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("MIXER", SCREEN_W / 2, 35);
    
    // 4 operator level sliders
    for (int op = 0; op < 4; op++) {
        int y = 60 + op * 20;
        canvas_->setTextColor(UI_Color::FG_GRAY);
        char label[8];
        snprintf(label, sizeof(label), "OP%d", op + 1);
        canvas_->drawString(label, 10, y);
        
        drawSlider(40, y - 5, 180, 10, "", 0.5f, 0.0f, 1.0f, true, op == 0);
    }
    
    // Master volume
    canvas_->setTextColor(UI_Color::FG_GRAY);
    canvas_->drawString("MASTER", 10, SCREEN_H - 60);
    drawSlider(40, SCREEN_H - 65, 180, 10, "", 0.8f, 0.0f, 1.0f, true, true);
}

void UI_Manager::drawMIDISetup() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("MIDI SETUP", SCREEN_W / 2, 35);
    
    if (midi_handler_) {
        int y = 60;
        canvas_->setTextColor(midi_handler_->isUSBDeviceConnected() ? UI_Color::ACCENT_GREEN : UI_Color::FG_GRAY);
        canvas_->drawString("USB Device: " + String(midi_handler_->isUSBDeviceConnected() ? "ON" : "OFF"), 20, y);
        y += 20;
        canvas_->setTextColor(midi_handler_->isUSBHostConnected() ? UI_Color::ACCENT_GREEN : UI_Color::FG_GRAY);
        canvas_->drawString("USB Host: " + String(midi_handler_->isUSBHostConnected() ? "ON" : "OFF"), 20, y);
        y += 20;
        canvas_->setTextColor(midi_handler_->isBLEConnected() ? UI_Color::ACCENT_GREEN : UI_Color::FG_GRAY);
        canvas_->drawString("BLE MIDI: " + String(midi_handler_->isBLEConnected() ? "ON" : "OFF"), 20, y);
        y += 20;
        canvas_->setTextColor(midi_handler_->getThruEnabled() ? UI_Color::ACCENT_ORANGE : UI_Color::FG_GRAY);
        canvas_->drawString("MIDI Thru: " + String(midi_handler_->getThruEnabled() ? "ON" : "OFF"), 20, y);
        
        y += 30;
        canvas_->setTextColor(UI_Color::FG_WHITE);
        char rx_str[32], tx_str[32];
        snprintf(rx_str, sizeof(rx_str), "RX: %lu", midi_handler_->getRxMessageCount());
        snprintf(tx_str, sizeof(tx_str), "TX: %lu", midi_handler_->getTxMessageCount());
        canvas_->drawString(rx_str, 20, y);
        canvas_->drawString(tx_str, 140, y);
    }
}

void UI_Manager::drawSystemSettings() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("SYSTEM SETTINGS", SCREEN_W / 2, 35);
    
    if (config_manager_) {
        int y = 60;
        canvas_->drawString("FW Version: " + config_manager_->getFirmwareVersion(), 20, y);
        y += 20;
        canvas_->drawString("Launcher: v3.0.0", 20, y);
        y += 20;
        canvas_->drawString("OTA Auto-check: ON", 20, y);
        y += 20;
        canvas_->drawString("OTA URL: " + config_manager_->getOTAUrl(), 20, y);
        
        y += 40;
        canvas_->setTextColor(UI_Color::ACCENT_RED);
        canvas_->drawString("FACTORY RESET", SCREEN_W / 2, y);
    }
}

void UI_Manager::drawPresetBrowser() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("PRESET BROWSER", SCREEN_W / 2, 35);
    
    // Preset list would be populated from filesystem
    const char* presets[] = {"Init", "Bass 1", "Lead 1", "Pad 1", "Keys 1", "Pluck 1", "FX 1", "User 1"};
    for (int i = 0; i < 8; i++) {
        int y = 60 + i * 14;
        canvas_->setTextColor(i == 0 ? UI_Color::ACCENT_ORANGE : UI_Color::FG_WHITE);
        canvas_->drawString(presets[i], 20, y);
    }
}

void UI_Manager::drawOTAUpdate() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("OTA UPDATE", SCREEN_W / 2, 35);
    
    if (ota_progress_ >= 0) {
        canvas_->drawString("Downloading...", SCREEN_W / 2, 60);
        
        // Progress bar
        int bar_w = 200;
        int bar_h = 20;
        int x = (SCREEN_W - bar_w) / 2;
        int y = 85;
        canvas_->drawRect(x, y, bar_w, bar_h, UI_Color::FG_GRAY);
        canvas_->fillRect(x + 2, y + 2, (bar_w - 4) * ota_progress_ / 100, bar_h - 4, UI_Color::ACCENT_ORANGE);
        
        char prog_str[16];
        snprintf(prog_str, sizeof(prog_str), "%d%%", ota_progress_);
        canvas_->drawString(prog_str, SCREEN_W / 2, y + bar_h + 15);
    } else {
        canvas_->drawString("Press CHECK to scan", SCREEN_W / 2, 60);
        canvas_->drawString("for firmware updates", SCREEN_W / 2, 80);
    }
}

void UI_Manager::drawInfoAbout() {
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    
    canvas_->drawString("ABOUT", SCREEN_W / 2, 35);
    
    int y = 60;
    canvas_->drawString("Little Seed FM Synth", SCREEN_W / 2, y);
    y += 20;
    canvas_->drawString("by mdmarinato", SCREEN_W / 2, y);
    y += 20;
    if (config_manager_) {
        canvas_->drawString("FW: " + config_manager_->getFirmwareVersion(), SCREEN_W / 2, y);
        y += 20;
    }
    canvas_->drawString("Cardputer ADV", SCREEN_W / 2, y);
    y += 20;
    canvas_->drawString("ESP32-S3 | 240x135", SCREEN_W / 2, y);
    y += 30;
    canvas_->setTextColor(UI_Color::FG_GRAY);
    canvas_->drawString("Launcher 3.0.0 OTA", SCREEN_W / 2, y);
}

void UI_Manager::drawMessageOverlay() {
    if (!msg_active_) return;
    
    int w = SCREEN_W - 40;
    int h = 60;
    int x = 20;
    int y = (SCREEN_H - h) / 2;
    
    canvas_->fillRoundRect(x, y, w, h, 4, UI_Color::BG_MED);
    canvas_->drawRoundRect(x, y, w, h, 4, UI_Color::ACCENT_ORANGE);
    
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    canvas_->drawString(msg_title_, SCREEN_W / 2, y + 15);
    canvas_->drawString(msg_text_, SCREEN_W / 2, y + 35);
}

void UI_Manager::drawParamEditOverlay() {
    int w = SCREEN_W - 40;
    int h = 80;
    int x = 20;
    int y = (SCREEN_H - h) / 2;
    
    canvas_->fillRoundRect(x, y, w, h, 4, UI_Color::BG_MED);
    canvas_->drawRoundRect(x, y, w, h, 4, UI_Color::ACCENT_BLUE);
    
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->setTextSize(1);
    canvas_->drawString(param_name_, SCREEN_W / 2, y + 15);
    
    // Value bar
    int bar_w = w - 20;
    int bar_h = 10;
    int bx = x + 10;
    int by = y + 35;
    canvas_->drawRect(bx, by, bar_w, bar_h, UI_Color::FG_GRAY);
    float norm = (param_value_ - param_min_) / (param_max_ - param_min_);
    canvas_->fillRect(bx + 2, by + 2, (bar_w - 4) * norm, bar_h - 4, UI_Color::ACCENT_BLUE);
    
    char val_str[16];
    snprintf(val_str, sizeof(val_str), "%.2f", param_value_);
    canvas_->drawString(val_str, SCREEN_W / 2, y + 55);
}

void UI_Manager::drawFactoryResetOverlay() {
    int w = SCREEN_W - 20;
    int h = 100;
    int x = 10;
    int y = (SCREEN_H - h) / 2;
    
    canvas_->fillRoundRect(x, y, w, h, 4, UI_Color::BG_MED);
    canvas_->drawRoundRect(x, y, w, h, 4, UI_Color::ACCENT_RED);
    
    canvas_->setTextColor(UI_Color::ACCENT_RED);
    canvas_->setTextSize(1);
    canvas_->drawString("FACTORY RESET", SCREEN_W / 2, y + 15);
    
    canvas_->setTextColor(UI_Color::FG_WHITE);
    canvas_->drawString("This will erase all presets", SCREEN_W / 2, y + 35);
    canvas_->drawString("and settings. Continue?", SCREEN_W / 2, y + 50);
    
    canvas_->setTextColor(UI_Color::FG_GRAY);
    canvas_->drawString("A: Cancel  B: Confirm", SCREEN_W / 2, y + 75);
}

void UI_Manager::handleTouch(int16_t x, int16_t y, bool pressed) {
    touch_x_ = x;
    touch_y_ = y;
    touch_pressed_ = pressed;
    
    if (pressed) {
        last_touch_x_ = x;
        last_touch_y_ = y;
        processTouch();
    }
}

void UI_Manager::processTouch() {
    if (editing_param_ || msg_active_ || factory_reset_confirm_) return;
    
    UI_Element* el = hitTest(touch_x_, touch_y_);
    if (el && el->page == current_page_) {
        handleElementPress(el);
    }
}

UI_Element* UI_Manager::hitTest(int16_t x, int16_t y) {
    for (auto& el : elements_) {
        if (x >= el.x && x < el.x + el.w && y >= el.y && y < el.y + el.h) {
            return &el;
        }
    }
    return nullptr;
}

void UI_Manager::handleElementPress(UI_Element* el) {
    if (el->on_press) el->on_press();
    el->active = !el->toggle; // Toggle if toggle button
}

void UI_Manager::handleElementDrag(UI_Element* el, int16_t dx, int16_t dy) {
    if (el->on_drag) {
        // Convert drag to 0-1 value
        float val = 0.5f + dx * 0.01f; // Simplified
        if (val < 0) val = 0;
        if (val > 1) val = 1;
        el->on_drag(val);
    }
}

void UI_Manager::handleKeyboard(uint8_t key, bool pressed) {
    uint8_t note = keyToNote(key);
    if (note > 0) {
        if (pressed) {
            active_notes_[note % 16] = 127;
            if (fm_engine_) fm_engine_->noteOn(0, note, 127);
        } else {
            active_notes_[note % 16] = 0;
            if (fm_engine_) fm_engine_->noteOff(0, note);
        }
    }
}

void UI_Manager::handleScrollWheel(int8_t delta) {
    if (editing_param_) {
        param_value_ += delta * 0.01f;
        if (param_value_ < param_min_) param_value_ = param_min_;
        if (param_value_ > param_max_) param_value_ = param_max_;
        if (param_setter_) param_setter_(param_value_);
    } else {
        // Navigate pages or parameters
        if (delta > 0) nextPage();
        else prevPage();
    }
}

void UI_Manager::handleButtonA(bool pressed) {
    if (pressed) {
        if (factory_reset_confirm_) {
            factory_reset_confirm_ = false;
            factory_reset_result_ = false;
        } else if (editing_param_) {
            endParamEdit();
        } else if (msg_active_) {
            msg_active_ = false;
        } else {
            // Back button behavior
            if (current_page_ != UI_Page::MAIN_PERFORM) {
                setPage(UI_Page::MAIN_PERFORM);
            }
        }
    }
}

void UI_Manager::handleButtonB(bool pressed) {
    if (pressed) {
        if (factory_reset_confirm_) {
            factory_reset_confirm_ = false;
            factory_reset_result_ = true;
            if (config_manager_) config_manager_->factoryReset();
        } else if (current_page_ == UI_Page::MAIN_PERFORM) {
            setPage(UI_Page::SYNTH_EDIT);
        }
    }
}

void UI_Manager::showMessage(const char* title, const char* message, uint32_t duration_ms) {
    strncpy(msg_title_, title, sizeof(msg_title_) - 1);
    strncpy(msg_text_, message, sizeof(msg_text_) - 1);
    msg_start_ = millis();
    msg_duration_ = duration_ms;
    msg_active_ = true;
}

void UI_Manager::showError(const char* title, const char* message) {
    showMessage(title, message, 5000);
}

void UI_Manager::showOTAProgress(int progress) {
    ota_progress_ = progress;
}

void UI_Manager::showFactoryResetConfirm() {
    factory_reset_confirm_ = true;
}

bool UI_Manager::waitForConfirm(uint32_t timeout_ms) {
    uint32_t start = millis();
    while (millis() - start < timeout_ms) {
        if (!factory_reset_confirm_) return factory_reset_result_;
        delay(10);
    }
    factory_reset_confirm_ = false;
    return false;
}

void UI_Manager::beginParamEdit(const char* name, float value, float min, float max, std::function<void(float)> setter) {
    strncpy(param_name_, name, sizeof(param_name_) - 1);
    param_value_ = value;
    param_min_ = min;
    param_max_ = max;
    param_setter_ = setter;
    editing_param_ = true;
    msg_start_ = millis(); // Reuse for timeout
}

void UI_Manager::endParamEdit() {
    editing_param_ = false;
    param_setter_ = nullptr;
}

void UI_Manager::openPresetBrowser() {
    setPage(UI_Page::PRESET_BROWSER);
}

void UI_Manager::closePresetBrowser() {
    setPage(UI_Page::MAIN_PERFORM);
}

void UI_Manager::drawKeyboard(int octave, uint8_t active_notes[16]) {
    const int kb_y = SCREEN_H - 80;
    const int key_w = SCREEN_W / 12;
    const int key_h = 40;
    
    // White keys
    for (int i = 0; i < 12; i++) {
        int x = i * key_w;
        uint16_t color = UI_Color::BG_LIGHT;
        if (active_notes[i]) color = UI_Color::ACCENT_ORANGE;
        canvas_->fillRect(x, kb_y, key_w - 1, key_h, color);
        canvas_->drawRect(x, kb_y, key_w - 1, key_h, UI_Color::FG_GRAY);
    }
    
    // Black keys
    const int black_positions[5] = {1, 3, 6, 8, 10};
    for (int i = 0; i < 5; i++) {
        int x = black_positions[i] * key_w - key_w / 3;
        uint16_t color = 0x0000;
        if (active_notes[black_positions[i]]) color = UI_Color::ACCENT_RED;
        canvas_->fillRect(x, kb_y, key_w * 2 / 3, key_h * 2 / 3, color);
    }
}

void UI_Manager::drawKnob(int x, int y, int radius, const char* label, float value, float min, float max, bool active) {
    uint16_t fg = active ? UI_Color::KNOB_FG : UI_Color::FG_GRAY;
    canvas_->fillCircle(x, y, radius, UI_Color::KNOB_BG);
    canvas_->drawCircle(x, y, radius, fg);
    
    // Indicator line
    float angle = -135 + 270 * (value - min) / (max - min);
    float rad = angle * DEG_TO_RAD;
    int x2 = x + cos(rad) * (radius - 2);
    int y2 = y + sin(rad) * (radius - 2);
    canvas_->drawLine(x, y, x2, y2, fg);
    
    canvas_->setTextColor(fg);
    canvas_->setTextSize(1);
    canvas_->drawString(label, x, y + radius + 10);
}

void UI_Manager::drawSlider(int x, int y, int w, int h, const char* label, float value, float min, float max, bool horizontal, bool active) {
    uint16_t fg = active ? UI_Color::SLIDER_FG : UI_Color::FG_GRAY;
    canvas_->fillRect(x, y, w, h, UI_Color::SLIDER_BG);
    canvas_->drawRect(x, y, w, h, fg);
    
    float norm = (value - min) / (max - min);
    if (horizontal) {
        canvas_->fillRect(x + 1, y + 1, (w - 2) * norm, h - 2, fg);
    } else {
        canvas_->fillRect(x + 1, y + 1 + (h - 2) * (1 - norm), w - 2, (h - 2) * norm, fg);
    }
    
    if (label && strlen(label) > 0) {
        canvas_->setTextColor(fg);
        canvas_->setTextSize(1);
        if (horizontal) canvas_->drawString(label, x, y - 10);
        else canvas_->drawString(label, x - 30, y + h / 2);
    }
}

void UI_Manager::drawButton(int x, int y, int w, int h, const char* label, bool active, bool toggle) {
    uint16_t bg = active ? UI_Color::BUTTON_ACTIVE : UI_Color::BUTTON_BG;
    uint16_t fg = UI_Color::BUTTON_FG;
    canvas_->fillRoundRect(x, y, w, h, 3, bg);
    canvas_->drawRoundRect(x, y, w, h, 3, fg);
    canvas_->setTextColor(fg);
    canvas_->setTextSize(1);
    canvas_->drawString(label, x + w / 2, y + h / 2);
}

void UI_Manager::drawLevelMeter(int x, int y, int w, int h, float level_l, float level_r) {
    canvas_->drawRect(x, y, w, h, UI_Color::FG_GRAY);
    int lw = w * level_l;
    int rw = w * level_r;
    canvas_->fillRect(x, y, lw, h / 2, UI_Color::ACCENT_GREEN);
    canvas_->fillRect(x, y + h / 2, rw, h / 2, UI_Color::ACCENT_BLUE);
}

void UI_Manager::drawScope(int x, int y, int w, int h, const int16_t* buffer, int len) {
    canvas_->fillRect(x, y, w, h, UI_Color::BG_DARK);
    canvas_->drawRect(x, y, w, h, UI_Color::FG_GRAY);
    
    int mid_y = y + h / 2;
    for (int i = 0; i < w && i < len; i++) {
        int sample_idx = i * len / w;
        int16_t sample = buffer[sample_idx];
        int sy = mid_y - (sample * h / 2) / 32768;
        if (i == 0) canvas_->drawPixel(x + i, sy, UI_Color::ACCENT_ORANGE);
        else canvas_->drawLine(x + i - 1, mid_y - (buffer[(i-1)*len/w] * h / 2) / 32768, x + i, sy, UI_Color::ACCENT_ORANGE);
    }
}

uint8_t UI_Manager::keyToNote(uint8_t key) const {
    // QWERTY keyboard mapping (same as simulator)
    static const uint8_t keymap[128] = {
        ['a'] = 60, ['w'] = 61, ['s'] = 62, ['e'] = 63, ['d'] = 64, ['f'] = 65, ['t'] = 66,
        ['g'] = 67, ['y'] = 68, ['h'] = 69, ['u'] = 70, ['j'] = 71, ['k'] = 72, ['o'] = 73,
        ['l'] = 74, ['p'] = 75, [';'] = 76, ['\''] = 77,
        ['z'] = 48, ['x'] = 49, ['c'] = 50, ['v'] = 51, ['b'] = 52, ['n'] = 53, ['m'] = 54,
        [','] = 55, ['.'] = 56, ['/'] = 57
    };
    return (key < 128) ? keymap[key] : 0;
}

uint8_t UI_Manager::touchToNote(int16_t x, int16_t y) const {
    // Map touch to keyboard position
    const int kb_y = SCREEN_H - 80;
    const int key_w = SCREEN_W / 12;
    
    if (y >= kb_y) {
        return x / key_w + 60; // Octave 4 base
    }
    return 0;
}