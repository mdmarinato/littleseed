**[Download littleseed 0.4.0](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/littleseed.bin)** · [Install and verify](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md) · [Controls](https://github.com/mdmarinato/littleseed/blob/main/docs/commands.md) · [Build and test](https://github.com/mdmarinato/littleseed/blob/main/docs/development.md)

## Studio, synthesis and sessions

Press **Play** in [Studio](https://mdmarinato.github.io/adv-emu/littleseed/) to hear Acid Bloom. Click steps to change the beat, select Bass, and drag resonance, accent and slide while it plays. Try House Lights for a layered groove or Dusk Drift for pads and drone. The Cardputer view shares the same mix.

- Shape 808-style drums, 303 bass, lead and pad voices. Mix eight sequenced channels with faders, meters, mute, solo and a shared delay. Control two drones independently.
- Loop up to eight chords, one per bar. Four local slots recall the mix, drone scenes and hotkeys. Save before replacing a preset. After loading, press **Play** to restart at bar one.
- On Cardputer, press **Enter** at the start prompt. Run each line separately.

```text
preset acid
bass1 resonance 65
bass1 slide 72
kick1 step 7
chords am f c g
```

Wait for the next bar, then use `save 1`. Try `preset house`, `load 1` and `play`.

## Downloads and verification

1. [Play online](https://mdmarinato.github.io/adv-emu/littleseed/) or save [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/simulator.html) and open it in Chrome or Chromium.
2. Verify the downloads with [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/SHA256SUMS.txt). Use `littleseed.bin` for M5Launcher OTA.
3. For [ADV-emu application mode](https://github.com/mdmarinato/littleseed/blob/main/docs/development.md#test-with-adv-emu), use the matching [flash profile](https://github.com/mdmarinato/littleseed/releases/download/v0.4.0/flash-profile.zip).

Native audio, Chromium playback, session recall and ADV-emu playback passed. The USB Serial/JTAG test also restored two tracks from emulated NVS. The UART0 fallback has no persistent slots. Physical Cardputer ADV validation, including sustained full-load playback, remains pending.

[Sound measurements](https://github.com/mdmarinato/littleseed/blob/v0.4.0/docs/references.md#sound-and-calibration) · [Changelog](https://github.com/mdmarinato/littleseed/blob/main/CHANGELOG.md) · [All downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.4.0)
