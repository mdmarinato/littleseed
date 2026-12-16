# littleseed changelog

[Install and verify](docs/install.md) · [Roadmap](PROJECT.md#roadmap)

## 0.7.0

- The shared C++ engine improves sine accuracy, blends retriggered notes, extends kick and bass tails and varies the metal response with hit velocity. The stereo room rolls off bass and damps the reflections. Existing mixes retain their settings and may sound different.
- [Studio](docs/studio.md) unifies starters and genre styles in Library. The A/B buttons name each variation and history restores the mix title.
- Live playback requests 48 kHz and displays the actual rate. Studio exports stereo 48 kHz WAV as dithered 24-bit PCM or 32-bit float. The demo pack includes both Night Garden renders.
- [Cardputer ADV](docs/cardputer-library.md) records the post-mixer signal in 16 bits. The native output remains mono at 22.05 kHz.
- [Verification and release files](downloads/v0.7.0/README.md) · [Checksums](downloads/v0.7.0/SHA256SUMS.txt) · [Audio measurements](docs/references.md#sound-and-calibration)

## 0.6.0

- [Cardputer ADV](docs/cardputer-library.md) gains a keyboard library, one-shot chains, ORBIT and a scrolling Timeline. The C++ score compiler builds 60 genre presets, 32 study pads and 12 crossovers.
- `rhythm`, `map` and `answer` edit cycles, repeated parameters, timing and response patterns. New native oscillators play grains or slices from a generated vowel or a short post-mixer capture. Captured audio stays in RAM.
- [Studio](docs/studio.md) adds Genres, ORBIT and 12 pairs of listening exercises. The demo archive contains three portable banks with 96 sessions verified against the firmware. Both engines support per-step 808 glide.
- [Verification and release files](downloads/v0.6.0/README.md) · [Checksums](downloads/v0.6.0/SHA256SUMS.txt) · [Source videos and observations](docs/rhythm-studies.md)

## 0.5.0

- [Studio](docs/studio.md) adds five workspaces, a piano roll, velocity, gate, probability, swing, signed microtiming and 128 parameter locks per mix.
- The shared engine adds 909-style drums, paired oscillators, envelopes, filter modes, LFO, PWM, FM, three-band EQ, compression, ducking and master effects. The browser has stereo output. Firmware retains the mono speaker path.
- Studio stores 64 pattern snapshots, up to 64 song sections, 16 local timbres and 32 recent edits. Launch pads with Web MIDI and export editable projects, stereo WAV or MIDI.
- The release includes Night Garden and two native demos. The new loader accepts 0.4 sessions. Physical performance, flash capacity and external MIDI hardware remain unverified.

[Release notes](downloads/v0.5.0/README.md) · [Checksums](downloads/v0.5.0/SHA256SUMS.txt) · [Downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.5.0)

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
