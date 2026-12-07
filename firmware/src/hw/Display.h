#pragma once

#include <cstdint>
#include <cstring>
#include <M5Cardputer.h>
#include "../../../lib/mdma_core/src/synth/Granular.h"

namespace mdma {

class Display {
public:
    Display() : dirty_(true), fps_counter_(0), last_fps_time_(0) {}

    void begin() {
        M5Cardputer.Display.begin();
        M5Cardputer.Display.setRotation(1); // Landscape 240x135
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.fillScreen(TFT_BLACK);
    }

    void end() {
        // Nothing to clean up
    }

    // Start frame - call at beginning of UI task
    void start_frame() {
        M5Cardputer.Display.fillScreen(TFT_BLACK);
        dirty_ = true;
    }

    // End frame - push to display (nothing needed, drawing is immediate)
    void end_frame() {
        dirty_ = false;
        update_fps();
    }

    // Drawing primitives - draw directly to display
    void draw_text(int x, int y, const char* text, uint16_t color = TFT_WHITE, uint16_t bg = TFT_BLACK) {
        M5Cardputer.Display.setTextColor(color, bg);
        M5Cardputer.Display.drawString(text, x, y);
        dirty_ = true;
    }

    void draw_text_centered(int y, const char* text, uint16_t color = TFT_WHITE) {
        int w = M5Cardputer.Display.textWidth(text);
        M5Cardputer.Display.setTextColor(color, TFT_BLACK);
        M5Cardputer.Display.drawString(text, (240 - w) / 2, y);
        dirty_ = true;
    }

    void draw_rect(int x, int y, int w, int h, uint16_t color) {
        M5Cardputer.Display.drawRect(x, y, w, h, color);
        dirty_ = true;
    }

    void fill_rect(int x, int y, int w, int h, uint16_t color) {
        M5Cardputer.Display.fillRect(x, y, w, h, color);
        dirty_ = true;
    }

    void draw_line(int x1, int y1, int x2, int y2, uint16_t color) {
        M5Cardputer.Display.drawLine(x1, y1, x2, y2, color);
        dirty_ = true;
    }

    void draw_pixel(int x, int y, uint16_t color) {
        M5Cardputer.Display.drawPixel(x, y, color);
        dirty_ = true;
    }

    // UI components for MDMA-ADV
    void draw_header(const char* page_name, float bpm, int key, bool sync_active, uint8_t battery) {
        // Header bar (12px)
        fill_rect(0, 0, 240, 12, TFT_DARKGREY);
        draw_text(2, 1, page_name, TFT_WHITE, TFT_DARKGREY);
        
        char buf[32];
        snprintf(buf, sizeof(buf), "%.1f BPM", bpm);
        draw_text(80, 1, buf, TFT_YELLOW, TFT_DARKGREY);
        
        // Key/Camelot
        // TODO: convert key to string
        snprintf(buf, sizeof(buf), "Key:%d", key);
        draw_text(160, 1, buf, TFT_CYAN, TFT_DARKGREY);
        
        // Sync indicator
        if (sync_active) {
            fill_rect(220, 1, 8, 8, TFT_GREEN);
        }
        
        // Battery
        draw_text(230, 1, battery > 50 ? "█" : (battery > 20 ? "▌" : "▁"), 
                  battery > 20 ? TFT_GREEN : TFT_RED, TFT_DARKGREY);
    }

    void draw_footer(const char* hints) {
        // Footer bar (13px)
        fill_rect(0, 122, 240, 13, TFT_DARKGREY);
        draw_text(2, 123, hints, TFT_LIGHTGREY, TFT_DARKGREY);
    }

    void draw_level_meter(int x, int y, int w, int h, float level_db, float peak_db = -60) {
        // Background
        fill_rect(x, y, w, h, TFT_DARKGREY);
        
        // Level bar (green to yellow to red)
        int level_h = static_cast<int>((level_db + 60.0f) / 60.0f * h);
        level_h = clamp(level_h, 0, h);
        
        uint16_t color = level_db > -6 ? TFT_RED : (level_db > -12 ? TFT_YELLOW : TFT_GREEN);
        fill_rect(x, y + h - level_h, w, level_h, color);
        
        // Peak marker
        int peak_y = y + h - static_cast<int>((peak_db + 60.0f) / 60.0f * h);
        if (peak_y >= y && peak_y < y + h) {
            draw_line(x, peak_y, x + w - 1, peak_y, TFT_WHITE);
        }
    }

    void draw_granular_buffer(int x, int y, int w, int h, const GranularEngine& grain) {
        float buf[128];
        grain.get_buffer_display(buf, 128);
        
        fill_rect(x, y, w, h, TFT_BLACK);
        draw_rect(x, y, w, h, TFT_DARKGREY);
        
        int center_y = y + h / 2;
        int scale = h / 2 - 2;
        
        for (int i = 0; i < w; ++i) {
            float v = buf[(i * 128) / w];
            int py = center_y - static_cast<int>(v * scale);
            draw_pixel(x + i, py, TFT_CYAN);
        }
        
        // Write position marker
        int wp = static_cast<int>((float)grain.get_write_pos() / grain.get_buffer_size() * w);
        draw_line(x + wp, y, x + wp, y + h - 1, TFT_RED);
    }

    void draw_ca_grid(int x, int y, int cell_w, int cell_h, const uint8_t* grid, uint8_t cursor_x, uint8_t cursor_y) {
        for (uint8_t gy = 0; gy < 8; ++gy) {
            for (uint8_t gx = 0; gx < 16; ++gx) {
                uint16_t color = grid[gy * 16 + gx] ? TFT_WHITE : TFT_DARKGREY;
                if (gx == cursor_x && gy == cursor_y) color = TFT_YELLOW;
                fill_rect(x + gx * cell_w, y + gy * cell_h, cell_w - 1, cell_h - 1, color);
            }
        }
    }

    void draw_keyboard(int x, int y, int w, int h, uint8_t root_note, const uint8_t* pressed, size_t pressed_count) {
        // Draw mini keyboard showing pressed notes
        fill_rect(x, y, w, h, TFT_BLACK);
        draw_rect(x, y, w, h, TFT_DARKGREY);
        
        // 12 keys per octave
        int key_w = w / 12;
        for (int i = 0; i < 12; ++i) {
            uint8_t note = (root_note + i) % 12;
            bool is_black = (note == 1 || note == 3 || note == 6 || note == 8 || note == 10);
            uint16_t color = is_black ? TFT_DARKGREY : TFT_LIGHTGREY;
            
            // Check if pressed
            for (size_t j = 0; j < pressed_count; ++j) {
                if (pressed[j] % 12 == note) {
                    color = TFT_YELLOW;
                    break;
                }
            }
            
            fill_rect(x + i * key_w, y, key_w - 1, h, color);
        }
    }

    uint16_t fps() const { return fps_counter_; }

    private:
    void update_fps() {
        uint32_t now = millis();
        fps_counter_++;
        if (now - last_fps_time_ >= 1000) {
            last_fps_time_ = now;
            fps_counter_ = 0;
        }
    }

    inline int clamp(int v, int min_v, int max_v) {
        return v < min_v ? min_v : (v > max_v ? max_v : v);
    }

    bool dirty_;
    uint16_t fps_counter_;
    uint32_t last_fps_time_;
};

} // namespace mdma