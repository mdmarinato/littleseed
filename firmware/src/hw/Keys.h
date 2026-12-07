#pragma once

#include <cstdint>
#include <cstring>
#include <M5Cardputer.h>
#include "../../../lib/mdma_core/src/Event.h"

namespace mdma {

// Key mapping for Cardputer ADV 56-key keyboard (4 rows x 14 cols)
// TCA8418 keypad scanner via I2C
class Keys {
public:
    // Public key indices for the 56-key Cardputer ADV keyboard
    static constexpr uint8_t KI_FN = 0;
    static constexpr uint8_t KI_OPT = 1;
    static constexpr uint8_t KI_ALT = 2;
    static constexpr uint8_t KI_CTRL = 3;
    static constexpr uint8_t KI_SHIFT = 4;
    static constexpr uint8_t KI_TAB = 5;
    static constexpr uint8_t KI_UP = 6;
    static constexpr uint8_t KI_DOWN = 7;
    static constexpr uint8_t KI_LEFT = 8;
    static constexpr uint8_t KI_RIGHT = 9;
    static constexpr uint8_t KI_ENTER = 10;
    static constexpr uint8_t KI_BACKSPACE = 11;
    static constexpr uint8_t KI_SPACE = 12;
    static constexpr uint8_t KI_BACKTICK = 13;
    static constexpr uint8_t KI_1 = 14;
    static constexpr uint8_t KI_2 = 15;
    static constexpr uint8_t KI_3 = 16;
    static constexpr uint8_t KI_4 = 17;
    static constexpr uint8_t KI_5 = 18;
    static constexpr uint8_t KI_6 = 19;
    static constexpr uint8_t KI_7 = 20;
    static constexpr uint8_t KI_8 = 21;
    static constexpr uint8_t KI_9 = 22;
    static constexpr uint8_t KI_0 = 23;
    static constexpr uint8_t KI_MINUS = 24;
    static constexpr uint8_t KI_EQUALS = 25;
    static constexpr uint8_t KI_Q = 26;
    static constexpr uint8_t KI_W = 27;
    static constexpr uint8_t KI_E = 28;
    static constexpr uint8_t KI_R = 29;
    static constexpr uint8_t KI_T = 30;
    static constexpr uint8_t KI_Y = 31;
    static constexpr uint8_t KI_U = 32;
    static constexpr uint8_t KI_I = 33;
    static constexpr uint8_t KI_O = 34;
    static constexpr uint8_t KI_P = 35;
    static constexpr uint8_t KI_LBRACKET = 36;
    static constexpr uint8_t KI_RBRACKET = 37;
    static constexpr uint8_t KI_BACKSLASH = 38;
    static constexpr uint8_t KI_A = 39;
    static constexpr uint8_t KI_S = 40;
    static constexpr uint8_t KI_D = 41;
    static constexpr uint8_t KI_F = 42;
    static constexpr uint8_t KI_G = 43;
    static constexpr uint8_t KI_H = 44;
    static constexpr uint8_t KI_J = 45;
    static constexpr uint8_t KI_K = 46;
    static constexpr uint8_t KI_L = 47;
    static constexpr uint8_t KI_SEMICOLON = 48;
    static constexpr uint8_t KI_QUOTE = 49;
    static constexpr uint8_t KI_ENTER2 = 50;
    static constexpr uint8_t KI_Z = 51;
    static constexpr uint8_t KI_X = 52;
    static constexpr uint8_t KI_C = 53;
    static constexpr uint8_t KI_V = 54;
    static constexpr uint8_t KI_B = 55;

    Keys() : last_keys_(), pressed_keys_(), 
             fn_pressed_(false), opt_pressed_(false), alt_pressed_(false), ctrl_pressed_(false), shift_pressed_(false),
             last_update_(0) {}

    void begin() {
        M5Cardputer.Keyboard.begin();
        std::fill_n(last_keys_, 56, false);
        std::fill_n(pressed_keys_, 56, false);
    }

    void update() {
        M5Cardputer.Keyboard.updateKeysState();
        auto& ks = M5Cardputer.Keyboard.keysState();

        bool keys[56] = {false};
        
        keys[0] = ks.fn;
        keys[1] = ks.opt;
        keys[2] = ks.alt;
        keys[3] = ks.ctrl;
        keys[4] = ks.shift;
        keys[5] = ks.tab;
        keys[6] = false;
        keys[7] = false;
        keys[8] = false;
        keys[9] = false;
        keys[10] = ks.enter;
        keys[11] = ks.del;
        keys[12] = ks.space;
        
        for (uint8_t hid : ks.hid_keys) {
            switch (hid) {
                case 0x35: keys[13] = true; break;
                case 0x1E: keys[14] = true; break;
                case 0x1F: keys[15] = true; break;
                case 0x20: keys[16] = true; break;
                case 0x21: keys[17] = true; break;
                case 0x22: keys[18] = true; break;
                case 0x23: keys[19] = true; break;
                case 0x24: keys[20] = true; break;
                case 0x25: keys[21] = true; break;
                case 0x26: keys[22] = true; break;
                case 0x27: keys[23] = true; break;
                case 0x2D: keys[24] = true; break;
                case 0x2E: keys[25] = true; break;
            }
        }
        
        for (uint8_t hid : ks.hid_keys) {
            switch (hid) {
                case 0x14: keys[26] = true; break;
                case 0x1A: keys[27] = true; break;
                case 0x08: keys[28] = true; break;
                case 0x15: keys[29] = true; break;
                case 0x17: keys[30] = true; break;
                case 0x1C: keys[31] = true; break;
                case 0x18: keys[32] = true; break;
                case 0x0C: keys[33] = true; break;
                case 0x12: keys[34] = true; break;
                case 0x13: keys[35] = true; break;
                case 0x2F: keys[36] = true; break;
                case 0x30: keys[37] = true; break;
                case 0x31: keys[38] = true; break;
            }
        }
        
        for (uint8_t hid : ks.hid_keys) {
            switch (hid) {
                case 0x04: keys[39] = true; break;
                case 0x16: keys[40] = true; break;
                case 0x07: keys[41] = true; break;
                case 0x09: keys[42] = true; break;
                case 0x0A: keys[43] = true; break;
                case 0x0B: keys[44] = true; break;
                case 0x0D: keys[45] = true; break;
                case 0x0E: keys[46] = true; break;
                case 0x0F: keys[47] = true; break;
                case 0x33: keys[48] = true; break;
                case 0x34: keys[49] = true; break;
            }
        }
        
        for (uint8_t hid : ks.hid_keys) {
            switch (hid) {
                case 0x1D: keys[51] = true; break;
                case 0x1B: keys[52] = true; break;
                case 0x06: keys[53] = true; break;
                case 0x19: keys[54] = true; break;
                case 0x05: keys[55] = true; break;
            }
        }

        for (int i = 0; i < 56; ++i) {
            bool pressed = keys[i];
            bool was_pressed = last_keys_[i];
            
            if (pressed && !was_pressed) {
                handle_key_down(i);
                pressed_keys_[i] = true;
            } else if (!pressed && was_pressed) {
                handle_key_up(i);
                pressed_keys_[i] = false;
            }
            last_keys_[i] = pressed;
        }
    }

    bool is_pressed(uint8_t key_idx) const {
        return key_idx < 56 && pressed_keys_[key_idx];
    }

    bool is_fn() const { return fn_pressed_; }
    bool is_opt() const { return opt_pressed_; }
    bool is_alt() const { return alt_pressed_; }
    bool is_ctrl() const { return ctrl_pressed_; }
    bool is_shift() const { return shift_pressed_; }

    bool up_pressed() const { return false; }
    bool down_pressed() const { return false; }
    bool left_pressed() const { return false; }
    bool right_pressed() const { return false; }

    void get_state_string(char* buf, size_t len) const {
        int count = 0;
        for (int i = 0; i < 56 && count < len - 1; ++i) {
            if (pressed_keys_[i]) {
                buf[count++] = '0' + (i % 10);
            }
        }
        buf[count] = '\0';
    }

private:

    bool last_keys_[56];
    bool pressed_keys_[56];
    bool fn_pressed_, opt_pressed_, alt_pressed_, ctrl_pressed_, shift_pressed_;
    uint32_t last_update_;

    void handle_key_down(uint8_t idx) {
        switch (idx) {
            case KI_FN: fn_pressed_ = true; break;
            case KI_OPT: opt_pressed_ = true; break;
            case KI_ALT: alt_pressed_ = true; break;
            case KI_CTRL: ctrl_pressed_ = true; break;
            case KI_SHIFT: shift_pressed_ = true; break;
        }
    }

    void handle_key_up(uint8_t idx) {
        switch (idx) {
            case KI_FN: fn_pressed_ = false; break;
            case KI_OPT: opt_pressed_ = false; break;
            case KI_ALT: alt_pressed_ = false; break;
            case KI_CTRL: ctrl_pressed_ = false; break;
            case KI_SHIFT: shift_pressed_ = false; break;
        }
    }

    int8_t key_to_ascii(uint8_t idx) {
        static const char keymap[56] = {
            0, 0, 0, 0, 0, '\t', 0, 0, 0, 0, '\r', '\b', ' ',
            '`','1','2','3','4','5','6','7','8','9','0','-','=',
            'q','w','e','r','t','y','u','i','o','p','[',']','\\',
            'a','s','d','f','g','h','j','k','l',';','\'',0,
            'z','x','c','v','b'
        };
        if (idx < 56) return keymap[idx];
        return 0;
    }
};

} // namespace mdma