# Install littleseed on M5Stack Cardputer ADV

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/littleseed.bin)** · Stable 0.8.8 · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/SHA256SUMS.txt) · [M5Launcher OTA](#cardputer-adv) · [USB command line](#m5launcher-usb-command-line) · [Release notes](../downloads/v0.8.8/README.md)

**Back up your projects before updating.** For M5Launcher OTA, download only the application `littleseed.bin` and its checksum. Use `simulator.html` in the browser; it is not a firmware image.

## Verify the files

Compare the result below with the `littleseed.bin` entry in `SHA256SUMS.txt`. Stop if the digest differs.

| System | Command |
| --- | --- |
| Linux | `sha256sum littleseed.bin` |
| macOS | `shasum -a 256 littleseed.bin` |
| Windows CMD | `certutil -hashfile littleseed.bin SHA256` |
| Windows PowerShell | `Get-FileHash .\littleseed.bin -Algorithm SHA256` |

## Cardputer ADV

1. Open **WUI** in [M5Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0) and visit the address on the display.
2. Select **Menu → OTA**, choose the verified `littleseed.bin` application and press **Start Update**.
3. Start at low volume. Press **Tab** for the guided demo or **Enter** for the console. Try `study A8`, then `orbit`. Press **Q** to return and **G0** to stop. [Library guide](cardputer-library.md)

Earlier firmware sometimes stuttered during multitrack playback. The [full-load checks](roadmap.md#device-validation) remain open.

## M5Launcher USB command line

This alternative uses the [upstream Launcher 3.0.0 serial flasher](https://github.com/bmorcelli/Launcher/blob/3.0.0/tools/serial_flasher.py) with the same application-only `littleseed.bin` used by WUI OTA. Launcher must already be installed. It manages the application partition; this is not a raw `esptool write-flash` to a fixed address.

**Windows CMD:** install Python 3 first, connect Cardputer ADV with a USB data cable in normal boot mode (do not hold G0), and close M5Burner, serial monitors and other USB tools. Run each line separately from a folder where you want to save the files:

```cmd
curl.exe -fL -o littleseed.bin https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/littleseed.bin
curl.exe -fL -o SHA256SUMS.txt https://github.com/mdmarinato/littleseed/releases/download/v0.8.8/SHA256SUMS.txt
certutil -hashfile littleseed.bin SHA256
py -m pip install pyserial esptool
curl.exe -fL -o serial_flasher.py https://raw.githubusercontent.com/bmorcelli/Launcher/3.0.0/tools/serial_flasher.py
certutil -hashfile serial_flasher.py SHA256
py -m serial.tools.list_ports
```

Compare the firmware digest with the manifest before proceeding. The referenced upstream flasher has SHA-256 `9ff753042c4e89d41460cfee192b2cd7af44876a85af870e81b7520544c7e836`. Inspect the source and stop on any mismatch. After verifying the script, run `py serial_flasher.py --help` to check the Python dependencies and options without opening the serial port. Replace `COM3` with the actual USB serial port shown on your computer; it may change after a reset.

```cmd
py serial_flasher.py -f littleseed.bin -p COM3 -n littleseed
```

The tool resets the board, waits for the Launcher boot banner, sends the application and reports the result. By default it requests a new application slot. Back up any saved projects first and ensure there is enough space. Do not use raw flash offsets to update a Launcher-managed app. If the port cannot be opened, check the cable and close any serial monitor, then list ports again. If the boot banner or transfer times out, use [WUI OTA](#cardputer-adv) instead; do not keep retrying writes. A completed transfer should show `Success`; verify the installed version on the ADV audio diagnostics screen and try the low-volume demo in the OTA instructions.

The flasher's local image parser was checked against the exact 0.8.8 application (972,112 bytes; manifest SHA-256 matched). Physical USB installation through this tool is not yet independently verified. See [Launcher serial interface](https://github.com/bmorcelli/Launcher/wiki/Serial-interface).

## M5Burner and Launcher catalog

Search for **littleseed** by `mdmarinato` in the [M5Burner Cardputer ADV catalog](https://burner.m5stack.com/device/cardputer-adv) or [Launcher catalog](https://bmorcelli.github.io/Launcher/catalog.html). Versions 0.8.6 and 0.8.7 were confirmed in both catalogs; the 0.8.8 full image was submitted on December 29, 2026 and was pending review at submission. Use the verified GitHub application for Launcher OTA while the catalog catches up.

The full image includes the bootloader, partition table, initial OTA data and the same release application. It is not the GitHub `littleseed.bin` OTA file. A full serial flash replaces the existing layout and can erase saved data and the Launcher itself.

### Full image via USB (advanced recovery)

Use this only if you intentionally want a standalone full installation, not to retain Launcher. Obtain the matching full image from M5Burner after publication; **never substitute the application-only GitHub BIN at `0x0`**. For the 0.8.8 submission, the clean 4 MiB image is `littleseed-0.8.8-Cardputer-ADV-4MB.bin`, SHA-256 `bc251046d6b1275dfdd95cc4008a578879271de8847979646a46023d5f3a778c`. The exact image was checked digitally, not independently tested on hardware.

Back up projects first. Follow the [Cardputer ADV download-mode guide](https://docs.m5stack.com/en/guide/cardputer_adv/restore_factory): switch off, hold G0 while connecting/powering on over USB, then release G0. Close serial tools, list available ports, verify the full image digest and make a complete backup of the original device flash before writing. Example for Windows CMD (replace `COM3` with the detected port):

```cmd
py -m pip install esptool
py -m serial.tools.list_ports
certutil -hashfile littleseed-0.8.8-Cardputer-ADV-4MB.bin SHA256
py -m esptool --chip esp32s3 --port COM3 read-flash 0 ALL backup-cardputer.bin
```

Only continue after the checksum matches and the backup completes. Keep that backup private. Re-enter download mode if needed and check the port again before the write:

```cmd
py -m esptool --chip esp32s3 --port COM3 --baud 460800 write-flash 0x0 littleseed-0.8.8-Cardputer-ADV-4MB.bin
```

Check the esptool verification output, reboot and confirm firmware version and basic controls at low volume. The [official esptool guide](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/esptool/flashing-firmware.html) explains the flash procedure. Recover Launcher using the [official Launcher flasher](https://bmorcelli.github.io/Launcher/) if required. The 0.8.6 archived full image had a separate checksum `18694b51d8f499fa1bd944933795664b2fc904081df5ff195a5aae1e99acc00d`; do not use it to verify newer firmware.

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
