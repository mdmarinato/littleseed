# littleseed

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![Hosted simulator](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml)

A programmable groovebox for M5Stack Cardputer ADV and the browser. Start with a beat, edit eight sequencer channels and two drones, then shape each sound as the track plays.

**[Play littleseed](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Download littleseed 0.7.0](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/littleseed.bin)**

[Cardputer library](docs/cardputer-library.md) · [Studio manual](docs/studio.md) · [Install and verify](docs/install.md) · [Controls](docs/commands.md) · [Build and test](docs/development.md) · [Release notes](https://github.com/mdmarinato/littleseed/releases/tag/v0.7.0)

## Quick start

| Bank | Cardputer ADV | Studio |
| --- | --- | --- |
| [Genres](docs/rhythm-studies.md#choose-a-mix) | 60 scenes in 10 families | **Library** or `genres.seed` |
| [Studies](docs/cardputer-library.md#try-each-of-the-sixteen-techniques) | 16 techniques with 32 A/B examples | **ORBIT → Load studies** or 24 pads in `studies.seed` |
| [Crossovers](docs/cardputer-library.md#crossovers) | 12 scenes from House to Drum & Bass | Open `crossovers.seed` from the demo pack |

### Studio

1. Open [Studio](https://mdmarinato.github.io/adv-emu/littleseed/) and press **Play** for Acid Bloom. Open **Library → Tech House → Minimal** to try a short bass groove on **A** and extra clicks on **B**.
2. Select Bass and open **Piano roll**. Choose a note and lock the cutoff to that step. In **SYNTH** mix a second oscillator into the bass. In **MIXER** select a channel and adjust its pan, EQ or compression.
3. Save your work, then try **SONG → Load demo → Play song**. Use **LIVE** to launch the four Night Garden patterns. Open **Project** to export a mix or song.

Studio exports stereo WAV at 48 kHz. Choose **Master 32-bit float** for further processing or **Export 24-bit PCM** for delivery. Both versions of Night Garden are in the demo pack. [Audio measurements](docs/references.md#sound-and-calibration)

[Download the demo pack](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/demos.zip) · [Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/simulator.html) · [Test firmware in ADV-emu](docs/development.md#test-with-adv-emu)

## Cardputer ADV

![Library, ORBIT and Timeline running in ADV-emu](docs/images/adv-views.png)

Press **Enter** at `> littleseed start`, then **Enter** again to browse. Select **1–3** for the bank, **W/S** for the pair and **A/B** to play. Save your current mix first. Press **O** for ORBIT, **T** for Timeline or **Q** for the prompt. Try these commands one at a time.

```text
genre A1
rhythm 4 12 1 4 7 11
map 4 velocity 92 45 74 60
answer 4 5 2
orbit
```

The firmware runs in C++ with 16-bit mono playback and sample capture at 22.05 kHz. Try [sample capture and granular playback](docs/cardputer-library.md#sample-the-mix) or enter `chain study D1 D2`. Studio adds stereo, an arranger, history, file export and MIDI input. [Hardware verification is pending](PROJECT.md#roadmap).

## Verify and contribute

Run `make setup` once and `make check` after changes. [Development setup and focused tests](docs/development.md#development-loop)

[Changelog](CHANGELOG.md) · [Roadmap](PROJECT.md#roadmap) · [Contributing](.github/CONTRIBUTING.md)

[Release files](downloads/v0.7.0/README.md) · [Checksums](downloads/v0.7.0/SHA256SUMS.txt)

## Support

[Report a bug](https://github.com/mdmarinato/littleseed/issues/new) · [Security and privacy](.github/SECURITY.md) · [Documentation](docs/README.md)

## Attribution and use

littleseed by [mdmarinato](https://github.com/mdmarinato) uses the [MIT license](LICENSE). [References and credits](docs/references.md) · [Simulator panel and notices](simulator/vendor/adv-emu/)
