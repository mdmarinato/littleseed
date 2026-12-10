# littleseed

Command-driven drum machine, sequencer and drone synth for M5Stack Cardputer ADV.

## Play or download

[Play in the browser](https://mdmarinato.github.io/adv-emu/littleseed/) · [ADV-emu firmware runner](https://mdmarinato.github.io/adv-emu/)

The browser simulator runs the numbered-track audio engine and the ADV-emu virtual panel without installation. Use the ADV-emu firmware runner to boot the actual ESP32-S3 image with local QEMU. [Firmware emulation setup](docs/development.md#test-with-adv-emu)

- **v0.3.0 preview** adds numbered groove recipes, full scene controls for both drones, named lead and pad waveforms, and Cardputer audio diagnostics. [v0.3.0 release](https://github.com/mdmarinato/littleseed/releases/tag/v0.3.0)
- **v0.2.0 preview** includes the first numbered-track commands and dual drones. [v0.2.0 release](https://github.com/mdmarinato/littleseed/releases/tag/v0.2.0) · [v0.2.0 command guide](https://github.com/mdmarinato/littleseed/blob/v0.2.0/docs/commands.md)
- **Stable v0.1.1** uses the original command syntax. [v0.1.1 release](https://github.com/mdmarinato/littleseed/releases/tag/v0.1.1) · [Stable guide](https://github.com/mdmarinato/littleseed/blob/v0.1.1/README.md)

On the Cardputer ADV, open **WUI** in M5Launcher, then choose **Menu → OTA** in its browser interface. Upload the release application `.bin`. For offline playback, download `simulator.html` from the same release and open it in Chrome or Chromium. [M5Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0)

## Quick start

Press **Enter** at `> littleseed start`. Enter one command per line. Each new track takes an ID, an engine and a pattern.

```text
kick1 808 techno4
kick2 sub techno4
kick2 level 35
drone1 additive cosmic1
```

Use `pause`, `play` and `stop` for session transport. Type `mix` for track details, `help` for commands or press **Tab** to complete a unique prefix. [Command guide](docs/commands.md)

[Build and test](docs/development.md) · [Status and roadmap](PROJECT.md) · [References and credits](docs/references.md)
