# Project status

- **v0.3.0 preview** supports four groove recipes, eight sequencer channels and two additive drones with independent scene controls. The Cardputer reports audio service time and speaker queue health over USB. [Command guide](docs/commands.md) · [Preview release](https://github.com/mdmarinato/littleseed/releases/tag/v0.3.0)
- **Stable** v0.1.1 includes the Launcher application and an offline simulator with the original commands. [Release](https://github.com/mdmarinato/littleseed/releases/tag/v0.1.1)
- **Browser** serves the tested WebAssembly artifact on GitHub Pages. ADV-emu also offers native firmware emulation through a local QEMU runner. [littleseed simulator](https://mdmarinato.github.io/adv-emu/littleseed/) · [ADV-emu](https://mdmarinato.github.io/adv-emu/)
- **Verification** covers native audio and transport, Chromium, and the patched ADV-emu ST7789 display and TCA8418 keyboard. The numbered build was exercised through USB Serial/JTAG and the UART0 fallback. The hosted ADV-emu interface also uploaded and played the application through local QEMU. The previous application booted and played on physical hardware. Start the next session with the hardware pass for the preview. [Build and test](docs/development.md) · [Main CI](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml?query=branch%3Amain)

## Roadmap

| Priority | Work | Completion check |
| --- | --- | --- |
| Next | Validate the numbered build on Cardputer ADV | Verify Launcher install, fixed prompt, help paging, shortcuts, stacked tracks and both drones. Test pause, play, stop, delete and restart. |
| Next | Measure audio on the device | Verify one hour of uninterrupted audio with eight sequencer channels and two six-voice drones with reverb. Check the USB diagnostics against the timing margin and measure the heap baseline. [Full-load procedure](docs/development.md#verify-audio-under-full-load-on-cardputer-adv) |
| Next | Test direct flashing and recovery | Verify the merged flash image on hardware and record the Launcher recovery steps. |
| After hardware validation | Submit to LauncherHub | Use the verified `littleseed.bin` with the catalog name `littleseed`, author `mdmarinato`, MIT license and Cardputer ADV support. [LauncherHub precedent](https://github.com/bmorcelli/Launcher/issues/485) |
| Later | Extend sequencing and persistence | Add multi-bar chord progressions, seeded pitched variations and per-step velocity and timing. Save and restore custom shortcuts and drone scenes on device. Evaluate adaptive voice limits and stereo using the hardware measurements. |
| Later | Calibrate the drum and bass engines | Compare envelopes, tuning and transients with TR-808 recordings. Compare TB-303 filter, accent and slide behavior with reference recordings. Evaluate a separate acid percussion voice driven by short pitch and filter envelopes. |
| Later | Verify Windows emulation | Check stock QEMU and UART0 on Windows. [ADV-emu setup](https://github.com/mdmarinato/adv-emu/blob/v0.5.3/README.md) |
| As evidence becomes available | Complete reference transcriptions | Record swing offsets, velocities and three obscured lead events. Keep unknown values as `null`. [References](docs/references.md) |
