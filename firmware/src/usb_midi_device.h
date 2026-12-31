// SPDX-License-Identifier: MIT
#pragma once
#ifdef SEED_USB_MIDI_PROBE
#include "usb_midi_transport.h"

namespace seed::usb_midi {

class DevicePort {
public:
    bool ready() const;
    bool read(Packet& packet);
    bool write(Packet& packet);
};

using DeviceTransport=Transport<DevicePort>;
// Access only from the UI/control task. A later owner must explicitly arm.
DeviceTransport& device();
bool beginDevice();
}
#endif
