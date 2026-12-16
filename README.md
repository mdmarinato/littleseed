# littleseed

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![Hosted simulator](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml)

Make electronic music in your browser or on the M5Stack Cardputer ADV. Program a beat, shape a bass line, mix eight sequencer channels and two drones, then save the session.

**[Play littleseed](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Download littleseed 0.4.0](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/littleseed.bin)**

[Install and verify](docs/install.md) · [Controls](docs/commands.md) · [Build and test](docs/development.md) · [Release notes](https://github.com/mdmarinato/littleseed/releases/tag/v0.4.0)

## Quick start

1. Open [Studio](https://mdmarinato.github.io/adv-emu/littleseed/) and press **Play**. Try **Acid Bloom** for a 303 bass line, **House Lights** for a layered beat or **Dusk Drift** for a quieter mix with a drone.
2. Click steps to change the rhythm. Select **Bass** and drag **Reso**, **Accent** or **Slide**. Use **S** to solo, **M** to mute and **Send** to feed the shared delay.
3. Choose a slot and **Save** before switching presets. **Load** recalls a stopped mix. Press **Play** to restart at bar one.

On Cardputer ADV, press **Enter** at `> littleseed start`. Try these commands one at a time.

```text
preset acid
bass1 resonance 65
kick1 step 7
chords am f c g
```

[Studio controls](docs/commands.md#studio) · [Presets and sessions](docs/commands.md#presets-and-sessions) · [Sound design](docs/commands.md#sound-design-and-chords)

[Offline simulator](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/simulator.html) · [Test firmware in ADV-emu](docs/development.md#test-with-adv-emu)

Physical Cardputer ADV verification of this version is pending. [Test coverage and roadmap](PROJECT.md)

## Verify and contribute

Run `make setup` once and `make check` after changes. [Development setup and focused tests](docs/development.md#development-loop)

[Changelog](CHANGELOG.md) · [Roadmap](PROJECT.md#roadmap) · [Contributing](.github/CONTRIBUTING.md)

[Release files](downloads/v0.4.0/README.md) · [Checksums](downloads/v0.4.0/SHA256SUMS.txt)

## Support

[Report a bug](https://github.com/mdmarinato/littleseed/issues/new) · [Security and privacy](.github/SECURITY.md) · [Documentation](docs/README.md)

## Attribution and use

littleseed by [mdmarinato](https://github.com/mdmarinato) uses the [MIT license](LICENSE). [References and credits](docs/references.md) · [Simulator panel and notices](simulator/vendor/adv-emu/)
