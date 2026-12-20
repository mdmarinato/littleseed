# Browser controls for littleseed

[Install the firmware](install.md) · [Try commands online](https://mdmarinato.github.io/adv-emu/littleseed/) · [Terminal](commands.md) · [Project status](roadmap.md)

[Genre library, ORBIT and listening studies](rhythm-studies.md)

**Cardputer via ADV-emu** uses the virtual board and a WebAssembly engine. For the native C++ sampler, scene chains, Timeline and keyboard views, use the [board application](cardputer-library.md).

## First performance

Run `littleseed start` in **Command line**. Open **Commands** for examples. Press **Play** to start Acid Bloom. Switch between SEQ, SYNTH, MIXER, SONG, LIVE and ORBIT without interrupting playback. **Cardputer via ADV-emu** opens the virtual keyboard and display on the same engine. Start in the Cardputer tab before using Controls if you want a blank terminal.

Open **Current preset** above the sequencer. Choose **Bank → Starter presets**, then select a preset and press **Load preset**. The equivalent commands are `preset acid` (Acid Bloom), `preset house` (House Lights), `preset dusk` (Dusk Drift) and `preset empty` (empty session). For a genre, choose **Tech House → Minimal**, then press **A · Short bass** or **B · Extra clicks**. Browsing leaves playback alone. The name above the grid follows the loaded mix. Switching mixes replaces the current tracks and settings. Undo restores the last mix and its name. Save a project to keep your edits.

Try **SONG → Load demo → Play song** for *Night Garden*. The demo replaces your current bank after confirmation. Save a project first. It runs at 124 BPM across four editable patterns.

| Section | Bars | Arrangement |
| --- | --- | --- |
| A1 | 2 | Triangle and sine pad with a soft hat and chorus |
| A2 | 4 | 909 kick and clap, kick ducking and 808 bass |
| A3 | 4 | 303 bass with edited notes, gate, drive and filter locks |
| A4 | 2 | Pad and delay return |

Choose **Project → Source → Song** to render the full arrangement. Switch the source back to **Current mix** to render a single part for 1–64 bars.

## SEQ

Click a step to toggle it. Click a track name to select its sound. **Shift + click** opens the step inspector without toggling the hit. On touch screens use **Piano roll** and the Step selector. The grid scrolls horizontally on narrow displays.

The roll shows the selected octave and the current chord for pitched tracks. Dim green notes come from the engine. Bright notes are explicit pitches. Choose an octave and click a note to enable the step and override its pitch. **Auto pitch** restores the generated note. **Reset step** removes the step settings and locks while retaining its on/off state. The explicit pitch overrides a pad chord with one note. Drums use the timing and lock controls without the note grid.

| Control | Range | Behavior |
| --- | --- | --- |
| Velocity | 0–100 | Scale the trigger amplitude. Zero skips the hit. |
| Gate | 0–100 | Percentage of a sixteenth note before release. Zero uses the natural decay or one step for sustained voices. |
| Chance | 0–100 | Deterministic probability per pass. The sequence repeats from the same seed on rewind. |
| Timing | −49 to +49 | Percentage of a step before or after the grid. An early first note starts on beat one. |
| Swing | 0–75 | Delay even-numbered steps across the mix. Combined positive offsets stop at 95%. |
| Lock | 128 stored values per mix | Override one parameter until the next trigger on that track. Choose a parameter, set a value and press Apply. Click a lock to inspect it, then Remove to clear it. |

A lock changes the sound of the hit without changing the track's base value. A step can carry several locks. Choices use the numeric indices listed below. A filter lock needs a pitched sound for pitched modulation. A width lock needs a pulse oscillator.

## SYNTH

Select a channel in the mixer, then choose an engine. The large controls are shared with SEQ. Drag up or right, hold Shift for fine movement, use the arrow keys or double-click for the default. Tune spans one octave either side of center. Attack takes up to 200 ms. Decay shapes the tail. Tone brightens or darkens the sound.

- **Drums** offer 808 and 909 voices, plus a sub kick. The 909 variant uses a different kick sweep, a stronger transient and a shorter, brighter noise component on the other drums.
- **Bass** adds 808 and 303 voicing. The 303 uses a resonant sweep, accented steps and slide. Lead and pad start from sine, triangle or pulse.
- **Oscillators** provide a source override and a second oscillator on bass, lead and pad. Raise Blend to hear oscillator two. Detune offsets its pitch by about ±50 cents. PWM sets pulse width. FM modulates the first oscillator's phase using the second oscillator.
- **Envelope** combines Attack and Decay with Sustain and Release. Sustain sets the held level. Release ranges from 3 ms to 1 second after the gate. Retriggering the same track starts its next note.
- **Filter** selects legacy, low-pass, high-pass or band-pass. Adjust Cutoff and Reso. Filter env and cutoff LFO modulation use the three new modes.
- **Modulation** routes a single LFO to pitch, cutoff, amplitude or pulse width. Rate spans 0.05–15.05 Hz. Raise Depth to hear the change.
- **Timbre** saves one of 16 browser-local patches. Select a slot and press Store. Recall it on the same instrument type. Patches exclude steps, channel level, pan, EQ and send. Save a project to keep the timbres currently assigned to its tracks.

## MIXER

Each channel has a fader, peak readout in dBFS, mute and solo. Select a strip to edit pan, low/mid/high EQ, compressor, kick ducking and transient emphasis. Pan and EQ center at zero on the display. The command value for center is 50. The kick detector works before the fader, so a muted kick can still drive ducking. [Advanced sidechain routing](legacy-commands.md)

Use **Send** in the selected synth to feed the shared delay. Set delay time in milliseconds or choose a synced division. Feedback and Return control repeats and wet level. The master bus adds distortion, chorus, flanger, reverb and a peak limiter. The limiter value lowers the sample ceiling from full scale toward half scale. In the 0.7.2 development build, the louder stereo channel controls gain reduction on both sides. Turning chorus, flanger and reverb all the way down clears their shared delay memory. Start with low playback volume. Peak readouts use the mixer's percentage meters, so very low levels can round to silence.

Studio requests 48 kHz stereo and shows the actual engine rate when audio starts. A browser that rejects 48 kHz can use its default rate. The engine uses floating point for the mix, delay and room reflections. The room return rolls off low frequencies to leave space for the kick and bass. The device or OS may resample the signal. Cardputer ADV plays 16-bit mono at 22.05 kHz. Speaker headroom and sustained performance still need measurement.

## SONG and LIVE

1. Create a sound in SEQ. In SONG choose A1 and press **Store mix**. A pattern captures a complete mix with tempo and harmony. Choose a destination to copy it. **Load** recalls the selected pattern stopped.
2. Store more patterns across A1–H8. **+ Song** appends a reference to the selected pad. Replacing a pad changes each section that references it. Use arrows to reorder, set 1–16 bars per section and remove unused sections. A song has up to 64 sections.
3. **Play song** restarts each stored mix from bar one and stops after the final section. Tails and drone evolution restart at section boundaries. In the development build, playback and audio export smooth the first 2 ms at 48 kHz from the last delivered stereo frame. MIDI stays on the same grid. Use `pause` and `play` to hold and resume the song countdown. The legacy forms `pause()` and `play()` work too. Edit the arrangement before pressing Play song again.
4. In LIVE use the stored pads to switch at the next sequencer bar. A stopped transport launches immediately. The spectrum follows the browser output.
5. **Connect MIDI** requests input access in browsers with Web MIDI. Notes 36–99 select A1–H8, CC7 controls volume, CC74 controls reverb, and transport start and continue play the current mix. In the development build MIDI Stop pauses playback so Continue can resume. Use the on-screen Stop button to reset playback. Access depends on browser support and permission. No SysEx access is requested.
6. Bind a command in LIVE. Alt + key loads it into the prompt. Ctrl + Alt + key executes it. On Cardputer, Fn takes the place of Alt. The hotkey bank has 12 bindings including the default volume keys.

**Undo / Redo** or **Ctrl+Z / Ctrl+Shift+Z** recall up to 32 recent edits in the browser. Drag edits on the same parameter are grouped. A mix recall rewinds playback, and loading a saved project clears edit history. Pending bar changes must land before a snapshot can be taken.

## Files and storage

- **Save / Load** uses four local slots. Browser slots include the current mix, pattern bank and song. Firmware slots include one mix and hotkeys in NVS. Loading an existing 0.4 session supplies neutral defaults for the new controls. Keep a backup before overwriting a slot. Slots written with the new sampler oscillators require firmware 0.6 or newer. Captured audio is temporary.
- **Save project** downloads an editable `.seed` JSON file containing the current mix, all stored pads and the song. **Open project** validates session checksums, control ranges and section references before replacing the current mix. Shortcut bindings travel with a mix. Load only projects whose shortcuts you trust.
- **Master 32-bit float** renders the stereo master at 48 kHz directly from the engine. Use this WAV for further processing. It includes the master volume, effects, clip mode and limiter. Lower the levels before rendering if the mix sounds overloaded.
- **Export 24-bit PCM** renders the same stereo mix at 48 kHz and applies triangular dither at the last conversion. Use this WAV for delivery. Both WAV formats use an independent renderer and leave live playback alone.
- **Export MIDI** writes a type 0 file with tempo events, actual note triggers, gate and velocity at 480 ticks per quarter note. Percussion uses MIDI channel 10. Pitched parts use their mixer channel. MIDI captures sequencer events before mute and solo, without drone audio, effects or synthesizer settings. All exports stop at the selected bar boundary and support up to five minutes.
- The bank, arrangement, timbre library, edit history, MIDI input and file export run in Studio. The shared engine handles the note events, locks, synthesis and DSP on both platforms.

## Cardputer and terminal reference

Use a one-based **mixer channel** and **step**. The fourth channel of Acid Bloom is the bass. Send each line separately.

```text
preset acid
hit 4 3 note g1
hit 4 3 velocity 80
hit 4 3 gate 60
hit 4 3 chance 90
hit 4 3 shift -10
lock 4 3 cutoff 32
lock 4 3 resonance 78
patch 4 osc 2
patch 4 second 2
patch 4 blend 28
patch 4 mode 1
patch 4 depth 33
patch 4 target 1
bus swing 16
bus sync 3
bus verb 25
save 1
```

Use `hit 4 3 note off`, `hit 4 3 clear` or `lock 4 3 cutoff off` to remove an override. MIDI notes 0–127 and named notes are accepted. For a drum launch try `kick1 909 house2`. A new pattern or kit can change trigger positions. Use a new mix or delete a channel to discard its editor data.

| Command family | Parameters | Values |
| --- | --- | --- |
| `patch 4` | `osc` | 0 engine, 1 sine, 2 saw, 3 pulse, 4 triangle, 5 noise |
| `patch 4` | `second` | 0 sine, 1 saw, 2 pulse, 3 triangle, 4 noise |
| `patch 4` | `mode` | 0 legacy, 1 low-pass, 2 high-pass, 3 band-pass |
| `patch 4` | `target` | 0 pitch, 1 cutoff, 2 level, 3 width |
| `patch 4` | `blend detune sustain release rate depth width fm env low mid high comp pan duck punch` | 0–100 each |
| `lock 4 3` | Any patch parameter, plus `tune attack decay tone resonance accent slide cutoff drive tremolo send level` | Same ranges as the base control, or `off` |
| `bus` | `swing` | 0–75 |
| `bus` | `sync` | 0 free, 1 quarter, 2 eighth, 3 sixteenth, 4 thirty-second |
| `bus` | `verb chorus flanger distort limit` | 0–100 each |

[Full command list](commands.md) · [Build and test](development.md) · [Licenses and model limits](references.md)
