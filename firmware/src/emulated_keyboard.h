// SPDX-License-Identifier: MIT
#pragma once

#include <Arduino.h>
#include <algorithm>
#include <utility/Keyboard/KeyboardReader/KeyboardReader.h>
#include <utility/Adafruit_TCA8418/Adafruit_TCA8418.h>
#include <utility/Adafruit_TCA8418/Adafruit_TCA8418_registers.h>

namespace seed {

// Only ADV-emu uses this reader. The physical Cardputer keeps M5Stack's
// interrupt-driven keyboard. Poll the already emulated active-low pin so
// installing the GPIO handler cannot use the guest's small ipc1 stack.
class EmulatedKeyboard final : public KeyboardReader {
public:
    void begin() override {
        pinMode(interruptPin, INPUT);
        ready_ = chip_.begin();
        if (!ready_) return;
        chip_.matrix(7, 8);
        chip_.flush();
        chip_.enableInterrupts();
    }

    void update() override {
        if (!ready_ || digitalRead(interruptPin) != LOW) return;
        const auto event = chip_.getEvent();
        // Consume at most one event per loop, as the hardware reader does.
        chip_.writeRegister8(TCA8418_REG_INT_STAT, 1);
        const unsigned code = event & 0x7fu;
        if (!code) return;
        const unsigned row = (code - 1) / 10;
        const unsigned col = (code - 1) % 10;
        if (row >= 7 || col >= 8) return;

        // 7×8 TCA matrix to 14×4 Cardputer coordinates, matching M5Stack's
        // MIT-licensed TCA8418KeyboardReader mapping.
        Point2D_t point{static_cast<int>(2 * row + (col >= 4)), static_cast<int>((col + 4) % 4)};
        const auto found = std::find(_key_list.begin(), _key_list.end(), point);
        if (event & 0x80u) {
            if (found == _key_list.end()) _key_list.push_back(point);
        } else if (found != _key_list.end()) {
            _key_list.erase(found);
        }
    }

private:
    static constexpr int interruptPin = 11;
    Adafruit_TCA8418 chip_;
    bool ready_ = false;
};

} // namespace seed
