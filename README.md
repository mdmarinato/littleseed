# littleseed

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![Hosted simulator](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml)

Program a beat, design a synth sound and mix eight sequencer channels with two drones. Play the shared engine on M5Stack Cardputer ADV or arrange and export a complete song in your browser.

**[Play littleseed](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Download littleseed 0.5.0](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/littleseed.bin)**

[Studio manual](docs/studio.md) · [Install and verify](docs/install.md) · [Controls](docs/commands.md) · [Build and test](docs/development.md) · [Release notes](https://github.com/mdmarinato/littleseed/releases/tag/v0.5.0)

## Quick start

1. Open [Studio](https://mdmarinato.github.io/adv-emu/littleseed/) and press **Play**. Select Bass and open **Piano roll**. Choose a note, then lock a cutoff value to that step.
2. In **SYNTH** mix a second oscillator into the bass. In **MIXER** select a channel and adjust its pan, EQ or compression.
3. Save your work, then try **SONG → Load demo → Play song**. Use **LIVE** to launch the four Night Garden patterns. Open **Project** to export a mix or song.

[Download the demo pack](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/demos.zip) · [Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/simulator.html) · [Test firmware in ADV-emu](docs/development.md#test-with-adv-emu)

## Cardputer ADV

Press **Enter** at `> littleseed start`. Enter these commands one at a time.

```text
preset acid
hit 4 3 note g1
lock 4 3 cutoff 32
patch 4 blend 25
bus swing 15
```

Studio adds stereo, the song bank, history, file export and MIDI input. The board retains mono playback. Existing 0.4 mixes load with default step and effect settings. [Hardware verification is pending](PROJECT.md#roadmap).

## Verify and contribute

Run `make setup` once and `make check` after changes. [Development setup and focused tests](docs/development.md#development-loop)

[Changelog](CHANGELOG.md) · [Roadmap](PROJECT.md#roadmap) · [Contributing](.github/CONTRIBUTING.md)

[Release files](downloads/v0.5.0/README.md) · [Checksums](downloads/v0.5.0/SHA256SUMS.txt)

## Support

[Report a bug](https://github.com/mdmarinato/littleseed/issues/new) · [Security and privacy](.github/SECURITY.md) · [Documentation](docs/README.md)

## Attribution and use

littleseed by [mdmarinato](https://github.com/mdmarinato) uses the [MIT license](LICENSE). [References and credits](docs/references.md) · [Simulator panel and notices](simulator/vendor/adv-emu/)
