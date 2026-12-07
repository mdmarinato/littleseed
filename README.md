# littleseed for M5Stack Cardputer ADV

Command-line music instrument for M5Stack Cardputer ADV with a drum machine, sequencer and drone synth.

Play from the terminal, one instrument at a time or from a seeded groove.

**[Download firmware 0.0.2 Beta](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/little-seed-cardputer-adv.bin)** · **[Download standalone simulator](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/simulator.html)**

[Release notes and demos](https://github.com/mdmarinato/littleseed/releases/tag/v0.0.2-beta) · [Commands](PROJECT.md#littleseed-command-reference) · [Build](PROJECT.md#build-and-verify-littleseed) · [Development plan](PROJECT.md#roadmap)

## Quick start

In the development build, press **Enter** at `> littleseed start` to open the session. Use `--help` for commands and `clear` or `cls` to clear terminal feedback during playback.

Open the standalone HTML in Chrome or Chromium and paste this line into the terminal.

```text
tempo(140) && kit(808) && kick(house) && clap(house) && bass(303, shifted)
```

Press **Enter** to hear an 808 groove with a kick, clap, and 303 bass at 140 BPM. Use **Up** to recall the last line and **Esc** to stop.

## Commands

Run these one at a time after the groove starts.

```text
mute(kick)
return(kick, seconds=2)
hotkey(fn+4, mute(kick))
```

Start a drone with `drone(seed=42, mood=cosmic, root=55, voices=4)`, or enter `drone(key=detected, seed=42)` while rhythm tracks are playing to listen and transfer the detected key to a drone. Use `stop()` to leave the drone session. [Live key analysis](PROJECT.md#live-key-analysis) · [More commands](PROJECT.md#sequencing-and-sessions)

## Install and test

- **Cardputer ADV.** Install the application binary through Launcher using its SD menu or Web UI. Use **Fn + ;** to recall a command and **G0** to stop. [Launcher](https://github.com/bmorcelli/Launcher)
- **ADV-emu.** Load the application binary with its matching flash profile, or choose **Full flash** if your release includes `little-seed-full-flash.bin`. Send commands through the serial input. [ADV-emu setup](https://github.com/mdmarinato/adv-emu#run-an-esp32-s3-binary)

## Attribution and use

littleseed by mdmarinato is distributed under MIT. The standalone simulator includes [ADV-emu](https://github.com/mdmarinato/adv-emu) controls under GPL-3.0-only and Velxio artwork by David Montero Crespo under AGPL-3.0-or-later. [License](LICENSE) · [References and credits](PROJECT.md#license-and-credits)
