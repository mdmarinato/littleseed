# Project status

- **v0.4.0** adds Studio, three playable presets, a step editor, live synthesis, eight-bar chord progressions and four local session slots. Eight sequencer channels share a delay bus and two drones have separate controls. [Command guide](docs/commands.md) · [Release](https://github.com/mdmarinato/littleseed/releases/tag/v0.4.0)
- **Browser** serves the tested WebAssembly artifact on GitHub Pages. ADV-emu also offers native firmware emulation through a local QEMU runner. [littleseed simulator](https://mdmarinato.github.io/adv-emu/littleseed/) · [ADV-emu](https://mdmarinato.github.io/adv-emu/)
- **Verification** covers native audio, invalid slot handling, saved mix recall, WebAssembly, Chromium playback and reload. ADV-emu exercises USB Serial/JTAG and UART0 playback, including saved tracks on emulated NVS over USB. Hardware verification of 0.4.0 remains pending. [Build and test](docs/development.md) · [Audio measurements](docs/references.md#sound-and-calibration) · [Main CI](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml?query=branch%3Amain)

## Roadmap

| Priority | Work | Completion check |
| --- | --- | --- |
| Next | Validate Studio commands and sessions on Cardputer ADV | Verify Launcher install, fixed prompt, help paging, shortcuts, stacked tracks and both drones. Test pause, play, stop, delete and restart. Verify four slots across power cycles and check low-space handling. |
| Next | Measure audio on the device | Verify one hour of uninterrupted audio with eight sequencer channels and two six-voice drones with reverb. Check the USB diagnostics against the timing margin and measure the heap baseline. [Full-load procedure](docs/development.md#verify-audio-under-full-load-on-cardputer-adv) |
| Next | Test direct flashing and recovery | Verify the merged flash image on hardware and record the Launcher recovery steps. |
| After hardware validation | Submit to LauncherHub | Use the verified `littleseed.bin` with the catalog name `littleseed`, author `mdmarinato`, MIT license and Cardputer ADV support. [LauncherHub precedent](https://github.com/bmorcelli/Launcher/issues/485) |
| Later | Extend sequencing | Add seeded pitched variations and per-step velocity and timing. Explore portable session files. Evaluate adaptive voice limits and stereo using the hardware measurements. |
| Later | Calibrate the drum and bass engines | Compare envelopes, tuning and transients with TR-808 recordings. Compare TB-303 filter, accent and slide behavior with reference recordings. Evaluate a separate acid percussion voice driven by short pitch and filter envelopes. |
| Later | Verify Windows emulation | Check stock QEMU and UART0 on Windows. [ADV-emu setup](https://github.com/mdmarinato/adv-emu/blob/v0.5.6/docs/install.md) |
| As evidence becomes available | Complete reference transcriptions | Record swing offsets, velocities and three obscured lead events. Keep unknown values as `null`. [References](docs/references.md) |
