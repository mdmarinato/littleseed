# Project status

- **0.7.2 in development** groups the control, transport and audio changes in the [changelog](CHANGELOG.md#072-unreleased). Keep the public simulator and downloads on 0.7.0 until release approval.
- **v0.7.0** refines the shared synth, drums and room effects. Studio brings starters and genre variations together in Library and exports stereo 48 kHz WAV in 24-bit PCM and 32-bit float. Cardputer ADV offers 104 editable scenes and captures 16-bit mono audio. [Library guide](docs/cardputer-library.md) · [Studio manual](docs/studio.md) · [Release](https://github.com/mdmarinato/littleseed/releases/tag/v0.7.0)
- **Browser** serves the tested WebAssembly artifact on GitHub Pages. ADV-emu also offers native firmware emulation through a local QEMU runner. [littleseed simulator](https://mdmarinato.github.io/adv-emu/littleseed/) · [ADV-emu](https://mdmarinato.github.io/adv-emu/)
- **Verification** covers native audio, invalid slot handling, saved mix recall, WebAssembly, 0.4 migration, Chromium playback, stereo WAV sample accuracy, MIDI events and project reload. ADV-emu exercises USB Serial/JTAG and UART0 playback, including saved tracks on emulated NVS over USB. The firmware applied a step lock, edited the grain position map and played a crossover chain over both consoles. Tests compare 96 shared records byte for byte, render all 104 native scenes and check the three LCD views in ADV-emu. Physical Cardputer ADV and external MIDI hardware verification remain pending. [Build and test](docs/development.md) · [Audio measurements](docs/references.md#sound-and-calibration) · [Main CI](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml?query=branch%3Amain)

## Roadmap

**Release blocker** · The first 0.7.2 build stuttered on a physical Cardputer ADV under light load. Retest the revised firmware with [one kick and Acid Bloom](docs/development.md#diagnose-audio-on-cardputer-adv) before the full-load run. No comparison with 0.7.0 on this device is available yet.

| Priority | Work | Completion check |
| --- | --- | --- |
| Next | Validate Studio commands and sessions on Cardputer ADV | Verify Launcher install, fixed prompt, help paging, shortcuts, stacked tracks and both drones. Test library navigation, both visualizers, resampling, notes, gate, swing, locks and preset changes alongside pause, play, stop, delete and restart. Verify four slots across power cycles and check low-space handling. |
| Next | Measure audio on the device | Record a baseline with insert effects off. Repeat with filters, two oscillators, kick ducking and reverb enabled. Verify one hour of uninterrupted audio with eight sequencer channels and two six-voice drones with reverb. Check the USB diagnostics against the timing margin and measure the heap baseline. [Full-load procedure](docs/development.md#verify-audio-under-full-load-on-cardputer-adv) |
| Next | Test direct flashing and recovery | Verify the merged flash image on hardware and record the Launcher recovery steps. |
| After hardware validation | Submit to LauncherHub | Use the verified `littleseed.bin` with the catalog name `littleseed`, author `mdmarinato`, MIT license and Cardputer ADV support. [LauncherHub precedent](https://github.com/bmorcelli/Launcher/issues/485) |
| Next | Check external MIDI | Test device connection, hotplug, notes 36–99, CC7, CC74 and transport with a controller. |
| Later | Evaluate device features | Use the hardware measurements to evaluate stereo output, portable song storage and adaptive voice limits. |
| Later | Extend arranging | Explore ties across patterns, editable pad voicings, persistent captures and seamless effect tails. |
| Later | Calibrate the drum and bass engines | Compare envelopes, tuning and transients with TR-808 recordings. Compare TB-303 filter, accent and slide behavior with reference recordings. Evaluate a separate acid percussion voice driven by short pitch and filter envelopes. |
| Later | Verify Windows emulation | Check stock QEMU and UART0 on Windows. [ADV-emu setup](https://github.com/mdmarinato/adv-emu/blob/v0.5.6/docs/install.md) |
| As evidence becomes available | Complete reference transcriptions | Record swing offsets, velocities and three obscured lead events. Keep unknown values as `null`. [References](docs/references.md) |

## Development verification

The 0.7.2 host run rendered 79,380,000 mono frames with a peak of 0.32581 and no full-scale samples. The 60 four-bar genre renders measured −18.8 to −12.7 LUFS and −4.7 to −2.0 dBTP before level matching. ADV-emu booted the application over both consoles and verified PCM, NVS recall over USB, mixer dismissal and Fn+Space. The browser suite checks the virtual Fn+Space shortcut with a partially typed command and rejects an invalid preset without leaving a song.

Before release, replay `chain study A7 A8` on the board. Open `mix`, page with Fn+; and Fn+., then press Backspace on an empty prompt. Confirm the second scene starts on time. Repeat with `clear`. Check Fn+Space during typing and verify that releasing Fn leaves the line intact. Complete the [full-load procedure](docs/development.md#verify-audio-under-full-load-on-cardputer-adv) and external MIDI checks above.

The [host endurance and audition tools](docs/development.md#endurance-and-level-matching) cover a one-hour offline render and 60 level-matched clips. Browser checks cover legacy slots, a five-minute MIDI export, an over-limit rejection, effect transitions and virtual MIDI reconnects. Keep device measurements and listening review separate.

## 1.0 readiness

Keep the board validation record with the tested tag, application digest, Launcher version, storage capacity, timing and output observations. Record any underruns and minimum free heap. Verify a 0.4 slot before rewriting it, then test reboot and low-space recovery. Keep speaker playback mono until both the board and the output hardware support a measured alternative.

The catalog submission should identify the project as `littleseed`, by `mdmarinato`, for Cardputer ADV, with the MIT license and the verified application digest. Publish the hardware results before requesting LauncherHub inclusion. The [Studio manual](docs/studio.md), [hardware procedure](docs/development.md#verify-audio-under-full-load-on-cardputer-adv) and [release history](CHANGELOG.md) accompany the release.
