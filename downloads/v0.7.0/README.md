**[Play littleseed](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Download Cardputer firmware](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/littleseed.bin)** · [Studio manual](https://github.com/mdmarinato/littleseed/blob/v0.7.0/docs/studio.md) · [Install and verify](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md)

## Try the new engine

Open **Library → Tech House → Minimal** in Studio. Play **A · Short bass**, then **B · Extra clicks**. On Cardputer ADV, enter `genre A7` and `genre A8`. Listen for the kick tail, the pitched percussion and the way the bass notes join.

The shared synth uses a more accurate sine wave and short transitions between notes. The 808 adds a second harmonic, the 303 blends in its fundamental and the kick settles into a longer tail. The hats respond to stroke strength. The stereo room filters low frequencies from its return and softens successive reflections. Existing sessions keep their settings and may sound different.

**Library** brings starters and ten genres into one browser control. Choose a collection and style without changing the current playback. The two variation buttons describe what will play. Undo restores the previous mix and its name.

## Export a mix or song

In Studio, open **Project**, choose **Current mix** or **Song**, then choose the output. Both WAV files include the master effects, volume and limiter. Check levels before export.

| Output | Use |
| --- | --- |
| Master 32-bit float | A stereo 48 kHz WAV with the engine samples for further mixing or mastering |
| Export 24-bit PCM | A stereo 48 kHz WAV with dither on the final conversion |
| Export MIDI | Notes, velocity, gate and tempo for another sequencer |

Studio requests 48 kHz for playback and shows the actual engine rate. The [demo pack](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/demos.zip) contains both Night Garden WAVs, its MIDI and editable project, three portable banks and two mono examples.

## Cardputer ADV and verification

Firmware captures 8,192 mono samples in 16-bit RAM. Playback stays at 22.05 kHz mono. Native tests render all 104 scenes, check that every A/B pair differs and compare the 96 shared sessions with Studio byte for byte. The browser tests verify the 48 kHz files against the engine output. ADV-emu covers USB Serial/JTAG, UART0 and flash recall over USB. Physical speaker, full-load and external MIDI tests remain open.

[Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/simulator.html) · [ADV-emu flash profile](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/flash-profile.zip) · [SHA-256 manifest](https://github.com/mdmarinato/littleseed/releases/download/v0.7.0/SHA256SUMS.txt) · [Measurements](https://github.com/mdmarinato/littleseed/blob/v0.7.0/docs/references.md#sound-and-calibration) · [All downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.7.0)
