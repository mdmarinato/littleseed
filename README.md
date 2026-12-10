# littleseed

Command-driven drum machine, sequencer and drone synth for M5Stack Cardputer ADV.

## Play or download

[Play in the browser](https://mdmarinato.github.io/adv-emu/littleseed/) · [ADV-emu firmware runner](https://mdmarinato.github.io/adv-emu/)

The browser simulator runs the numbered-track audio engine and the ADV-emu virtual panel without installation. Use the ADV-emu firmware runner to boot the actual ESP32-S3 image with local QEMU. [Firmware emulation setup](docs/development.md#test-with-adv-emu)

- **Stable v0.1.1** uses the original command syntax. [Release](https://github.com/mdmarinato/littleseed/releases/tag/v0.1.1) · [Stable guide](https://github.com/mdmarinato/littleseed/blob/v0.1.1/README.md)
- **Development downloads** include the numbered-track firmware and the offline simulator. Open the latest successful run and download `cardputer-adv-firmware` or `littleseed-simulator` under **Artifacts**. [Development builds](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml?query=branch%3Acodex%2Fadv-session-controls)

On the Cardputer ADV, open **WUI** in M5Launcher, then choose **Menu → OTA** in its browser interface. Upload the application `.bin` from the release or `littleseed.bin` from the extracted CI artifact. For the offline simulator, save or extract `simulator.html` and open it locally in Chrome or Chromium. [M5Launcher 3.0.0](https://github.com/bmorcelli/Launcher/tree/3.0.0)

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
