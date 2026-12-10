# littleseed

Command-line drum machine, sequencer and drone synth for M5Stack Cardputer ADV.

[Play numbered tracks online](https://mdmarinato.github.io/adv-emu/littleseed/) · [Install on Cardputer ADV](#quick-start) · [Download the stable offline simulator](https://github.com/mdmarinato/littleseed/releases/latest/download/simulator.html) · [ADV-emu firmware runner](https://mdmarinato.github.io/adv-emu/)

## Quick start

1. Download the compiled application for **M5Stack Cardputer ADV** to your phone or computer. [little-seed-cardputer-adv.bin](https://github.com/mdmarinato/littleseed/releases/latest/download/little-seed-cardputer-adv.bin)
2. On the Cardputer, open **WUI** in **M5Launcher 3.0.0** by **bmorcelli (Pirata)**. Connect to the same Wi-Fi network or join the board's access point. Open the address shown on the Cardputer in your browser and sign in. [Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0)
3. In the WebUI, choose **Menu → OTA**, select the downloaded `little-seed-cardputer-adv.bin` and choose **Start Update**. Keep the board powered through completion.
4. Open littleseed. The screen shows `>littleseed start` with the command already filled in. Press **Enter**, then type a pattern. The terminal supplies the `>` prompt.

   ```text
   tempo(140) && kit(808) && kick(house) && clap(house) && bass(303, shifted)
   ```

For offline playback with the stable commands shown above, download `simulator.html` and open the saved file in Chrome or Chromium. Use **Esc** to stop and `--help` for commands. [Offline simulator](https://github.com/mdmarinato/littleseed/releases/latest/download/simulator.html)

## Verify and contribute

Run `make test` for the native engine. The project guide covers firmware compilation, browser checks, WAV rendering and the ADV-emu flash profile. The build and simulator are verified. Installation, keypad and speaker checks on a physical Cardputer ADV are pending. [Build and verify](PROJECT.md#build-and-verify-littleseed) · [Open work](PROJECT.md#open-work) · [Command reference](PROJECT.md#littleseed-command-reference)

## Attribution and use

littleseed is by mdmarinato and distributed under the MIT license. M5Launcher by bmorcelli (Pirata) provides the firmware installation WebUI. [M5Launcher upstream](https://github.com/bmorcelli/Launcher)

The project guide identifies third-party reference material and its upstream licenses. [License](LICENSE) · [Credits](PROJECT.md#license-and-credits)
