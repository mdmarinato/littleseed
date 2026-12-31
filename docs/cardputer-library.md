# Cardputer ADV library and performance commands

[Install](install.md) · [All commands](commands.md) · [Genre table and video sources](rhythm-studies.md) · [Studio](studio.md)

The ESP32-S3 application runs these commands in C++. Studio has its own genre selector and ORBIT view. Use the actual application on a Cardputer or through [ADV-emu](development.md#test-with-adv-emu) for the extra firmware commands and sampling.

## Play a scene

Press **Enter** during the [opening animation](images/boot.gif) or at the start prompt. Save your current work before launching a scene. Opening the library keeps your mix playing. Launching a pad immediately replaces it and restarts at bar one. Your four saved slots and keyboard bindings stay intact.

| Bank | Address range | Contents |
| --- | --- | --- |
| `genre` | A1–H4 | 10 families, 30 styles, 60 variations in [table order](rhythm-studies.md#choose-a-mix) |
| `study` | A1–D8 | 16 exercises, each with a base and a variation |
| `cross` | A1–B4 | 6 combinations of production techniques |

Press **Enter** with an empty prompt or type `bank`. Use **1**, **2** or **3** to choose a bank. **W/S** scrolls through pairs. The library opens on the current pair and highlights the playing variation. **Enter** returns to the prompt with edits intact. Only **A** and **B** load the first and second variation. The odd pad number is A and the following even number is B. **O** shows ORBIT, **T** shows Timeline, **L** returns to the library and **Q** returns to the command line. **Space** pauses or resumes inside a view. **Fn+Space** also works at the prompt. **G0** stops playback.

To skip the menus, enter one line at a time. Each line below is a separate example.

```text
genre A2
study A8
cross B4
chain study A7 A8 C3 C4
chain cross
```

A chain plays once in the given order. Supply 1–64 pads in one bank, or omit the pads to play that bank in full. Repeating an address repeats that scene. Each change loads the next session at a bar boundary, including its tempo and mixer settings. Effect tails reset. Individual scenes loop when launched without `chain`. Use `stop` to end a chain. A slot saves the current mix, excluding the chain, live audio and screen state.

On the Cardputer ADV and native USB emulator, `song save 1 genre A1 B2` stores just the factory addresses in a separate song slot (1–4). It overwrites that song slot, not the current mix or a mix slot, and does not start playback. `song show 1` previews the validated recipe without replacing the mix or stopping playback. Use Fn+; or Fn+. to page through long recipes, or Backspace to close. `song play 1` explicitly replaces the current mix and plays the saved chain once; save your mix first. Empty, invalid and unreadable recipes leave the current mix playing. A song recipe does not include user patterns, edited mixes, playback position or captured audio. UART0 fallback and the browser do not have these native song slots; the browser retains its own editable project songs. For an emulator build, add `--songs` to the [disposable NVS check](../tools/check-adv-emu-nvs.py) to verify that recipe and mix slots survive a cold restart independently.

## Watch and edit

Run `study A8`, then `orbit`. The kick anchors the center. Dots show the programmed rhythm and flashes follow actual triggers. Muted, paused and excluded tracks dim. **F** switches between the shortest repeating gate pattern and the full cycle. The period includes the 16-step bar. The 12-step part on C4 lines up every three bars. A matching rhythm can have different pitches or velocities.

Run `timeline` to see each row scroll past a fixed playhead. Each colored block is a programmed gate. Try **1**, then **M** to mute the kick in this example. Press **M** again to restore it. Keys **1–8** move focus to a channel. Press the selected key again to clear focus. **M** needs a focused channel.

**P** toggles visual motion in both views. The footer shows **P Still** when motion is on and **P Move** when it is off; the setting is shared between views. With motion off, Orbit hides the moving dots and flashes, and Timeline advances in steps. **F** folds repeats only in Orbit. Playback continues in both cases. Use **Space** to pause the music. **Q** leaves the view without stopping playback. On the USB emulation console, `back` also restores the prompt. The UART0 fallback supports the music commands and text status. The graphical views require the board or the native panel.

## Build your own variation

Start with an existing mix, then use `tracks` to inspect the channels. In the genre bank, channel 1 is kick, 2 is clap or snare, 3 is closed hat, 4 is bass and 5 is lead. Study order varies. The numbers in editing commands refer to mixer channels. Numbered instrument commands like `bass1` refer to the first instance of that instrument.

```text
genre A1
rhythm 4 16 3 6 7 11 14 15
map 4 note d2 d2 a1
map 4 gate 58 40
map 4 velocity 93 45 73
map 4 cutoff 26 48 71
answer 4 5 2
map 5 note d4 f4 a4
map 5 chance 100 60
save 1
```

| Operation | Rule |
| --- | --- |
| `rhythm 4 12 1 4 7 11` | Replace the gate pattern of channel 4. The second number is its cycle length from 1 to 64. List one-based steps within the cycle. Stored edits remain at their step numbers. |
| `answer 4 5 2` | Copy channel 4's gates and cycle onto existing channel 5 and rotate by two steps, wrapping at the end. The destination keeps its sound, notes and edits. Offset ranges from zero to one less than the cycle. |
| `map 3 velocity 90 38` | Alternate values over active hits in order, skipping rests. A shorter list repeats. Supply at most one value per hit. Velocity, gate and chance accept 0–100. Gate 0 leaves the natural tail. |
| `map 4 note c2 39 g1` | Mix named notes with MIDI values 0–127. |
| `map 4 shift -6 12` | Offset hits by −49 to +49 percent of a sixteenth. Negative values anticipate the beat. |
| `map 4 ms 7 21` | Convert milliseconds to the nearest percent of a step at the current BPM. Later tempo changes scale the delay. Values beyond the shift range are rejected. |
| `map 5 cutoff 25 57 83` | Write parameter locks on the active hits. Use a [lock parameter](studio.md#cardputer-and-terminal-reference) or `position` for sample start. A mix holds 128 locks. |
| `map 5 cutoff off` | Remove these locks on active hits. Mix numbers and `off` for selective removal. Use `hit` and `lock` for individual steps, including rests. |

### Try each of the sixteen techniques

Load the indicated scene first. Run the edits individually. Swap in the channel and values from your own arrangement to reuse a technique.

| Study | Technique | Try it |
| --- | --- | --- |
| A1 | Shaker dynamics | `map 2 velocity 87 45 68 13 93 76 35 99` |
| A3 | Syncopated bass | `rhythm 2 16 2 4 7 8 11 14 16` |
| A5 | Leave space for the kick | `rhythm 2 4 2 3 4` then `map 2 gate 63` |
| A7 | Nested loops | `rhythm 5 32 7 12` then `rhythm 6 64 2 6 11 15` |
| B1 | Late bass | `map 2 ms 7 21` |
| B3 | Pumping bass | `patch 2 duck 84` |
| B5 | Sparse acid replies | `rhythm 4 64 13 14 16 45 46 48` |
| B7 | Ghost percussion | `percussion1 level 50` then `map 5 velocity 98 22 58 32` |
| C1 | Detroit bounce and flam | `rhythm 1 16 1 4 7 11 14 16`, `snare1 level 37`, `map 3 shift 15` |
| C3 | Three beats against four | `rhythm 4 12 1` then `rhythm 5 12 1 4 7 11` |
| C5 | Three-step tom | `rhythm 4 3 1` |
| C7 | House shuffle | `map 3 ms 0 25 25` on this hat pattern, which has three hits per beat |
| D1 | Changing textures on C3 | `map 5 position 16 26 67 88 37 62 8 96` |
| D3 | Slice a vowel into a melody | `map 5 position 6 44 17 81` then `map 5 gate 36 78` |
| D5 | Build a groove in layers | `lead1 level 58`, `shaker1 level 39`, `timeline` |
| D7 | Answer percussion with an organ | `answer 5 6 2` then `pad1 level 73` |

## Sample the mix

The built-in source is an original synthetic vowel. On bass, lead or pad, `patch 5 osc 6` plays two overlapping grains with triangular windows. `patch 5 osc 7` reads a single slice and fades its end. Set a default start with `patch 5 width 25`. Step locks from `map 5 position 10 74` take priority. Use `map 5 position off` to return to the default.

1. Play `study D8`. Type `sample capture` during playback. Wait for **Sampler: captured mix**. A new capture replaces the previous take.
2. Start `study D2` to hear grains from the take. Try `study D4` for the one-shot version. Vary the note or position.
3. Type `sample builtin` to return to the synthetic source. Use this before comparing the factory examples.

Development checkpoint (host-qualified, not a published firmware feature yet): after a completed take, type `stop` then `sample reverse`. This reverses the exact 8,192 signed samples in the volatile take; both grain and slice playback use the reversed source. Repeat `sample reverse` to restore the original bytes, provided you have not recorded or imported a different take in between. Playback, paused voices, an incomplete capture and the built-in vowel all reject reversal. No gain, mix/session data or factory sound is changed unless you explicitly reverse a take. In the host slot rehearsal, keep the original slot and save a reversed version to a different slot.

Additional host-qualified development take edits (use `stop` first and save the original in a separate slot for comparison):

| Command | Explicit take edit |
| --- | --- |
| `sample trim` | Align the first nonzero sample to the start by rotating only exact leading digital zeros to the tail. Quiet nonzero audio is preserved. Fixed 8,192 frames; all-silent takes reject. |
| `sample rotate 128` | Circular shift left by 128 frames; `sample rotate -128` is the exact inverse. Range −8,191 to +8,191 frames. |
| `sample normalize` | Normalize to 80% of the positive PCM16 peak ceiling (26,214); optional target 1–100, e.g. `sample normalize 65`. Rounded integer gain, per-call boost capped at 16×; silent or excessively quiet takes reject without mutation. |
| `sample fade 64 128` | Linear fade-in/out in frames (about 2.9/5.8 ms). Edge endpoints are zero, the inner boundary is exactly unity, and overlapping fades reject. Use 0 to leave an edge untouched. |
| `sample crop 512 4096 32` | Keep frames 512–4095, move them to the beginning, zero-pad to 8,192 frames. Optional symmetric 32-frame ramps at the retained segment edges (not the padding end); omit for an exact cut. Save the original first. |
| `sample loop 512 4096 32` | Bake a repeated selection into the whole take, with optional tail/head crossfade of 32 frames. The new period is 3,552 frames. Omit crossfade for exact repeats. Save original and audition before committing. |

Trim/rotate preserve every sample value, but automatic trim does not store an undo offset: reload the original or rotate by the inverse of a known shift. Normalization and fading change the volatile PCM irreversibly through rounding; never treat them as automatic undo. Fading cannot amplify a sample or guarantee every click is removed. The percentage is source peak only, not mixed/acoustic level; keep the mixer conservative after boosting. These edits reject active/paused transport, builtin and incomplete capture, and do not alter a file already saved to a slot. These commands are not hardware-qualified or published in a firmware image yet.

For the host workflow, `capture-wav inspect INPUT.wav` reads a canonical take without writing; it reports exact leading/trailing zeros, signed endpoint samples and peak/RMS/DC statistics. `capture-wav edit INPUT.wav NEW.wav 'sample trim' 'sample normalize 80' 'sample fade 64 128'` runs the explicit owner edits then publishes a new take transactionally, never replacing the original. Use `capture-wav waveform INPUT.wav [START END]` for a read-only 32-bin signed min/max envelope (or zoom to an exact frame interval using up to 32 bins). The plot has fixed amplitude scale, and each line prints its exact half-open frame boundaries for crop selection. Use `capture-wav cutpoints INPUT.wav START END [RADIUS]` to suggest nearby low-amplitude zero-crossing boundaries (default 64 frames) without changing a take; choose the printed coordinates for crop/loop audition. For a non-destructive 2-second audition through the real grain or slice study, use `take-preview INPUT.wav NEW.wav grain|slice` and optionally pass quoted edits (e.g. `'sample crop 512 4096 32'`). The new WAV is audio for listening, not a loadable canonical take; the input and presets remain unchanged. For matched before/after in one file, use `take-preview INPUT.wav COMPARE.wav grain --ab "sample loop 512 4096 32"` (2 seconds original, ~250 ms silence, 2 seconds edited). The CLI also reports exact PCM peak/RMS and changed-frame/difference metrics; it does not automatically level-match either section. For a reusable bank of up to eight chop markers, run `take-chops grid INPUT.wav BANK.chops 0 8192 4` (or `take-chops create` with manual start/end pairs), `take-chops list INPUT.wav BANK.chops`, then `take-chops export INPUT.wav BANK.chops 2 CHOP.wav 32` to create a separate canonical chop with optional edge fade. A source-bound sidecar preserves the original and markers, not live device slot metadata. Audition one marker without a new canonical file using `take-chops audition INPUT.wav BANK.chops 2 AUDITION.wav grain 32`, or compare all markers in order using `take-chops reel INPUT.wav BANK.chops REEL.wav slice 32` (2 seconds per chop, ~250 ms of silence between). These are host tools, not Cardputer file commands.

Capture records the next 8,192 post-mixer samples in mono at 22,050 Hz, about 372 ms at 16 bits. C3 plays the capture at its recorded rate. The single shared RAM buffer survives changes of scene until replaced, cleared or powered off. It does not record the microphone or save captured audio in NVS. Slots containing oscillator 6 or 7 require the new firmware. Avoid overwriting an older slot until you have checked your mix.

## Crossovers

| Pads | Base | Variation |
| --- | --- | --- |
| A1 / A2 | Classic House at 125 BPM | Latin 3–2 clave |
| A3 / A4 | UK Garage at 132 BPM | Hypnotic 12-step percussion |
| A5 / A6 | Uplifting Trance at 138 BPM | Acid Techno filter sweep |
| A7 / A8 | Melodic Trap at 140 BPM | Dubstep wobble |
| B1 / B2 | Detroit Street at 96 BPM | Boom Bap hat delay |
| B3 / B4 | Drum & Bass at 172 BPM | Half-time drums with an 86 BPM feel |
