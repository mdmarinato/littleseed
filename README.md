# littleseed

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![Hosted simulator](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml)

A programmable groovebox for M5Stack Cardputer ADV and the browser. Sequence eight tracks, layer two drones and shape each sound while the beat plays.

**[Play online](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Cardputer firmware 0.7.0](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/littleseed.bin)** · [Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/simulator.html) · [Demo pack](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/demos.zip)

[Install and verify](docs/install.md) · [Checksums](downloads/v0.7.0/SHA256SUMS.txt) · [Release notes](downloads/v0.7.0/README.md) · [All releases](https://github.com/mdmarinato/littleseed/releases)

## Studio

1. Press **Play** for Acid Bloom. Save the mix before switching to **Library → Tech House → Minimal**. Try the short bass groove on **A** and extra clicks on **B**.
2. Select Bass in **Piano roll** and lock the cutoff to a step. Blend a second oscillator in **SYNTH** or adjust pan, EQ and compression in **MIXER**.
3. Try **SONG → Load demo → Play song**. Launch the four Night Garden patterns in **LIVE**. Open **Project** to export stereo 48 kHz WAV or MIDI.

[Studio manual](docs/studio.md) · [Genre and study banks](docs/rhythm-studies.md) · [Demo projects](docs/install.md#demo-pack)

## Cardputer ADV

![Library, ORBIT and Timeline running in ADV-emu](docs/images/adv-views.png)

Press **Enter** at `> littleseed start`, then **Enter** again to browse 104 scenes. Choose a bank with **1–3**, select a pair with **W/S** and play **A** or **B**. Press **O** for ORBIT, **T** for Timeline or **Q** for the prompt.

Save your mix before loading a scene. Enter these lines one at a time to load a groove, edit its rhythm and hear a response on another channel.

```text
genre A1
rhythm 4 12 1 4 7 11
map 4 velocity 92 45 74 60
answer 4 5 2
orbit
```

The device plays and captures 16-bit mono audio at 22.05 kHz. [Physical validation is pending](PROJECT.md#roadmap).

[Library and sampler](docs/cardputer-library.md) · [0.7.0 controls](https://github.com/mdmarinato/littleseed/blob/v0.7.0/docs/commands.md) · [Emulate the firmware](docs/development.md#test-with-adv-emu)

## Project

[0.7.2 is in development](CHANGELOG.md#072-unreleased). A test build stuttered on Cardputer ADV. The revised audio queue [awaits a hardware retest](PROJECT.md#roadmap).

[Documentation](docs/README.md) · [Development controls](docs/commands.md) · [Build and test](docs/development.md) · [Contribute](.github/CONTRIBUTING.md) · [Report a bug](https://github.com/mdmarinato/littleseed/issues/new) · [Security](.github/SECURITY.md)

littleseed by [mdmarinato](https://github.com/mdmarinato) · [MIT license](LICENSE) · [References and credits](docs/references.md) · [Simulator panel notices](simulator/vendor/adv-emu/)
