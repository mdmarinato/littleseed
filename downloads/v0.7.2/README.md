# littleseed 0.7.2

**[Download the Cardputer ADV application](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/littleseed.bin)** · [Play online](https://mdmarinato.github.io/adv-emu/littleseed/) · [Install and verify](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md)

## Try the controls

- Type `help` and choose a topic with **1–8**. Try `help kick` or `help groove`. **Tab** copies the example. Review it before pressing **Enter**.
- Save your work, then type `genre B8`. Press **Enter** twice at the empty prompt to browse and return with your edits intact. **W/S** browses pairs and **A/B** loads variations.
- Type `mix`. Select a track with **1–8** or either drone with **9/0**. **M** toggles mute on a numbered track. **Backspace** returns to the prompt.
- `preset empty` now cancels any pending chain even with extra whitespace. `clear` only clears feedback.

The audio engine renders ahead, reuses fixed voice and filter settings and stops processing exhausted filter tails. Orbit reuses ring positions. Studio smooths pattern changes and links the stereo limiter after pan.

## Downloads

| File | Purpose |
| --- | --- |
| [littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/littleseed.bin) | M5Launcher WUI → Menu → OTA |
| [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/simulator.html) | Offline Studio for Chrome or Chromium |
| [demos.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/demos.zip) | Editable projects, MIDI and audio renders |
| [flash-profile.zip](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/flash-profile.zip) | Bootloader and partitions for ADV-emu |
| [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/SHA256SUMS.txt) | SHA-256 of all four files |

## Hardware status

The 104 factory scenes matched the previous development build in host PCM tests. Earlier dense mixes missed deadlines on a physical ADV. The revised speaker path still needs a board retest. Run `audio reset` during playback and check Late, Empty, Underruns and Rejected. Start at low volume.

[Device checklist](https://github.com/mdmarinato/littleseed/blob/main/docs/roadmap.md) · [Software measurements](https://github.com/mdmarinato/littleseed/blob/main/docs/qualification.md) · [Command guide](https://github.com/mdmarinato/littleseed/blob/main/docs/commands.md)
