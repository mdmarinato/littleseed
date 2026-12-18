# Project status

**Published** · [0.7.0 release](https://github.com/mdmarinato/littleseed/releases/tag/v0.7.0) · [Online Studio](https://mdmarinato.github.io/adv-emu/littleseed/) · [Checksums](downloads/v0.7.0/SHA256SUMS.txt)

**In development** · [0.7.2 changes](CHANGELOG.md#072-unreleased) · [Build and test](docs/development.md) · [Main CI](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml?query=branch%3Amain)

## Roadmap

**0.7.2 release blocker** · A physical ADV running `39d6788` still slowed down occasionally on light mixes. Library playback overloaded the renderer. The [hardware measurements](docs/development.md#diagnose-audio-on-cardputer-adv) are the baseline for the next device test.

| Order | Check | What to verify |
| --- | --- | --- |
| 1 | [Library playback](docs/development.md#diagnose-audio-on-cardputer-adv) | Retest both Uplifting variations and a second family. Compare with one kick and Acid Bloom. Check the `audio` panel and listen with the panel closed and in ORBIT. |
| 2 | [Full-load audio](docs/development.md#verify-audio-under-full-load-on-cardputer-adv) | Compare the dry mix with filters, two oscillators, kick ducking and reverb. Run eight channels and two six-voice drones for one hour. Record interruptions, mean and worst service time, queue failures and minimum free heap. |
| 3 | [Performance controls](docs/cardputer-library.md) | Check the prompt, help, hotkeys, stacked tracks, drones, transport and deletion. Try the library, both visualizers, resampling, notes, gate, swing, locks and preset changes. Repeat the chain test below. |
| 4 | Installation and recovery | Test Launcher OTA, direct flashing and recovery. Verify a 0.4 slot before rewriting it. Check all four slots across power cycles and test low-space recovery. |
| 5 | External MIDI | Check hotplug, notes 36–99, CC7, CC74 and transport with a physical controller. |

**Chain test** · Start `chain study A7 A8` on the board. Open `mix`, page with `Fn+;` and `Fn+.`, then press Backspace at an empty prompt. Confirm the second scene starts on time. Repeat with `clear`. Try Fn+Space while typing and check that releasing Fn leaves the line intact.

## Development verification

| Environment | Evidence |
| --- | --- |
| [Native engine](docs/development.md#native-library) | All 104 scenes rendered. The 96 shared sessions matched Studio byte for byte. Tests cover invalid slots and saved mix recall. |
| [Offline audio](docs/development.md#endurance-and-level-matching) | The 0.7.2 host run rendered 79,380,000 mono frames with a peak of 0.32581 and no full-scale samples. Before level matching, the 60 four-bar genre renders measured −18.8 to −12.7 LUFS and −4.7 to −2.0 dBTP. |
| [Studio](docs/development.md#studio-integration) | WebAssembly and Chromium tests cover 0.4 migration, project reload, stereo WAV accuracy, effect transitions, five-minute MIDI export, size limits and virtual MIDI reconnects. The browser preserves a draft across Fn+Space and keeps a song running after an invalid preset. |
| [ADV-emu](docs/development.md#test-with-adv-emu) | USB Serial/JTAG and UART0 checks cover PCM, step locks, grain maps and crossover chains. USB checks include NVS recall, three LCD views, mixer dismissal and Fn+Space. The emulator bypasses the physical speaker queue. |

## 1.0 readiness

Record the firmware revision, application SHA-256, Launcher version, storage capacity, output path and test results. Publish the hardware results before [LauncherHub submission](https://github.com/bmorcelli/Launcher/issues/485). Use `littleseed.bin`, catalog name `littleseed`, author `mdmarinato`, MIT license and Cardputer ADV support.

### Later work

- Use board measurements to assess adaptive voice limits, portable song storage and stereo hardware. Keep speaker playback mono until verified.
- Explore ties across patterns, editable pad voicings, persistent captures and seamless effect tails.
- Compare drum envelopes, tuning and transients with TR-808 recordings and bass filter, accent and slide with TB-303 recordings. Evaluate a separate acid percussion voice.
- Verify stock QEMU and UART0 on [Windows](https://github.com/mdmarinato/adv-emu/blob/v0.5.6/docs/install.md).
- Complete [reference transcriptions](docs/references.md) as evidence becomes available. Keep unknown swing offsets, velocities and three obscured lead events as `null`.
