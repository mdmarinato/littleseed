# LittleSeed verification

## 0.9.0 stock OTA application

[Exact source](https://github.com/mdmarinato/littleseed/tree/7b6b10264a31411de71e73aabe144162e543f8a6) · [CI](https://github.com/mdmarinato/littleseed/actions/runs/52960073218) · [CodeQL](https://github.com/mdmarinato/littleseed/actions/runs/52960073159) · [Fresh build and packaging](https://github.com/mdmarinato/littleseed/actions/runs/53032558155)

- The [public application](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/littleseed.bin) is 974,240 bytes. SHA-256 `ea73e7ce2221beeaf9760a6614427f3dbe018a2233c86e4b37f06687aad1dd3f`. Verify against the [release manifest](../downloads/v0.9.0/SHA256SUMS.txt), even when a local build reports the same version.
- The downloaded kit reproduced the linked ELF and OTA application byte for byte. A modified Arduino core was also relinked.
- ADV-emu exercised the USB Serial/JTAG and UART0 console paths, transport and PCM, including a restore from emulated NVS. These are software checks. Physical data connections, display, storage, audio, update and rollback on a Cardputer ADV remain unverified.

## Historical 0.7.2 verification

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

### 0.8.2-rc startup incident

The pre-fix candidate image SHA-256 was `538282919d5010105535734008295a8f865b4f9a03416306b8a685f89a0308ea`. In an initial comparison (two trials per condition), one of two without injected same-CPU load recorded a second ROM banner after USB bridge detection (`rst:0xc (RTC_SW_CPU_RST)`), with no preceding guest assertion captured. The two trials with injected same-CPU load both had one boot. Other smoke checks were running separately on the same host during this initial batch, so this is not evidence that an idle host caused the reset. A separate diagnostic retry with UART0 and CPU-reset traces produced one boot in 5/5 trials per condition. The software-reset banner is evidence of a reset, not its root cause.

The release and candidate use the same ADV-emu runner version. Both the preserved assertion and the distinction between serial-only and full QMP capture remain important.


A paired run with both consoles preserved reproduced the pre-fix reset in **1/8** starts without injected same-CPU load and **0/8** under controlled load; the verified 0.7.2 application had **0/8** in each of the same conditions. UART0 captured an `ipc1` stack-canary trap. Symbolicating the matching ELF located the interrupt in `_frxt_setup_switch`, inside `gpio_isr_register_on_core_static` → `esp_intr_alloc` → allocator critical-section exit. This happened during installation of the emulated keyboard's interrupt. The firmware now polls the active-low virtual TCA8418 pin only on the emulator path. It retains FIFO ordering and the vendor keyboard map without disabling the canary or changing the physical route.

The fixed image SHA-256 is `2ddebccc184641a1277dd06c2818f1b868f81e7d27f0056f46c456c2319d3ed9`. The fixed image had **0/10** second boots without injected load and **0/10** under same-core load, with one ROM boot and zero guest assertions in every trial. Its full USB Serial/JTAG and UART0 smoke checks passed, including native LCD navigation, keyboard input, NVS and playback. The test ran through localhost QMP because this test host prohibits Unix sockets. The normal runner and assertion are unchanged. No physical conclusion follows from these results.
