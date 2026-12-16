**[Play littleseed](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Download Cardputer firmware](https://github.com/mdmarinato/littleseed/releases/download/v0.6.0/littleseed.bin)** · [Library and commands](https://github.com/mdmarinato/littleseed/blob/v0.6.0/docs/cardputer-library.md) · [Install and verify](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md)

## Play the library on Cardputer ADV

Press **Enter** to start. Press **Enter** again to browse, then use **1–3** to select a bank, **W/S** to move and **A/B** to hear either variation. Save your current mix before launching a scene. Press **O** for ORBIT, **T** for Timeline or **Q** for the prompt.

| Bank | Pads | What to try |
| --- | --- | --- |
| Genres | 60 | Compare 30 styles across 10 families with `genre A1` and `genre A2`. |
| Studies | 32 | Try `chain study A7 A8` to hear longer cycles, or `study D2` to play moving grains. |
| Crossovers | 12 | Play `cross B4` for a half-time beat over a Drum & Bass line. |

## Write your own variation

Enter the following lines separately on the board. The bass repeats every three beats. The lead answers two sixteenths later.

```text
genre A1
rhythm 4 12 1 4 7 11
map 4 velocity 92 45 74 60
answer 4 5 2
map 5 note d4 f4 a4
orbit
```

The new commands also support probability, note length, millisecond offsets and repeating parameter locks. The 808 can slide into a note with a per-step Slide lock. The native grain and slice oscillators play an original vowel or a short post-mixer capture. A capture lives in RAM and lasts about 372 ms. Save slots keep the settings and omit the audio. Firmware slots using the new oscillators require 0.6.

## Studio and offline projects

Open **Genres** or **ORBIT** in Studio. [The demo pack](https://github.com/mdmarinato/littleseed/releases/download/v0.6.0/demos.zip) includes `genres.seed`, `studies.seed` and `crossovers.seed`, alongside Night Garden, three WAVs and a MIDI file. Use **Project → Open project** to load one bank at a time. The browser has 24 study pads. The extra eight studies, sampling commands, native chains and Timeline run in the ESP32-S3 firmware.

## Verification and downloads

Native tests render all 104 scenes at 22.05 kHz mono and check all 52 pairs for distinct output. The 96 shared session records match Studio byte for byte. Studio renders stereo at the browser sample rate. ADV-emu checks both USB Serial/JTAG and UART0, graphical views on the native panel and NVS recall over USB. Physical speaker, sustained load and external MIDI checks remain pending.

[Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.6.0/simulator.html) · [ADV-emu flash profile](https://github.com/mdmarinato/littleseed/releases/download/v0.6.0/flash-profile.zip) · [SHA-256 manifest](https://github.com/mdmarinato/littleseed/releases/download/v0.6.0/SHA256SUMS.txt) · [Listening sources](https://github.com/mdmarinato/littleseed/blob/v0.6.0/docs/rhythm-studies.md) · [All downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.6.0)
