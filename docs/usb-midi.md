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
an explicit alternate build profile, not a release:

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
qualification. No MIDI note or control changes are synthesized by disarming; the
audio owner clears only its source-local RX key ledger on an epoch change. It
never forwards RX as local TX. Do not connect a DAW feedback/Thru route.

## Explicit local roles

Mount on a USB MIDI host that exposes separate input and output and route
LittleSeed's output to MDMA's input. Disable MIDI Thru/feedback and other
clock leaders. On the Cardputer, enter one command at a time:

| Command | Effect |
| --- | --- |
| `usb status` | Reports mount/off/fault or explicit role and source-local held RX key count. |
| `usb arm monitor` | Inspect received note events without sending MIDI or modifying audio. |
| `usb arm leader` | LittleSeed is the single local MIDI clock leader. Stop and play from a fresh local start if already running. |
| `usb off` | Releases the RX ledger, disarms the link, drops stale output and attempts one Stop only after a transmitted Start/Continue on a still-mounted leader. Reports unconfirmed peer stop if the write is not accepted. |

Enumeration alone never arms a role or sends a MIDI message. Audio rendering
uses the existing real Player/Terminal observation API and shared BLE leader
logic to produce FA + first F8, 24 PPQN F8, FC pause/stop and FB resume.
The producer stages up to 16 events per block and inserts them in a fixed
32-entry transmit queue after the speaker accepts the block. No USB I/O or
blocking queue operation happens in the audio task. UI polls up to eight
incoming packets per pass into a 16-entry RX queue; the audio owner consumes
at most 16, each tagged to the connection epoch. Note-on, note-off (including
velocity-zero) and CC123 update only a source-local key ledger. No audible
RX, CC control mapping, incoming-clock follower, outgoing notes or MIDI echo
are implemented by this stage. A future shared owner can add these features
without stealing sequencer voices. USB and BLE probe profiles remain mutually
exclusive.

USB clock packets carry no timestamp. The UI sends only when a due time,
derived from the rendered sample timeline and a 24 ms estimated lead,
arrives. It rejects stale events (more than 50 ms late) or different due
times accumulating within a service pass rather than burst-replaying missed
clocks. The initial render-to-speaker offset, host USB buffering, display/UI
blocking, and wall time versus actual sample clock drift are unqualified.
If a write, queue, speaker acceptance or timing fault is detected, the whole
epoch disarms; a new local arm is required. Measure actual MIDI clock jitter,
audio synchronization and sustained render headroom on the involved hardware
before using this profile for live performance.

The host test exercises the same transport template with a fake packet device:
validation across 256 status bytes, cable/CIN and data errors, bounded stale
drain, explicit arm/epoch, no echo or auto-send, write failure, unplug/reconnect,
and directional clock. The owner test uses the actual controller commands and
service boundary with fake FreeRTOS queues and fake USB endpoint, and the actual
Player rendering with an unobserved PCM comparison. It verified 190 real
sequencer clock boundaries at 136 BPM across 76,800 byte-identical PCM frames,
pause/resume/stop, stale epoch and monitor isolation, queue overflow, rejected
speaker block, due-time staleness and unplug/reconnect without auto-rearm.
Neither test establishes actual USB enumeration, descriptors on the wire,
FreeRTOS interleaving, latency, CDC console usability, heap use or real audio
stability.

## Transport-only qualification on ESP32-S3 toolchain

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
The earlier transport-only probe's linked ELF includes the MIDI packet reader and explicit CDC interface;
the write path is compiled in its translation unit and exercised by the fake
transport, but is not retained in the probe ELF because no owner uses it.
The full native host suite and source checks passed. Address/undefined
sanitizers passed the focused test (leak detection unavailable under the
sandbox). This is cross-compilation evidence, not an instrument test.
The compiler's static RAM estimate is not measured runtime heap headroom.

## Sequencer-owner qualification

The owner integration was compiled on the composed BLE/USB transport base
using the same ESP32-S3 toolchain, without enabling both probes:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB MIDI with sequencer owner | 1,043,311 | 197,348 | 1,043,456 |

The linked owner probe includes both USBMIDI packet read and write. The stock
image remains unchanged apart from build metadata and digest/checksum. The
focused transport and owner tests, source checks and owner ASan/UBSan run
(leak detection unavailable) passed. No physical host was connected, no
firmware was flashed, and no runtime timing/heap qualification is implied.
