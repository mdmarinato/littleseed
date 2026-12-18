# Install and verify littleseed 0.7.0

[Documentation](README.md) · [0.7.0 commands](https://github.com/mdmarinato/littleseed/blob/v0.7.0/docs/commands.md) · [Release notes](../downloads/v0.7.0/README.md)

## Browser

[Play online](https://mdmarinato.github.io/adv-emu/littleseed/) or open the verified [offline file](#verify-the-files) in Chrome or Chromium. Press **Play** for a live mix or choose **Cardputer** for the command prompt. Both views share the WebAssembly engine. [Studio manual](https://github.com/mdmarinato/littleseed/blob/v0.7.0/docs/studio.md)

## Verify the files

| Download | Use |
| --- | --- |
| [littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/littleseed.bin) | [Launcher OTA](#cardputer-adv) or local firmware emulation |
| [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/simulator.html) | Offline Studio and virtual Cardputer |
| [flash-profile.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/flash-profile.zip) | Bootloader and partition table for [ADV-emu](development.md#test-with-adv-emu) |
| [demos.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/demos.zip) | [Editable projects and audio examples](#demo-pack) |

For one file, compare its SHA-256 with the [recorded digest](../downloads/v0.7.0/SHA256SUMS.txt). Replace the filename below as needed. Stop if the digest differs.

| System | Command |
| --- | --- |
| Linux | `sha256sum littleseed.bin` |
| macOS | `shasum -a 256 littleseed.bin` |
| Windows PowerShell | `Get-FileHash .\littleseed.bin -Algorithm SHA256` |

For the complete set, save [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/SHA256SUMS.txt) alongside the four files and run `sha256sum -c SHA256SUMS.txt`. Expect four `OK` results.

## Cardputer ADV

1. Open **WUI** in [M5Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0) and visit the address on the display.
2. Select **Menu → OTA**, choose the verified `littleseed.bin` application and press **Start Update**.
3. Press **Enter** at the start prompt. Start at a low speaker volume. Try `study A8`, then `orbit`. Press **Q** to return and **G0** to stop. [Library guide](https://github.com/mdmarinato/littleseed/blob/v0.7.0/docs/cardputer-library.md)

Physical validation of 0.7.0 remains pending. [Hardware status](../PROJECT.md#roadmap)

## Demo pack

Save your mix before opening a project. Extract the verified `demos.zip`, open `night-garden.seed` in **Project → Open project**, then choose **SONG → Play song**. Open `genres.seed`, `studies.seed` or `crossovers.seed` to try a bank.

The pack also includes two stereo 48 kHz renders, a 24-bit mix (`night-garden.wav`) and a 32-bit float master (`night-garden-master.wav`), plus MIDI and two mono firmware demos.

## Session compatibility

Browser slots are local to the site. Firmware slots use local flash. Sample captures stay in RAM. Version 0.7 reads 0.4–0.6 mixes. Existing sessions keep their settings and may sound different. Oscillators 6 and 7 require firmware 0.6 or newer.
