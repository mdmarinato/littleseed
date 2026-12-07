# Source layout

| Path | Purpose |
| --- | --- |
| [`firmware/src/`](../firmware/src/) | Cardputer ADV application, hardware adapters and alternate subsystems |
| [`firmware/lib/mdma_core/`](../firmware/lib/mdma_core/) | Shared DSP, synthesis, sequencing and MIDI code |
| [`firmware/include/`](../firmware/include/) | Hardware and build constants |
| [`firmware/scripts/`](../firmware/scripts/) | App-image packaging and draft OTA tooling |
| [`firmware/platformio.ini`](../firmware/platformio.ini) | Arduino target and native configuration |
| [`simulator/`](../simulator/) | Browser synthesizer, sequencer, ADV-emu adapter and pinned build |
| [`docs/simulator.html`](simulator.html) | Generated standalone app for browser testing |
| [`docs/`](./) and [`.github/`](../.github/) | User guides, contribution templates and CI |

The first firmware import came from `Little-Seed-optimized.zip`. The original archive retains the planning notes and the prebuilt app image. That image is pending source and device verification. The [roadmap](roadmap.md) records the current development priorities, and generated firmware images belong in `firmware/dist/`.
