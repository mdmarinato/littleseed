**[Play littleseed 0.5.0](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Download firmware](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/littleseed.bin)** · [Studio manual](https://github.com/mdmarinato/littleseed/blob/v0.5.0/docs/studio.md) · [Install and verify](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md)

## From a step to a complete song

Select **SONG → Load demo → Play song** for *Night Garden*, a twelve-bar arrangement with four editable sections. Save your project first. Open **Project** to render a stereo WAV, export MIDI or save a portable `.seed` file.

| Workspace | What's new |
| --- | --- |
| SEQ | Piano roll, velocity, gate, probability, swing, microtiming and per-step parameter locks |
| SYNTH | 909-style drums, two oscillators, ADSR controls, modulation and 16 local timbre slots |
| MIXER | Pan, EQ, compressor, kick ducking, synced delay, chorus, flanger, reverb, distortion and limiter |
| SONG | 64 patterns, up to 64 sections and 32 recent edits |
| LIVE | Quantized pattern launches, spectrum, shortcuts and optional Web MIDI input |

## On Cardputer ADV

Press **Enter** at the start prompt and enter each line separately.

```text
preset acid
hit 4 3 note g1
hit 4 3 velocity 80
lock 4 3 cutoff 32
patch 4 osc 2
bus swing 16
```

The shared engine runs the step, synthesis and mixing commands. The board keeps mono output. Arrangement, history, stereo export and MIDI input run in Studio. The new loader reads 0.4 slots. Back up existing work before overwriting it.

## Files and checks

- [Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/simulator.html) and [demo pack](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/demos.zip) with three WAVs, the Night Garden project and its MIDI file.
- [M5Launcher application](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/littleseed.bin) and [matching ADV-emu flash profile](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/flash-profile.zip).
- [SHA-256 manifest](https://github.com/mdmarinato/littleseed/releases/download/v0.5.0/SHA256SUMS.txt). Run `sha256sum -c SHA256SUMS.txt` alongside the four files.

Native, WebAssembly, Chromium and both ADV-emu transports passed. The USB test includes emulated NVS recall. Physical Cardputer ADV performance, storage headroom and external MIDI hardware remain unverified.

[Changelog](https://github.com/mdmarinato/littleseed/blob/main/CHANGELOG.md) · [All downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.5.0)
