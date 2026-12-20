# littleseed 0.7.2 for M5Stack Cardputer ADV

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/littleseed.bin)** · Stable 0.7.2 · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/SHA256SUMS.txt) · [Verify and install with M5Launcher](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md)

Back up your projects and verify `littleseed.bin` against SHA256SUMS.txt. In M5Launcher, open **WUI → Menu → OTA**, select the application image and press **Start Update**. Start at low volume.

## Try the controls

- Type `help` and choose a topic with **1–8**. Try `help kick` or `help groove`. **Tab** copies the example. Review it before pressing **Enter**.
- Save your work, then type `genre B8`. Press **Enter** twice at the empty prompt to browse and return with your edits intact. **W/S** browses pairs and **A/B** loads variations.
- Type `mix`. Select a track with **1–8** or either drone with **9/0**. **M** toggles mute on a numbered track. **Backspace** returns to the prompt.
- `preset empty` now cancels any pending chain even with extra whitespace. `clear` only clears feedback.

The engine renders ahead and skips silent filter tails.

## Hardware status

The 104 factory scenes matched the previous development build in host PCM tests. Earlier dense mixes missed deadlines on a physical ADV. The revised speaker path still needs a board retest. Run `audio reset` during playback and check Late, Empty, Underruns and Rejected.

[Device checklist](https://github.com/mdmarinato/littleseed/blob/main/docs/roadmap.md) · [Software measurements](https://github.com/mdmarinato/littleseed/blob/main/docs/qualification.md) · [Command guide](https://github.com/mdmarinato/littleseed/blob/main/docs/commands.md)

## Optional tools

[Studio online](https://mdmarinato.github.io/adv-emu/littleseed/) · [Offline Studio](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/simulator.html) · [Demo projects](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/demos.zip) · [ADV-emu profile](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/flash-profile.zip)

Studio smooths pattern changes and links the stereo limiter after pan. The flash profile supplies bootloader and partition files for emulation.
