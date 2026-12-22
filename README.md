# littleseed firmware for M5Stack Cardputer ADV

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![Latest stable release](https://img.shields.io/github/v/release/mdmarinato/littleseed?label=version)](https://github.com/mdmarinato/littleseed/releases/latest)
[![Project license, MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.8.6/littleseed.bin)** · Stable 0.8.6 · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.8.6/SHA256SUMS.txt) · [Verify and install with M5Launcher](docs/install.md)

Back up your projects. In [M5Launcher](docs/install.md#cardputer-adv), open **WUI → Menu → OTA** and select the verified application image. Start at low volume.

Sequence eight tracks, layer two drones and arrange patterns into songs on the M5Stack Cardputer ADV.

[Quick start](#first-groove) · [Guides](docs/README.md) · [Developer setup](docs/development.md#development-loop) · [Contribute](.github/CONTRIBUTING.md) · [Security](.github/SECURITY.md)

| Library | Orbit | Mixer |
| --- | --- | --- |
| ![Library showing the current variation](docs/screens/library.png) | ![Six tracks in Orbit](docs/screens/orbit.png) | ![Drone 2 selected and muted](docs/screens/mute.png) |

**[New in 0.8.6](downloads/v0.8.6/README.md)** · Studio’s firmware button now follows the latest stable application. You can update the offline simulator without reflashing your ADV. [Hardware checks](docs/roadmap.md#device-validation)

## First groove

At the ADV welcome screen, press **Tab** for the Acid Bloom walkthrough or **Enter** to go straight to the console. Type these lines one at a time at the `>` prompt, starting at low volume.

```text
vol 25
kick1 808 house1
bass1 303 house1
drone1 additive cosmic1
mix
```

Press **9**, then **M** to mute the drone. Press **M** again to bring it back. Press **Backspace** to return to the prompt.

**Choose a slot you can overwrite.** Pick one of the four local slots (1–4) before loading another mix. For example, `save 1` replaces the contents of slot 1. To recall that mix, type `load 1`, then `play`. [Local slots](docs/commands.md#presets-and-sessions) do not sync between the Cardputer and the browser.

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
| Follow development | [Changelog](CHANGELOG.md) · [Roadmap](docs/roadmap.md) · [0.8.6 checks](downloads/v0.8.6/README.md#verification-and-limits) · [0.7.2 measurements](docs/qualification.md) |

## Development

Start a [development branch](.github/CONTRIBUTING.md#start-a-development-branch). Run `make setup` once, `make test` for native changes and `make check` for the complete software suite.

[Build and test](docs/development.md) · [Source layout](docs/development.md#repository-layout) · [Release files](downloads/README.md)

## Support and security

[Report a bug](https://github.com/mdmarinato/littleseed/issues/new?template=bug_report.md) · [Contribute](.github/CONTRIBUTING.md) · [Security and privacy](.github/SECURITY.md)

## Attribution and use

Independent firmware by [mdmarinato](https://github.com/mdmarinato) · [MIT license](LICENSE) · [References and credits](docs/references.md) · [Third-party notices](docs/licenses.md)
