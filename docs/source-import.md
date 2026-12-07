# Source import and layout

The initial firmware import came from `Little-Seed-optimized.zip`. The original archive used Windows path separators. The repository uses the following layout:

| Path | Purpose |
| --- | --- |
| [`firmware/src/`](../firmware/src/) | Cardputer ADV application, hardware adapters and alternate subsystem implementations |
| [`firmware/lib/mdma_core/`](../firmware/lib/mdma_core/) | Shared DSP, synthesis, sequencing and MIDI code |
| [`firmware/include/`](../firmware/include/) | Firmware configuration |
| [`firmware/scripts/`](../firmware/scripts/) | PlatformIO app-image copy and draft OTA packaging |
| [`firmware/platformio.ini`](../firmware/platformio.ini) | Arduino target and native configuration |
| [`simulator.html`](simulator.html) | Standalone browser simulator |
| [`roadmap.md`](roadmap.md) | Development priorities drawn from the original plan |
| [`LICENSE`](../LICENSE) | Imported license and notices |

The original archive retains the prebuilt app image and the full planning notes. The app image has no verified link to this source revision. Build output belongs in `firmware/dist/`. Use [the installation guide](install.md) for release and verification status.
