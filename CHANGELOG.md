# littleseed changelog

[Install and verify](docs/install.md) · [Roadmap](PROJECT.md#roadmap)

## 0.4.0

- [Studio](docs/commands.md#studio) joins the Cardputer view with an editable sequencer, eight channel strips, live synth controls, two additive drone strips, a delay return and a master waveform.
- Three playable presets introduce [chord progressions and sound design](docs/commands.md#sound-design-and-chords). The drum models and 303 filter, accent and glide have new envelopes and voicing. [Audio measurements](docs/references.md#sound-and-calibration)
- Four local session slots store the mix, groove recipes, drone scenes and hotkeys. Loading starts stopped. Browser storage and Cardputer NVS are independent.

- The emulated Cardputer yields to the keyboard and display between PCM blocks when audio falls behind. The physical speaker path is unchanged.
- [Development checks](docs/development.md#development-loop) now cover an eight-pad mix with both drones, browser audio after pause and G0, and pause and resume on both ADV-emu consoles. Use `make setup` once and `make check` for the native and browser checks.

[Release notes](downloads/v0.4.0/README.md) · [Checksums](downloads/v0.4.0/SHA256SUMS.txt) · [Downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.4.0)

## 0.3.0

Four numbered groove recipes drive linked tracks. Both drones support scene controls. Lead and pad add sine, triangle and pulse. USB diagnostics report audio timing, queue underruns and heap use. The full-load test on a physical Cardputer ADV remains pending.

[Release notes](downloads/v0.3.0/README.md) · [Checksums](downloads/v0.3.0/SHA256SUMS.txt) · [Downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.3.0)

## 0.2.0

Introduced numbered tracks and dual drones. [Command guide](https://github.com/mdmarinato/littleseed/blob/v0.2.0/docs/commands.md)

## 0.1.1

The original command syntax shipped with a Launcher application and offline simulator. [Original guide](https://github.com/mdmarinato/littleseed/blob/v0.1.1/README.md)
