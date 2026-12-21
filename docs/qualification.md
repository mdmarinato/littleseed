# littleseed 0.7.2 verification

[Software checks](https://github.com/mdmarinato/littleseed/actions/runs/50376114293) · [Hardware checklist](roadmap.md) · [Reproduce the benchmark](development.md#native-library)

## Playback comparison

Six alternating runs on one pinned host CPU compared the [previous engine](https://github.com/mdmarinato/littleseed/commit/e6fa3484d680305dfff2c93c6da02fd431aed090) with the 0.7.2 render changes. Both binaries used the same compiler, `-O2` and `SEED_TEST_TABLE`. All 104 scene lengths and 16-bit mono PCM hashes matched. Each pass rendered 439.136 seconds at 22,050 Hz in 256-frame blocks.

| Scene | Change in median host CPU time |
| --- | ---: |
| Complete library | −16.6% (2.9886 s to 2.4914 s) |
| Trance A1 | −6.2% |
| Trance A2 | −0.3% |
| House B8 | −59.1% |
| Boom Bap F6 | −59.9% |
| Acid studies B5 and B6 | −75.6% and −73.8% |

66 of 104 scenes had a lower median. Small differences can reflect timing noise. The benchmark excludes scene launch, display, hashing and speaker I/O. The ESP32-S3 has different floating-point and memory costs. The previous board overload and the new measurement procedure are in [audio diagnostics](development.md#diagnose-audio-on-cardputer-adv).

## Regression checks

| Environment | Coverage |
| --- | --- |
| Native C++ | All 52 A/B pairs differ. Tests cover whitespace in resets, invalid presets, exact chain boundaries, silent tails, mix state and editing. |
| Offline endurance | Eight pulse pads and two six-voice drones for 79,380,000 mono frames. Peak 0.32581, zero full-scale samples. |
| Studio | 96 shared sessions match firmware byte for byte. Chromium exercises prompt editing, contextual help, transport, project recall, audio and virtual MIDI. |
| ADV-emu | USB Serial/JTAG and UART0 playback, both Uplifting variations, mapped studies and a crossover chain. The USB test also checks NVS recall, the LCD, keyboard help, Tab, navigation and muting the second drone. |

## Device screens

| Help | Editable example | Mixer |
| --- | --- | --- |
| ![Eight help categories](screens/help.png) | ![Kick command with a description](screens/example.png) | ![Sequencer levels and sends](screens/mixer.png) |

These are 240 × 135 LCD captures from ADV-emu. Emulated PCM bypasses the physical speaker queue. The revised speaker path, real flash recovery and external MIDI still need [physical checks](roadmap.md).

One USB emulator run of the packaged image recorded a second ROM boot with a software reset. The full USB and UART0 repeat passed. The cause is unconfirmed. The test continues to require exactly one boot and zero guest assertions.

## Cold-start follow-up

On Debian 13 x86-64, the [startup probe](../tools/check-adv-emu-boots.py) tested ADV-emu 0.5.6 with the unchanged 0.7.2 application (SHA-256 `96a868b1d1128834197c5c6adc0057ed75e7fca58ecd291b6970593bffe04e8e`) and its published flash profile. Application sources and the original smoke test were unchanged on main at `8658abb` relative to the release.

| Fresh USB Serial/JTAG processes | Valid starts | Multiple ROM boots | Guest assertions |
| --- | ---: | ---: | ---: |
| Serialized, no injected load | 10/10 | 0 | 0 |
| Serialized, one CPU worker pinned with QEMU | 10/10 | 0 | 0 |

Each trial used a new disposable flash and four seconds of observation after bridge detection. QMP was omitted for this startup-only run; it collected USB serial data, not LCD, keyboard or NVS evidence. The counts exclude attempts blocked by the host's Unix socket restriction before ROM execution. The earlier reset remains open: this window does not reproduce it or rule out a reset later in a full native session. The full test still requires exactly one boot and zero guest assertions.

Reproduce on Linux with the extracted, verified ADV-emu runner, its patched QEMU, and a directory containing a verified release image and flash profile:

```sh
python3 tools/check-adv-emu-boots.py /path/to/adv-emu-0.5.6 \
  /path/to/qemu-system-xtensa /path/to/release --trials 10 --observe 4
```

Use the unmodified full [USB and UART0 check](development.md#test-with-adv-emu) to cover post-startup gestures. On a host that disallows Unix sockets, a QEMU wrapper that omits just the optional `-qmp unix:qmp.sock,server=on,wait=off` pair is sufficient for the startup probe. It cannot run the LCD/keyboard checks.
