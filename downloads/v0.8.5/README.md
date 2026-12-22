# littleseed 0.8.5 for M5Stack Cardputer ADV

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.8.5/littleseed.bin)** · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.8.5/SHA256SUMS.txt)

This is an archived release for Cardputer ADV. For a new installation, use the [current stable release](https://github.com/mdmarinato/littleseed/releases/latest). To install exactly 0.8.5, use the firmware and checksum linked above.

Back up your projects, verify the application image against the manifest and open **WUI → Menu → OTA** in M5Launcher. Select only `littleseed.bin` and press **Start Update**. Begin at low volume.

## First session

- On the ADV welcome screen, press **Tab** for the Acid Bloom walkthrough or **Enter** to open the console directly. In the walkthrough, press **Tab** to copy each suggested edit and **Enter** to apply it. **Backspace** leaves the tutorial while the music continues.
- Try a relative level change, undo the edit and queue a rhythm for the next bar. The native display distinguishes applied, queued and rejected edits.
- Type `mix` to check levels, sends and the selected channel. **P** controls motion in both Orbit and Timeline. **F** folds repeats in Orbit only.

The live mixer also supports short recordable gestures, generated pad voicings and optional pad ties. Preview a saved factory chain on the ADV without interrupting playback.

## Verification and limits

[CI run 50952980084](https://github.com/mdmarinato/littleseed/actions/runs/50952980084) built the release from [f2ac66c](https://github.com/mdmarinato/littleseed/commit/f2ac66c860da06ea02a19442a611dde077c833eb). The verified 0.8.5 binary passed 20 cold starts in ADV-emu, USB and UART playback checks, and four NVS song slot comparisons after restart. The [offline 0.8.5 Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.8.5/simulator.html) passed a Chromium session. It runs in the browser, not on the device. Its embedded firmware shortcut still downloads 0.7.2; do not use that shortcut to install 0.8.5.

Test speaker timing on the board before a live set. Physical MIDI and SD persistence still need qualification. The lossless WAV capture utility runs on the host.

[Current device checklist](https://github.com/mdmarinato/littleseed/blob/main/docs/roadmap.md) · [Command guide](https://github.com/mdmarinato/littleseed/blob/v0.8.5/docs/commands.md) · [MIT license](https://github.com/mdmarinato/littleseed/blob/v0.8.5/LICENSE) · [References and credits](https://github.com/mdmarinato/littleseed/blob/v0.8.5/docs/references.md)
