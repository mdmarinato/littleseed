/**
 * MIDI Handler - USB Device/Host + BLE MIDI for Cardputer ADV
 */

#ifndef MIDI_HANDLER_H
#define MIDI_HANDLER_H

#include <Arduino.h>
#include <USB-MIDI.h>
#include <BLEMIDI_Transport.h>
#include <BLEMIDI_ESP32.h>
#include <hardware/usbh_host.h>
#include <hardware/usbh_midi.h>

// Callbacks
using NoteOnCallback = std::function<void(uint8_t channel, uint8_t note, uint8_t velocity)>;
using NoteOffCallback = std::function<void(uint8_t channel, uint8_t note)>;
using CCCallback = std::function<void(uint8_t channel, uint8_t cc, uint8_t value)>;
using PitchBendCallback = std::function<void(uint8_t channel, int16_t value)>;
using PressureCallback = std::function<void(uint8_t channel, uint8_t pressure)>;
using PolyPressureCallback = std::function<void(uint8_t channel, uint8_t note, uint8_t pressure)>;
using ProgramChangeCallback = std::function<void(uint8_t channel, uint8_t program)>;

class MIDI_Handler {
public:
    MIDI_Handler();
    ~MIDI_Handler();
    
    bool begin();
    void update(uint32_t now_ms);
    
    // USB Device MIDI (Cardputer as MIDI device)
    void handleUSBDeviceMIDI();
    
    // USB Host MIDI (Cardputer hosting MIDI controllers)
    void handleUSBHostMIDI();
    
    // BLE MIDI
    void handleBLEMIDI();
    
    // Send MIDI out
    void sendNoteOn(uint8_t channel, uint8_t note, uint8_t velocity);
    void sendNoteOff(uint8_t channel, uint8_t note, uint8_t velocity = 64);
    void sendCC(uint8_t channel, uint8_t cc, uint8_t value);
    void sendPitchBend(uint8_t channel, int16_t value);
    void sendProgramChange(uint8_t channel, uint8_t program);
    void sendClock();
    void sendStart();
    void sendStop();
    void sendContinue();
    void sendActiveSensing();
    
    // Callbacks
    void setNoteOnCallback(NoteOnCallback cb) { note_on_cb_ = cb; }
    void setNoteOffCallback(NoteOffCallback cb) { note_off_cb_ = cb; }
    void setCCCallback(CCCallback cb) { cc_cb_ = cb; }
    void setPitchBendCallback(PitchBendCallback cb) { pb_cb_ = cb; }
    void setChannelPressureCallback(PressureCallback cb) { cp_cb_ = cb; }
    void setPolyPressureCallback(PolyPressureCallback cb) { pp_cb_ = cb; }
    void setProgramChangeCallback(ProgramChangeCallback cb) { pc_cb_ = cb; }
    
    // Configuration
    void setUSBDeviceEnabled(bool enabled) { usb_device_enabled_ = enabled; }
    void setUSBHostEnabled(bool enabled) { usb_host_enabled_ = enabled; }
    void setBLEEnabled(bool enabled) { ble_enabled_ = enabled; }
    void setThruEnabled(bool enabled) { thru_enabled_ = enabled; }
    
    // Status
    bool isUSBDeviceConnected() const { return usb_device_connected_; }
    bool isUSBHostConnected() const { return usb_host_connected_; }
    bool isBLEConnected() const { return ble_connected_; }
    uint32_t getRxMessageCount() const { return rx_count_; }
    uint32_t getTxMessageCount() const { return tx_count_; }
    
private:
    // MIDI interfaces
    midi::MidiInterface<midi::SerialMIDI<HardwareSerial>>* usb_midi_ = nullptr;
    BLEMIDI_ESP32* ble_midi_ = nullptr;
    
    // USB Host
    usbh_host_handle_t usb_host_ = nullptr;
    usbh_midi_dev_handle_t midi_dev_ = nullptr;
    
    // Callbacks
    NoteOnCallback note_on_cb_;
    NoteOffCallback note_off_cb_;
    CCCallback cc_cb_;
    PitchBendCallback pb_cb_;
    PressureCallback cp_cb_;
    PolyPressureCallback pp_cb_;
    ProgramChangeCallback pc_cb_;
    
    // Settings
    bool usb_device_enabled_ = true;
    bool usb_host_enabled_ = true;
    bool ble_enabled_ = true;
    bool thru_enabled_ = false;
    
    // State
    bool usb_device_connected_ = false;
    bool usb_host_connected_ = false;
    bool ble_connected_ = false;
    
    // Statistics
    uint32_t rx_count_ = 0;
    uint32_t tx_count_ = 0;
    
    // MIDI Clock
    uint32_t clock_interval_ms_ = 0; // 0 = external clock
    uint32_t last_clock_ms_ = 0;
    bool clock_running_ = false;
    
    // Private methods
    void handleMIDIMessage(uint8_t cable, const uint8_t* data, uint16_t length);
    void processMIDIByte(uint8_t byte);
    void sendToAllOutputs(uint8_t cable, const uint8_t* data, uint16_t length);
    
    // USB Host callbacks
    static void usbHostMIDICallback(usbh_midi_dev_handle_t dev, uint8_t cable, const uint8_t* data, uint16_t len, void* ctx);
    
    // BLE callbacks
    static void bleMIDICallback(uint8_t* data, uint16_t len, void* ctx);
};

#endif // MIDI_HANDLER_H