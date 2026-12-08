# littleseed

Command-line drum machine, sequencer and drone synth for M5Stack Cardputer ADV.

## Play

Open the downloaded HTML in Chrome or Chromium. Press **Enter** at `> littleseed start`, then run the line below. Use **Up** and **Down** for history, **Esc** to stop, and `--help` for commands. [Download the offline simulator](https://github.com/mdmarinato/littleseed/releases/download/v0.0.4-beta/simulator.html)

```text
tempo(140) && kit(808) && kick(house) && clap(house) && bass(303, shifted)
```

## Firmware

- **Cardputer ADV** uses the application binary through Launcher. [Firmware downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.0.4-beta) · [Launcher](https://github.com/bmorcelli/Launcher)
- **ADV-emu v0.5.2** runs littleseed 0.0.4 beta with the emulated LCD and keypad and streams audio over USB Serial/JTAG. The earlier littleseed 0.0.3 beta uses UART0. [Local setup](PROJECT.md#test-with-adv-emu)

[Commands](PROJECT.md#littleseed-command-reference) · [Build](PROJECT.md#build-and-verify-littleseed) · [Open work](PROJECT.md#open-work)

By mdmarinato. [MIT license](LICENSE) · [Third-party credits](PROJECT.md#license-and-credits)
