# littleseed

Command-line drum machine, sequencer and drone synth for M5Stack Cardputer ADV.

## Quick start

1. Download and extract the hardware kit on your computer. It includes the compiled application, a Python 3 localhost bridge and this guide. [Cardputer ADV hardware kit](https://github.com/mdmarinato/littleseed/releases/latest/download/littleseed-launcher.zip)
2. On the Cardputer ADV, open **WUI** in the installed Launcher. Connect the computer to the same Wi-Fi network or the board's access point. Read the IPv4 address on the display. [Launcher](https://github.com/bmorcelli/Launcher)
3. From the extracted folder, run the command below, replacing the example IP with the address on the display. On Windows use `py -3` in place of `python3`.

   ```sh
   python3 launcher.py 192.168.4.1
   ```

4. Open **http://127.0.0.1:8765/**, sign in with the credentials shown by Launcher and use its firmware installation control to select **little-seed-cardputer-adv.bin**. Keep the board powered and the bridge running through completion. Then launch littleseed on the board.
5. Press **Enter** at the startup prompt and try a pattern.

   ```text
   tempo(140) && kit(808) && kick(house) && clap(house) && bass(303, shifted)
   ```

For browser-only playback, open the standalone simulator in Chrome or Chromium. Use **Esc** to stop and `--help` for commands. [Offline simulator](https://github.com/mdmarinato/littleseed/releases/latest/download/simulator.html)

## Verify and contribute

Run `make test` for the native engine. The project guide covers firmware compilation, browser checks, WAV rendering and the ADV-emu flash profile. Physical speaker, keypad and installation checks are tracked there. [Build and verify](PROJECT.md#build-and-verify-littleseed) · [Open work](PROJECT.md#open-work) · [Command reference](PROJECT.md#littleseed-command-reference)

## Attribution and use

littleseed is by mdmarinato and distributed under the MIT license. The project guide identifies third-party reference material and its upstream licenses. [License](LICENSE) · [Credits](PROJECT.md#license-and-credits)
