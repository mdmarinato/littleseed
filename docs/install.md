# Install and verify littleseed 0.4.0

[Documentation](README.md) · [Commands](commands.md) · [Release notes](../downloads/v0.4.0/README.md)

## Browser

[Play online](https://mdmarinato.github.io/adv-emu/littleseed/) or save [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/simulator.html) and open it in Chrome or Chromium. Press **Play** for a live mix or choose **Cardputer** to start at the command prompt. Both views use the same WebAssembly engine. [Studio guide](commands.md#studio) To boot the ESP32-S3 application locally, follow the [ADV-emu guide](development.md#test-with-adv-emu).

## Verify the files

Download [littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/littleseed.bin), [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/simulator.html), [flash-profile.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/flash-profile.zip) and [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/SHA256SUMS.txt) into one directory. Run `sha256sum -c SHA256SUMS.txt` there. All three files should report `OK`.

For the application alone, compare `sha256sum littleseed.bin`, `shasum -a 256 littleseed.bin` on macOS or `Get-FileHash littleseed.bin -Algorithm SHA256` in PowerShell with the [recorded digest](../downloads/v0.4.0/SHA256SUMS.txt). Stop if the digest differs.

## Cardputer ADV

1. Open **WUI** in [M5Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0) and visit the address on the display.
2. Select **Menu → OTA**, choose the verified `littleseed.bin` application and press **Start Update**.
3. Press **Enter** at the start prompt. Try `preset acid` and then `stop`. Start at a low speaker volume.

Physical validation of this version is pending. [Hardware checklist](../PROJECT.md#roadmap)
