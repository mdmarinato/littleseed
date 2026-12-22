# littleseed 0.8.6 for M5Stack Cardputer ADV

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.8.6/littleseed.bin)** · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.8.6/SHA256SUMS.txt) · [Installation guide](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md)

Back up your projects and verify the application against the manifest. In M5Launcher, open **WUI → Menu → OTA**, select only `littleseed.bin` and press **Start Update**. Begin at low volume.

## What changed

The firmware button in [offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.8.6/simulator.html) now follows the latest stable release. The archived 0.8.5 simulator linked to 0.7.2. To reinstall 0.8.6 after a later release, use the versioned links above.

The ADV diagnostic screen reports 0.8.6. Audio processing, saved projects, controls and the flash layout are unchanged from 0.8.5. If you only need the corrected simulator, download the HTML and keep your current firmware.

## Verification and limits

[Main CI](https://github.com/mdmarinato/littleseed/actions/runs/50957745254) built the application and simulator. The four files from the [packaging workflow](https://github.com/mdmarinato/littleseed/actions/runs/50958073287) matched the release manifest. The hosted Studio matched the offline simulator byte for byte.

Physical speaker timing, MIDI and SD persistence still need board testing. Start with the [device checklist](https://github.com/mdmarinato/littleseed/blob/main/docs/roadmap.md).

[Source](https://github.com/mdmarinato/littleseed/tree/v0.8.6) · [MIT license](https://github.com/mdmarinato/littleseed/blob/v0.8.6/LICENSE) · [Credits](https://github.com/mdmarinato/littleseed/blob/v0.8.6/docs/references.md) · [Dependency licenses](https://github.com/mdmarinato/littleseed/blob/v0.8.6/docs/licenses.md)
