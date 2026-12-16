# Install and verify littleseed 0.7.0

[Documentation](README.md) · [Commands](commands.md) · [Release notes](../downloads/v0.7.0/README.md)

## Browser

[Play online](https://mdmarinato.github.io/adv-emu/littleseed/) or save [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/simulator.html) and open it in Chrome or Chromium. Press **Play** for a live mix or choose **Cardputer** to start at the command prompt. Both views use the same WebAssembly engine. [Studio guide](studio.md) · [Song and export](studio.md#song-and-live)

To boot the ESP32-S3 application locally, follow the [ADV-emu guide](development.md#test-with-adv-emu).

## Demo pack

Download [demos.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/demos.zip) and verify its digest before extracting it. Open `night-garden.seed` in **Project → Open project**, then choose **SONG → Play song**. The archive includes a stereo 24-bit mix (`night-garden.wav`), a 32-bit float master (`night-garden-master.wav`), MIDI, two mono native demonstrations and three portable projects. Both stereo WAVs use 48 kHz. Open `genres.seed`, `studies.seed` or `crossovers.seed` to try a bank. Save your current mix first. Browser slots are local to the site. Firmware slots use local flash. Version 0.7 retains the session format and reads earlier 0.4–0.6 mixes. The updated engine changes the sound of existing sessions. Sessions containing oscillator 6 or 7 require firmware 0.6 or newer. The sampler audio lives in RAM.

## Verify the files

Download [littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/littleseed.bin), [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/simulator.html), [flash-profile.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/flash-profile.zip), [demos.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/demos.zip) and [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/SHA256SUMS.txt) into one directory. Run `sha256sum -c SHA256SUMS.txt` there. All four files should report `OK`.

For the application alone, compare `sha256sum littleseed.bin`, `shasum -a 256 littleseed.bin` on macOS or `Get-FileHash littleseed.bin -Algorithm SHA256` in PowerShell with the [recorded digest](../downloads/v0.7.0/SHA256SUMS.txt). Stop if the digest differs.

## Cardputer ADV

1. Open **WUI** in [M5Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0) and visit the address on the display.
2. Select **Menu → OTA**, choose the verified `littleseed.bin` application and press **Start Update**.
3. Press **Enter** at the start prompt. Start at a low speaker volume. Try `study A8`, then `orbit`. Press **Q** to return and **G0** to stop. [Library guide](cardputer-library.md)

Physical validation of this version is pending. [Hardware checklist](../PROJECT.md#roadmap)
