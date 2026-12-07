# littleseed for M5Stack Cardputer ADV

Command-line drum machine, sequencer and drone synth. [0.0.2 beta releases and audio demos](https://github.com/mdmarinato/littleseed/releases/tag/v0.0.2-beta)

## Play

Download the [0.0.2 beta simulator](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/simulator.html) and open the HTML in Chrome or Chromium. Paste this line and press **Enter**.

```text
tempo(140) && kit(808) && kick(house) && clap(house) && bass(303, shifted)
```

Use **Up** to recall and **Esc** to stop. In the [development simulator](docs/simulator.html), use **Download raw file**, then start the session with **Enter** at `> littleseed start`. Type `--help` for commands.

## Firmware

- **Cardputer ADV.** Install the [0.0.2 beta application binary](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/little-seed-cardputer-adv.bin) through [Launcher](https://github.com/bmorcelli/Launcher). Physical installation and playback still need verification.
- **ADV-emu.** Use the same binary with its [matching flash profile](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/flash-profile.zip). [Local setup](https://github.com/mdmarinato/adv-emu#run-an-esp32-s3-binary)

[Commands](PROJECT.md#littleseed-command-reference) · [Build](PROJECT.md#build-and-verify-littleseed) · [Status and roadmap](PROJECT.md#current-status)

littleseed by mdmarinato is distributed under MIT. The standalone simulator bundles ADV-emu controls and Velxio artwork under their respective licenses. [License](LICENSE) · [Credits and third-party licenses](PROJECT.md#license-and-credits)
