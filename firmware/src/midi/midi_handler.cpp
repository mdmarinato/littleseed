/**
 * MIDI Handler Implementation - USB Device/Host + BLE MIDI for Cardputer ADV
 */

#include "midi/midi_handler.h"
#include <USB-MIDI.h>
#include <BLEMIDI_Transport.h>
#include <BLEMIDI_ESP32.h>
#include <hardware/usbh_host.h>
#include <hardware/usbh_midi.h>

MIDI_Handler::MIDI_Handler() {
    // Constructor - initialization in begin()
}

MIDI_Handler::~MIDI_Handler() {
    if (usb_midi_) {
        delete usb_midi_;
        usb_midi_ = nullptr;
    }
    if (ble_midi_) {
        delete ble_midi_;
        ble_midi_ = nullptr;
    }
    if (usb_host_) {
        usbh_host_uninstall(usb_host_);
        usb_host_ = nullptr;
    }
}

bool MIDI_Handler::begin() {
    // Initialize USB Device MIDI (Cardputer as MIDI device)
    if (usb_device_enabled_) {
        usb_midi_ = new midi::MidiInterface<midi::SerialMIDI<HardwareSerial>>(Serial);
        usb_midi_->begin();
        usb_midi_->setHandleNoteOn([this](uint8_t ch, uint8_t note, uint8_t vel) {
            rx_count_++;
            if (note_on_cb_) note_on_cb_(ch, note, vel);
            if (thru_enabled_) sendToAllOutputs(0, (uint8_t[]){0x90 | (ch & 0xF), note, vel}, 3);
        });
        usb_midi_->setHandleNoteOff([this](uint8_t ch, uint8_t note, uint8_t vel) {
            rx_count_++;
            if (note_off_cb_) note_off_cb_(ch, note);
            if (thru_enabled_) sendToAllOutputs(0, (uint8_t[]){0x80 | (ch & 0xF), note, vel}, 3);
        });
        usb_midi_->setHandleControlChange([this](uint8_t ch, uint8_t cc, uint8_t val) {
            rx_count_++;
            if (cc_cb_) cc_cb_(ch, cc, val);
            if (thru_enabled_) sendToAllOutputs(0, (uint8_t[]){0xB0 | (ch & 0xF), cc, val}, 3);
        });
        usb_midi_->setHandlePitchBend([this](uint8_t ch, int16_t val) {
            rx_count_++;
            if (pb_cb_) pb_cb_(ch, val);
            if (thru_enabled_) sendToAllOutputs(0, (uint8_t[]){0xE0 | (ch & 0xF), (uint8_t)(val & 0x7F), (uint8_t)((val >> 7) & 0x7F)}, 3);
        });
        usb_midi_->setHandleAfterTouchChannel([this](uint8_t ch, uint8_t pressure) {
            rx_count_++;
            if (cp_cb_) cp_cb_(ch, pressure);
            if (thru_enabled_) sendToAllOutputs(0, (uint8_t[]){0xD0 | (ch & 0xF), pressure}, 2);
        });
        usb_midi_->setHandleAfterTouchPoly([this](uint8_t ch, uint8_t note, uint8_t pressure) {
            rx_count_++;
            if (pp_cb_) pp_cb_(ch, note, pressure);
            if (thru_enabled_) sendToAllOutputs(0, (uint8_t[]){0xA0 | (ch & 0xF), note, pressure}, 3);
        });
        usb_midi_->setHandleProgramChange([this](uint8_t ch, uint8_t program) {
            rx_count_++;
            if (pc_cb_) pc_cb_(ch, program);
            if (thru_enabled_) sendToAllOutputs(0, (uint8_t[]){0xC0 | (ch & 0xF), program}, 2);
        });
        usb_device_connected_ = true;
    }

    // Initialize USB Host MIDI (Cardputer hosting MIDI controllers)
    if (usb_host_enabled_) {
        usbh_host_config_t host_config = {
            .intr_flags = ESP_INTR_FLAG_LEVEL1,
        };
        esp_err_t err = usbh_host_install(&host_config);
        if (err == ESP_OK) {
            usbh_midi_config_t midi_config = {
                .new_dev_cb = nullptr,
                .gone_dev_cb = nullptr,
                .midi_cb = usbHostMIDICallback,
                .user_ctx = this
            };
            err = usbh_midi_install(&midi_config);
            if (err == ESP_OK) {
                // USB Host MIDI installed successfully
                usb_host_connected_ = true;
            }
        }
    }

    // Initialize BLE MIDI
    if (ble_enabled_) {
        ble_midi_ = new BLEMIDI_ESP32("Cardputer ADV", bleMIDICallback, this);
        if (ble_midi_->begin()) {
            ble_connected_ = ble_midi_->isConnected();
        }
    }

    return true;
}

void MIDI_Handler::update(uint32_t now_ms) {
    // Process USB Device MIDI
    if (usb_device_enabled_ && usb_midi_) {
        usb_midi_->read();
    }

    // Process USB Host MIDI
    if (usb_host_enabled_ && usb_host_) {
        usbh_host_handle_events(0);
    }

    // Process BLE MIDI
    if (ble_enabled_ && ble_midi_) {
        ble_midi_->update();
        ble_connected_ = ble_midi_->isConnected();
    }

    // Handle MIDI Clock
    if (clock_running_ && clock_interval_ms_ > 0) {
        if (now_ms - last_clock_ms_ >= clock_interval_ms_) {
            sendClock();
            last_clock_ms_ = now_ms;
        }
    }
}

void MIDI_Handler::handleUSBDeviceMIDI() {
    if (usb_midi_) {
        usb_midi_->read();
    }
}

void MIDI_Handler::handleUSBHostMIDI() {
    if (usb_host_) {
        usbh_host_handle_events(0);
    }
}

void MIDI_Handler::handleBLEMIDI() {
    if (ble_midi_) {
        ble_midi_->update();
        ble_connected_ = ble_midi_->isConnected();
    }
}

void MIDI_Handler::sendNoteOn(uint8_t channel, uint8_t note, uint8_t velocity) {
    uint8_t msg[3] = {0x90 | (channel & 0xF), note & 0x7F, velocity & 0x7F};
    sendToAllOutputs(0, msg, 3);
    tx_count_++;
}

void MIDI_Handler::sendNoteOff(uint8_t channel, uint8_t note, uint8_t velocity) {
    uint8_t msg[3] = {0x80 | (channel & 0xF), note & 0x7F, velocity & 0x7F};
    sendToAllOutputs(0, msg, 3);
    tx_count_++;
}

void MIDI_Handler::sendCC(uint8_t channel, uint8_t cc, uint8_t value) {
    uint8_t msg[3] = {0xB0 | (channel & 0xF), cc & 0x7F, value & 0x7F};
    sendToAllOutputs(0, msg, 3);
    tx_count_++;
}

void MIDI_Handler::sendPitchBend(uint8_t channel, int16_t value) {
    value += 8192; // Convert to 0-16383 range
    uint8_t msg[3] = {0xE0 | (channel & 0xF), (uint8_t)(value & 0x7F), (uint8_t)((value >> 7) & 0x7F)};
    sendToAllOutputs(0, msg, 3);
    tx_count_++;
}

void MIDI_Handler::sendProgramChange(uint8_t channel, uint8_t program) {
    uint8_t msg[2] = {0xC0 | (channel & 0xF), program & 0x7F};
    sendToAllOutputs(0, msg, 2);
    tx_count_++;
}

void MIDI_Handler::sendClock() {
    uint8_t msg[1] = {0xF8};
    sendToAllOutputs(0, msg, 1);
    tx_count_++;
}

void MIDI_Handler::sendStart() {
    uint8_t msg[1] = {0xFA};
    sendToAllOutputs(0, msg, 1);
    tx_count_++;
    clock_running_ = true;
    last_clock_ms_ = millis();
}

void MIDI_Handler::sendStop() {
    uint8_t msg[1] = {0xFC};
    sendToAllOutputs(0, msg, 1);
    tx_count_++;
    clock_running_ = false;
}

void MIDI_Handler::sendContinue() {
    uint8_t msg[1] = {0xFB};
    sendToAllOutputs(0, msg, 1);
    tx_count_++;
    clock_running_ = true;
}

void MIDI_Handler::sendActiveSensing() {
    uint8_t msg[1] = {0xFE};
    sendToAllOutputs(0, msg, 1);
    tx_count_++;
}

void MIDI_Handler::handleMIDIMessage(uint8_t cable, const uint8_t* data, uint16_t length) {
    if (length == 0) return;
    
    uint8_t status = data[0];
    uint8_t channel = status & 0xF;
    uint8_t type = status & 0xF0;
    
    rx_count_++;
    
    switch (type) {
        case 0x80: // Note Off
            if (length >= 3 && note_off_cb_) note_off_cb_(channel, data[1]);
            break;
        case 0x90: // Note On
            if (length >= 3) {
                if (data[2] == 0) {
                    if (note_off_cb_) note_off_cb_(channel, data[1]);
                } else if (note_on_cb_) {
                    note_on_cb_(channel, data[1], data[2]);
                }
            }
            break;
        case 0xA0: // Poly Pressure
            if (length >= 3 && pp_cb_) pp_cb_(channel, data[1], data[2]);
            break;
        case 0xB0: // Control Change
            if (length >= 3 && cc_cb_) cc_cb_(channel, data[1], data[2]);
            break;
        case 0xC0: // Program Change
            if (length >= 2 && pc_cb_) pc_cb_(channel, data[1]);
            break;
        case 0xD0: // Channel Pressure
            if (length >= 2 && cp_cb_) cp_cb_(channel, data[1]);
            break;
        case 0xE0: // Pitch Bend
            if (length >= 3 && pb_cb_) {
                int16_t value = (data[2] << 7) | data[1];
                value -= 8192; // Convert to signed
                pb_cb_(channel, value);
            }
            break;
    }
    
    if (thru_enabled_) {
        sendToAllOutputs(cable, data, length);
    }
}

void MIDI_Handler::processMIDIByte(uint8_t byte) {
    // Running status parser for serial MIDI
    static uint8_t running_status = 0;
    static uint8_t buffer[3];
    static uint8_t buffer_idx = 0;
    static uint8_t expected_len = 0;
    
    if (byte & 0x80) {
        // Status byte
        running_status = byte;
        buffer[0] = byte;
        buffer_idx = 1;
        
        uint8_t type = byte & 0xF0;
        if (type == 0xC0 || type == 0xD0) expected_len = 2;
        else if (type == 0xF0) expected_len = 1; // System messages handled separately
        else expected_len = 3;
    } else {
        // Data byte
        if (buffer_idx == 0) return; // No running status
        buffer[buffer_idx++] = byte;
        
        if (buffer_idx >= expected_len) {
            handleMIDIMessage(0, buffer, buffer_idx);
            buffer_idx = 0;
        }
    }
}

void MIDI_Handler::sendToAllOutputs(uint8_t cable, const uint8_t* data, uint16_t length) {
    // USB Device
    if (usb_device_enabled_ && usb_midi_ && usb_device_connected_) {
        // Send via USB MIDI interface
        // Implementation depends on USB-MIDI library specifics
    }
    
    // USB Host
    if (usb_host_enabled_ && midi_dev_) {
        usbh_midi_transmit(midi_dev_, cable, data, length, 100);
    }
    
    // BLE
    if (ble_enabled_ && ble_midi_ && ble_connected_) {
        ble_midi_->send(data, length);
    }
}

void MIDI_Handler::usbHostMIDICallback(usbh_midi_dev_handle_t dev, uint8_t cable, const uint8_t* data, uint16_t len, void* ctx) {
    MIDI_Handler* self = static_cast<MIDI_Handler*>(ctx);
    if (self) {
        self->handleMIDIMessage(cable, data, len);
        self->midi_dev_ = dev;
        self->usb_host_connected_ = true;
    }
}

void MIDI_Handler::bleMIDICallback(uint8_t* data, uint16_t len, void* ctx) {
    MIDI_Handler* self = static_cast<MIDI_Handler*>(ctx);
    if (self) {
        self->handleMIDIMessage(0, data, len);
        self->ble_connected_ = true;
    }
}