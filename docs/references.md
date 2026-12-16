# References and credits

## Listening exercises

[Sixteen linked studies](rhythm-studies.md#compare-the-studies) document the source, cue, observation and adaptation for each video. The firmware uses original synthesis and a generated vowel. For repeatable edits, see [the command recipes](cardputer-library.md#try-each-of-the-sixteen-techniques).

## Rhythm transcriptions

Keep source screenshots and archives outside the repository. Record English source metadata, `studies`, `metric_plan`, variants and uncertainties in the JSON. Use zero-based steps within each visible bar, with `null` for unknowns. Casepeat uses zero-based steps across the full loop. Regenerate the C++ reference tables with `python3 tools/generate-references.py` and verify with `--check`. [Casepeat Subculture](../data/references/casepeat_subculture_midi_database.json) · [Rhythm studies I](../data/references/rhythm-studies-01.json) · [Rhythm studies II](../data/references/rhythm-studies-02.json)

## Sound and calibration

The `sub` kick falls toward 49 Hz and the `808` toward 54 Hz. Ordinary bass defaults to A1. Generated Subculture uses F♯2, while the direct preset preserves the transcribed F♯4 and D4 events and pickup overlap. The default lead and pad can clash on C and C♯. Session harmony aligns generated parts. Direct Subculture pads move from A major to E major, and `lead(subculture)` and `lead(subculture_alt)` preserve the two transcriptions.

Studio 0.5 introduced a 909-style kit, a two-oscillator voice, a state-variable filter and stereo effects. These are original synthesis models. The 12-bar [Night Garden example](../simulator/example.mjs) in Studio 0.7 renders at 48 kHz in stereo. FFmpeg measured −17.4 LUFS integrated and −2.8 dBTP in both the 24-bit PCM and 32-bit float versions (23.23 seconds). A rendered file cannot establish the level at the physical speaker.

Studio 0.7 and the native engine use a shared sine approximation, a smoother transition between pitched notes, longer kick tails and velocity-sensitive metal partials. The stereo room uses separate reflection patterns for the center and sides. The Studio delay and room use float buffers. Firmware stores delay samples in 16 bits to fit ESP32-S3 memory.

The 0.4 kick combines a short pitch sweep, a noise transient and a saturated tail. Snare uses two body resonances. Clap uses three bursts and the hats combine metallic oscillators with noise. The 303 bass uses a saw with smoothed edges, a resonant filter sweep, accent and glide. These synthesis models still need comparison with instrument recordings.

The following 0.7 measurements use the native 22.05 kHz mono renderer, 24 seconds from bar one and each preset's default soft clipping. Reproduce them with `make demo`, then change the preset name as needed.

```sh
build/render build/acid.wav 24 'preset acid'
ffmpeg -nostats -i build/acid.wav -filter_complex ebur128=peak=true -f null -
```

| Preset | Integrated loudness | True peak |
| --- | --- | --- |
| Acid Bloom | −17.3 LUFS | −1.5 dBTP |
| House Lights | −17.3 LUFS | −1.2 dBTP |
| Dusk Drift | −19.6 LUFS | −5.9 dBTP |

The historical measurements below used 24-second mono renders at 22.05 kHz, hard clipping and FFmpeg `ebur128=peak=true`. These measurements describe the reference scenes listed here. The current CI demos render Acid Bloom and a cosmic drone.

| Reference scene | Integrated loudness | True peak |
| --- | --- | --- |
| House with 808 kick, clap and shifted 303 bass | −18.1 LUFS | −0.3 dBTP |
| Subculture with 808 kick, 303 bass, slide 3 lead and pad | −17.1 LUFS | −1.1 dBTP |
| Cosmic drone, seed 42, root 55 Hz and four voices | −33.9 LUFS | −20.5 dBTP |

## License and credits

Original littleseed code by mdmarinato is MIT. The standalone HTML embeds GPL-3.0-only ADV-emu controls and AGPL-3.0-or-later Cardputer artwork by David Montero Crespo. [MIT license](../LICENSE) · [ADV-emu](https://github.com/mdmarinato/adv-emu) · [Velxio artwork](https://github.com/davidmonterocrespo24/velxio/blob/a7336ecd038c066bec0d33cba4edae4fb727796b/docs/img/boards/cardputer-adv.png)

Original synthesis draws on locally archived design references. [Aciduino](../data/references/upstream/aciduino/) · [AcidBox](../data/references/upstream/AcidBox/) · [BoomBaby](../data/references/upstream/BoomBaby/) · [DaisySP](../data/references/upstream/DaisySP/) · [acidflow](../data/references/upstream/acidflow/) · [ESP32Synth](../data/references/upstream/ESP32Synth/) · [linuxwave](../data/references/upstream/linuxwave/)

The drone session also draws on the supplied DRONEGEN brief. [mdrone](https://github.com/gdamdam/mdrone) · [Mantice](https://github.com/bassimatte/mantice) · [Ambience](https://github.com/xow/ambience/tree/36901c2b776546ca40d679656f89fe9795aaecec)
