# Install littleseed on M5Stack Cardputer ADV

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/littleseed.bin)** · Stable 0.8.8 · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/SHA256SUMS.txt) · [M5Launcher OTA](#cardputer-adv) · [Release notes](../downloads/v0.8.8/README.md)

**Back up your projects before updating.** For M5Launcher OTA, download only the application `littleseed.bin` and its checksum. Use `simulator.html` in the browser; it is not a firmware image.

## Verify the files

Compare the result below with the `littleseed.bin` entry in `SHA256SUMS.txt`. Stop if the digest differs.

| System | Command |
| --- | --- |
| Linux | `sha256sum littleseed.bin` |
| macOS | `shasum -a 256 littleseed.bin` |
| Windows PowerShell | `Get-FileHash .\littleseed.bin -Algorithm SHA256` |

## Cardputer ADV

1. Open **WUI** in [M5Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0) and visit the address on the display.
2. Select **Menu → OTA**, choose the verified `littleseed.bin` application and press **Start Update**.
3. Start at low volume. Press **Tab** for the guided demo or **Enter** for the console. Try `study A8`, then `orbit`. Press **Q** to return and **G0** to stop. [Library guide](cardputer-library.md)

Earlier firmware sometimes stuttered during multitrack playback. The [full-load checks](roadmap.md#device-validation) remain open.

## M5Burner and Launcher catalog

littleseed 0.8.7 for **Cardputer ADV only** is listed under `mdmarinato` in the public [M5Burner Cardputer ADV catalog](https://burner.m5stack.com/device/cardputer-adv). Search for **littleseed**. M5Launcher catalog import has not been confirmed; for M5Launcher, use the verified application OTA above.

The submitted full flash image includes the bootloader and partition table. It is not the `littleseed.bin` OTA file. Back up your projects before flashing either one; a full flash installation can replace the Launcher and erase local data. The following SHA-256 identifies only the archived 0.8.6 submission. Never use it to verify 0.8.7.

`18694b51d8f499fa1bd944933795664b2fc904081df5ff195a5aae1e99acc00d`.

## Session compatibility

Firmware slots use local flash. Browser slots are local to the site. Sample captures stay in RAM. Version 0.7 reads 0.4–0.6 mixes. Existing sessions keep their settings and may sound different. Oscillators 6 and 7 require firmware 0.6 or newer.

## Optional downloads

The Studio firmware button follows the latest stable version. For exactly 0.8.8, use the direct firmware and checksum links at the top of this page.

| Download | Use |
| --- | --- |
| [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/simulator.html) | Offline Studio and virtual Cardputer |
| [flash-profile.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/flash-profile.zip) | Bootloader and partition table for [ADV-emu](development.md#test-with-adv-emu); not an OTA file or a full-flash image |
| [demos.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/demos.zip) | [Editable projects and audio examples](#demo-pack) |

To verify the firmware and all three optional downloads, save [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/SHA256SUMS.txt) alongside the four files and run `sha256sum -c SHA256SUMS.txt`. Expect four `OK` results.

## Browser

[Play online](https://mdmarinato.github.io/adv-emu/littleseed/) or open the verified [offline file](#optional-downloads) in Chrome or Chromium. Press **Play** for a live mix or choose **Cardputer** for the command prompt. Both views share the WebAssembly engine. [Studio manual](studio.md)

## Demo pack

Save your mix before opening a project. Extract the verified `demos.zip`, open `night-garden.seed` in **Project → Open project**, then choose **SONG → Play song**. Open `genres.seed`, `studies.seed` or `crossovers.seed` to try a bank.

The pack also includes two stereo 48 kHz renders, a 24-bit mix (`night-garden.wav`) and a 32-bit float master (`night-garden-master.wav`), plus MIDI and two mono firmware demos.
