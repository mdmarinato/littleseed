# littleseed

**0.9.0 original-material source candidate. No firmware or release assets are supplied in this tree.** [Release gates and recovery](docs/install.md).

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![MIT license](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

A live-coding groovebox for the M5Stack Cardputer ADV. Sequence eight tracks, layer two drones, shape sounds and turn patterns into songs.

[Product overview](docs/overview.html) (HTML: open from a local checkout).

## Development builds

The [MDMA connection guide](https://github.com/mdmarinato/MDMA/blob/main/docs/interoperability.md) covers both clock directions. See [USB MIDI](docs/usb-midi.md), [BLE MIDI](docs/development.md#experimental-reciprocal-ble-follower-and-optional-note-monitor) and the [distribution review](docs/firmware-inputs.md) before using a development build. Experimental profiles remain separate from stock and require their own qualification.

## Explore

| Library | Orbit | Mixer |
| --- | --- | --- |
| [![Library](docs/screens/library.png)](docs/cardputer-library.md) | [![Orbit](docs/screens/orbit.png)](docs/commands.md) | [![Mixer](docs/screens/mute.png)](docs/commands.md) |

## First groove

Back up your projects before any future authorized update; this candidate is not an installation package. Start at low volume. At the welcome screen, press **Tab** for the Acid Bloom walkthrough or **Enter** for the console. Try `help groove` for examples.

## Guides

| Task | Documentation |
| --- | --- |
| Install or update firmware | [Cardputer ADV installation](docs/install.md) |
| Learn controls and sequence tracks | [Keyboard, tracks and transport](docs/commands.md) |
| Browse scenes and sound design | [Library and 104 scenes](docs/cardputer-library.md) · [Rhythm studies](docs/rhythm-studies.md) |
| Save and restore projects | [Presets and sessions](docs/commands.md#presets-and-sessions) · [Session compatibility](docs/install.md#session-compatibility) |
| Optional browser and offline tools | [Studio manual](docs/studio.md) · [Downloads](downloads/README.md) |
| Build and test | [Development guide](docs/development.md) · [Roadmap](docs/roadmap.md) |

## Development

[All documentation](docs/README.md) · [Changelog](CHANGELOG.md) · [Contributing](.github/CONTRIBUTING.md)

## Support and security

[Report a bug](https://github.com/mdmarinato/littleseed/issues/new?template=bug_report.md) · [Security and privacy](.github/SECURITY.md)

## Credits and license

By [mdmarinato](https://github.com/mdmarinato). Licensed under [MIT](LICENSE). See [credits](docs/references.md) and [third-party notices](docs/licenses.md).
