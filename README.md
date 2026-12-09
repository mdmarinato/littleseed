# littleseed

Command-driven drum machine, sequencer and drone synth for M5Stack Cardputer ADV.

[Download firmware](https://github.com/mdmarinato/littleseed/releases/latest) · [Open the offline simulator](https://github.com/mdmarinato/littleseed/releases/latest/download/simulator.html) · [Command guide](docs/commands.md)

## Quick start

1. Download the Cardputer ADV application from the release. New builds package it as `littleseed.bin`.
2. Open **WUI** in **M5Launcher 3.0.0**, then choose **Menu → OTA** in its browser interface. Select the application file and start the update. [M5Launcher](https://github.com/bmorcelli/Launcher/tree/3.0.0)
3. Open littleseed and press **Enter** at `> littleseed start`. Type `--help` for the command guide.

On the development build, enter these commands one at a time:

```text
kick.808.house && clap(house) && bass.303.shifted
drone(root=a2,seed=42,voices=4)
drone_stop()
```

Use **G0** on the ADV or **Esc** in the simulator to stop playback.

## Project links

[Build and test](PROJECT.md#build-and-verify-littleseed) · [Roadmap](PROJECT.md#open-work) · [Licenses and credits](PROJECT.md#license-and-credits)
