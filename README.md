# littleseed for M5Stack Cardputer ADV

Command-line drum machine, sequencer and drone synth. [0.0.3 beta releases and audio demos](https://github.com/mdmarinato/littleseed/releases/tag/v0.0.3-beta)

## Play

Download the [0.0.3 beta simulator](https://github.com/mdmarinato/littleseed/releases/download/v0.0.3-beta/simulator.html) and open the HTML in Chrome or Chromium. Press **Enter** at `> littleseed start`, then run:

```text
tempo(140) && kit(808) && kick(house) && clap(house) && bass(303, shifted)
```

Use **Up** and **Down** for history, **Esc** to stop, and `--help` for commands.

## Firmware

- **Cardputer ADV.** Install the [0.0.3 beta application binary](https://github.com/mdmarinato/littleseed/releases/download/v0.0.3-beta/little-seed-cardputer-adv.bin) through [Launcher](https://github.com/bmorcelli/Launcher). Physical installation and playback still need verification.
- **ADV-emu v0.5.2.** The current firmware build uses the native LCD and keypad and sends audio over USB Serial/JTAG. Open a full-flash image or use the Launcher application with its matching flash profile. For the published 0.0.3 beta, use the UART0 bridge. [Local setup](PROJECT.md#test-with-adv-emu) · [ADV-emu v0.5.2](https://github.com/mdmarinato/adv-emu/releases/tag/v0.5.2)

[Commands](PROJECT.md#littleseed-command-reference) · [Build](PROJECT.md#build-and-verify-littleseed) · [Status and roadmap](PROJECT.md#current-status)

littleseed by mdmarinato is distributed under MIT. The standalone simulator bundles ADV-emu controls and Velxio artwork under their respective licenses. [License](LICENSE) · [Credits and third-party licenses](PROJECT.md#license-and-credits)
