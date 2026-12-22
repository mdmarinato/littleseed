# littleseed 0.7.2 for M5Stack Cardputer ADV

**[Download littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/littleseed.bin)** · [SHA-256](https://github.com/mdmarinato/littleseed/releases/download/v0.7.2/SHA256SUMS.txt)

This is an archived release for Cardputer ADV. For a new installation, use the [current stable release](https://github.com/mdmarinato/littleseed/releases/latest). To install exactly 0.7.2, use the firmware and checksum linked above.

Back up your projects and verify `littleseed.bin` against SHA256SUMS.txt. In M5Launcher, open **WUI → Menu → OTA**, select only the verified `littleseed.bin` application and press **Start Update**. Start at low volume.

## Try the controls

- Type `help` and choose a topic with **1–8**. Try `help kick` or `help groove`. **Tab** copies the example. Review it before pressing **Enter**.
- Save your work, then type `genre B8`. Press **Enter** twice at the empty prompt to browse and return with your edits intact. **W/S** browses pairs and **A/B** loads variations.
- Type `mix`. Select a track with **1–8** or either drone with **9/0**. **M** toggles mute on a numbered track. **Backspace** returns to the prompt.
- `preset empty` now cancels any pending chain even with extra whitespace. `clear` only clears feedback.

The engine renders ahead and skips silent filter tails.

## Hardware status

The 104 factory scenes matched the previous development build in host PCM tests. Earlier dense mixes missed deadlines on a physical ADV. The revised speaker path still needs a board retest. Run `audio reset` during playback and check Late, Empty, Underruns and Rejected.

[Current device checklist](https://github.com/mdmarinato/littleseed/blob/main/docs/roadmap.md) · [0.7.2 software measurements](https://github.com/mdmarinato/littleseed/blob/v0.8.5/docs/qualification.md#playback-comparison) · [Command guide](https://github.com/mdmarinato/littleseed/blob/v0.7.2/docs/commands.md)

## Credits and source

Independent firmware by [mdmarinato](https://github.com/mdmarinato) for M5Stack Cardputer ADV. [Source for 0.7.2](https://github.com/mdmarinato/littleseed/tree/v0.7.2) · [MIT license](https://github.com/mdmarinato/littleseed/blob/v0.7.2/LICENSE) · [References and credits](https://github.com/mdmarinato/littleseed/blob/v0.7.2/docs/references.md)
