# littleseed for M5Stack Cardputer ADV

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![Latest stable release](https://img.shields.io/github/v/release/mdmarinato/littleseed?label=version)](https://github.com/mdmarinato/littleseed/releases/latest)
[![Project license, MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
[![Hosted simulator](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml)

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/littleseed.bin)** · Stable 0.7.2 · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/SHA256SUMS.txt) · [Verify and install with M5Launcher](docs/install.md)

Back up your projects. In [M5Launcher](docs/install.md#cardputer-adv), open **WUI → Menu → OTA** and select the verified application image. Start at low volume.

Sequence eight tracks, layer two drones and arrange patterns into songs on the M5Stack Cardputer ADV.

[Quick start](#first-groove) · [Guides](docs/README.md) · [Developer setup](docs/development.md#development-loop) · [Contribute](.github/CONTRIBUTING.md) · [Security](.github/SECURITY.md)

| Library | Orbit | Mixer |
| --- | --- | --- |
| ![Library showing the current variation](docs/screens/library.png) | ![Six tracks in Orbit](docs/screens/orbit.png) | ![Drone 2 selected and muted](docs/screens/mute.png) |

**[New in 0.7.2](downloads/v0.7.2/README.md)** · Browse without losing edits, copy a help example with Tab and mute either drone from the mixer. The engine spends less time processing silence. [Performance results and hardware limits](docs/qualification.md)

## First groove

After installation, press **Enter** to start. Type these lines one at a time at the `>` prompt, starting at low volume.

```text
vol 25
kick1 808 house1
bass1 303 house1
drone1 additive cosmic1
mix
```

Press **9**, then **M** to mute the drone. Press **M** again to bring it back. Press **Backspace** to return to the prompt. Type `save 1` to overwrite local slot 1 before loading another mix. Use `load 1`, then `play` to recall it.

## Cardputer controls

| Where | Keys | Action |
| --- | --- | --- |
| Prompt | **Enter** | Run the line. With an empty line, browse the library. |
| Library | **1–3**, **W/S**, **A/B** | Choose a bank, browse a pair and launch one variation. **Enter** returns without loading. |
| Library and live views | **O**, **T**, **L**, **Q** | Open Orbit, Timeline or Library, or return to the prompt. |
| Orbit and Timeline | **1–8**, **M**, **P** | Focus a channel, toggle its mute or turn visual motion on and off. Playback continues. |
| Playback | **Fn + Space**, **G0** | Pause or resume, or stop and rewind. |
| Master | **Fn + =**, **Fn + -** | Raise or lower volume by five points. |
| `help` | **1–8**, **Fn + ;** or **Fn + .**, **Tab** | Pick a topic, browse examples and copy one to edit. Try `help groove`. |
| `mix` | **1–8**, **9/0**, **M** | Select a numbered track or either drone, then toggle mute. |
| Editing | **Tab**, **Backspace**, **Fn + comma** or **Fn + slash** | Complete a prefix, erase a character or move the cursor. |

**Save before loading a preset or scene.** `stop` keeps tracks. The legacy `stop()` command deletes them. Sample captures stay in RAM. For dense mixes, check speaker timing with `audio reset` during playback. [Check your device](docs/development.md#diagnose-audio-on-cardputer-adv)

## Guides

| Task | Guide |
| --- | --- |
| Install or update | [M5Launcher](docs/install.md) · [Firmware and checksums](downloads/) |
| Learn the instrument | [Commands](docs/commands.md) · [104 scenes and sampling](docs/cardputer-library.md) · [Rhythm studies](docs/rhythm-studies.md) |
| Save a mix | [Presets and sessions](docs/commands.md#presets-and-sessions) · [Compatibility](docs/install.md#session-compatibility) |
| Follow development | [Changelog](CHANGELOG.md) · [Roadmap](docs/roadmap.md) · [Verification](docs/qualification.md) |

## Optional tools

[Studio online](https://mdmarinato.github.io/adv-emu/littleseed/) · [Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/simulator.html) · [Demo projects](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/demos.zip) · [Studio manual](docs/studio.md) · [ADV-emu](docs/development.md#test-with-adv-emu)

[Studio online](docs/development.md#hosted-simulator) includes the updated command bar and preset browser. The offline download preserves the 0.7.2 interface.

## Development

Run `make setup` once, `make test` for native changes and `make check` for the complete software suite.

[Build and test](docs/development.md) · [Source layout](docs/development.md#repository-layout) · [Release files](downloads/README.md)

## Support and security

[Report a bug](https://github.com/mdmarinato/littleseed/issues/new?template=bug_report.md) · [Contribute](.github/CONTRIBUTING.md) · [Security and privacy](.github/SECURITY.md)

## Attribution and use

Independent firmware by [mdmarinato](https://github.com/mdmarinato) · [MIT license](LICENSE) · [References and credits](docs/references.md) · [Third-party notices](docs/licenses.md)
