// SPDX-License-Identifier: MIT
#ifdef SEED_USB_MIDI_PROBE
#if defined(SEED_BLE_MIDI_PROBE)
#error "Select one MIDI transport until the shared owner is integrated"
#endif
#include <Arduino.h>
#if ARDUINO_USB_MODE != 0 || ARDUINO_USB_CDC_ON_BOOT != 0
#error "USB MIDI probe requires TinyUSB device mode and explicit composite CDC"
#endif
#include <USB.h>
#include <USBMIDI.h>
#include <tusb.h>
#include "usb_midi_device.h"

namespace seed::usb_midi {
namespace {
// Register one MIDI interface before USB.begin initializes the descriptor.
USBMIDI midi("LittleSeed MIDI");
DevicePort port;
DeviceTransport transport(port);
bool started=false;
}
bool beginDevice() {
    if (started) return true;
    midi.begin();
    USB.productName("LittleSeed USB MIDI Probe");
    started=USB.begin();
    return started;
}
bool DevicePort::ready() const {
    return started && tud_mounted() && !tud_suspended() && tud_midi_mounted();
}
bool DevicePort::read(Packet& packet) {
    midiEventPacket_t raw{};
    if (!midi.readPacket(&raw)) return false;
    packet={raw.header,raw.byte1,raw.byte2,raw.byte3};
    return true;
}
bool DevicePort::write(Packet& packet) {
    midiEventPacket_t raw{packet.header,packet.status,packet.data1,packet.data2};
    return midi.writePacket(&raw);
}
DeviceTransport& device() { return transport; }
}
#endif
