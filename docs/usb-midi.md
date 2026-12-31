# Experimental USB-MIDI device

LittleSeed's Cardputer ADV can expose a USB MIDI device to a computer or a
standalone multi-device USB MIDI host/router. MDMA's FM-1 is also a USB MIDI device.
Use an actual host between them, not a passive USB-C to USB-C cable. The
[Cardputer ADV hardware documentation](https://docs.m5stack.com/en/core/Cardputer-Adv)
links its Stamp-S3A schematic, which shows fixed CC pull-down resistors rather
than a dynamically configured USB host connector. The [M-VAVE product page](https://www.m-vave.com/product?id=fm-1)
identifies the other 3.5mm MIDI port as input only, separate from audio output.

## Isolated build and host test

The production/default build stays in hardware CDC/JTAG mode. The new probe is
an explicit alternate build profile, not a release and not yet a routed instrument:

```sh
make usb-midi-test
SEED_USB_MIDI_PROBE=1 make firmware
```

Use the pinned Arduino CLI 1.4.1 and Espressif core 3.3.10 described in
[Development](development.md#cardputer-adv-firmware). The opt-in profile writes
`build/littleseed-usb-midi-probe.bin` and a separate flash-profile directory.
Do not substitute it for a stable firmware binary. No firmware upload is part
of either command.

The ESP32-S3's hardware CDC/JTAG and TinyUSB device share the native USB PHY.
The probe uses TinyUSB mode (`USBMode=default`, `CDCOnBoot=default`), one
explicit CDC console and one explicitly registered MIDI interface; do not combine
this profile with the hardware CDC console or an auto-started CDC interface.
The emulator UART path remains available; the alternative CDC console is
compiled but has not been tested over USB on a physical Cardputer. The probe
does not rely on a USB host driver, external VBUS or added descriptors from a
second library.

## Transport boundary

The device uses Espressif's pinned USBMIDI MIDI 1.0 packet API, not USB audio.
It accepts cable zero, channel voice messages and Clock/Start/Continue/Stop
(F8/FA/FB/FC), checks CIN and data bytes, and discards malformed, SysEx or other
system traffic. No running status is reconstructed across USB packets.
A single UI/control-task owner may poll at most eight packets per call. Events
include source = USB, connection epoch, and message bytes. The RX callback
does not send anything; a caller must intentionally call `sendLocal` and hold
the current armed epoch. Writes return the backend success/failure without
retry. Clock role is explicitly none, local leader or remote leader; local
clock cannot echo received clock. BLE and USB must have a single shared clock
owner when integrated, never two independent leaders. The USB probe rejects
a simultaneous BLE probe definition until that shared owner is available.

On link change or explicit disarm the epoch advances and the transport will not
rearm itself. The owner must drain pending packets and explicitly arm again.
A bounded drain is not proof that no newly arriving packet exists. Polling
observes USB mount and suspend state; a complete unplug/replug between polls
may not be detectable, and the USB stack's runtime behavior needs physical
qualification. No notes or control changes are synthesized by disarming; a
future engine owner must release source-local notes on epoch changes, and avoid
forwarding RX as local TX. Do not connect a DAW feedback/Thru route.

In the compiled probe, the MIDI descriptor is registered and the device polls
while disarmed. No transport owner has access from the keyboard/audio engine
yet. It does not receive audible MIDI notes, sync the sequencer, emit clock,
or control MDMA at this stage. This avoids automatic sends and unrequested
changes to stock keyboard, playback and session behavior.

The host test exercises the same transport template with a fake packet device:
validation across 256 status bytes, cable/CIN and data errors, bounded stale
drain, explicit arm/epoch, no echo or auto-send, write failure, unplug/reconnect,
and directional clock. It does not test actual USB enumeration, descriptors on
the wire, latency, timing, CDC console usability, heap use or real audio stability.

## Local qualification on ESP32-S3 toolchain

A source checkout at b83ac3a was compiled with the pinned toolchain and
compared with the probe-disabled and probe-enabled builds. All use the
standard 1,310,720-byte application partition:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Baseline | 974,375 | 164,404 | 974,528 |
| Stock, USB probe disabled | 974,375 | 164,404 | 974,528 |
| USB MIDI probe | 1,039,075 | 196,740 | 1,039,216 |

The stock ELF defines no USB MIDI transport or USBMIDI symbols; its text,
data and BSS totals match the baseline. The stock binary differences were
only application metadata (ELF digest, build time) and image checksum/hash.
The probe's linked ELF includes the MIDI packet reader and explicit CDC interface;
the write path is compiled in its translation unit and exercised by the fake
transport, but is not retained in the probe ELF because no owner uses it.
The full native host suite and source checks passed. Address/undefined
sanitizers passed the focused test (leak detection unavailable under the
sandbox). This is cross-compilation evidence, not an instrument test.
The compiler's static RAM estimate is not measured runtime heap headroom.
