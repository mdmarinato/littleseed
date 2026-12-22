# Command guide

[First groove](#start-playing) · [Install](install.md) · [Studio controls](studio.md) · [Keyboard shortcuts](#keyboard)

## Find an example

Type `help` on the Cardputer ADV and press a number. Try `help kick`, `help groove`, `help drone` or `help audio` to go straight to an example. **Fn + ;** goes back one example and **Fn + .** moves forward within the category. **Tab** copies the line for editing. Only **Enter** at the prompt submits it. **Backspace** returns to the category list, then closes it.

| Key | Topic | What you can do |
| --- | --- | --- |
| 1 | Play | Start, pause, change tempo, browse scenes and chain variations |
| 2 | Tracks | Create, layer, stop, change or remove a part |
| 3 | Sound | Pick an engine, filter a voice or capture a sample |
| 4 | Rhythm | Edit patterns, chords, step locks and timing |
| 5 | Mix | Set levels, sends, clipping, mute, solo and routing |
| 6 | Drones | Tune, vary and recall an additive scene |
| 7 | Sessions | Save, restore or clear a mix |
| 8 | Device | Set up bindings and check speaker timing |

Studio shows the same groups for supported commands. Click an example to copy it, or type `help kick` and press **Tab** at the empty prompt. Speaker timing, native scenes and sample capture require the ADV application. For MIDI, see the [Studio guide](studio.md).

Use the [live performance timing guide](live-performance.md) to choose between immediate mixer moves and next-bar changes.

## Cardputer performance tools

Open [Library and performance commands](cardputer-library.md) for the 104 native scenes, all sixteen editable exercises, ORBIT, Timeline, sample capture and pad chains. Start with `genre A1`, `study D2` or `cross B4`. The browser uses [Library and ORBIT](rhythm-studies.md) and the three demo projects.

## Studio

Press **Play** to hear Acid Bloom. The initial preview is silent. Both views use the same mix, so you can edit a track in Studio, switch to **Cardputer** and continue with commands. To start with a blank terminal, switch to Cardputer before starting Studio.

1. **Sequencer** · Click a cell to toggle a hit. Each group of four steps is a beat. The outline shows the current step. Scroll longer patterns horizontally. Choose an instrument and **+ Track** to add a part at the next bar during playback.
2. **Synth** · Select a track name in the grid or mixer. Change engines in the selector. Drag a knob up or right to increase its value. Hold Shift for finer movement, use arrow keys or double-click to reset. The minus button deletes the selected track.
3. **Mixer** · Each sequencer channel has a fader, peak meter, mute (**M**) and solo (**S**). Solo buttons combine. The shared delay uses each track's Send knob. The master panel sets delay time, feedback and return level.
4. **Master** · Watch the output waveform and adjust volume or clipping. **Drone 1** and **Drone 2** toggle independent additive layers. Choosing a mood starts a scene. Adjust its fader, mute or use **↻** to vary it.
5. **Commands** · Choose a help example to copy it into the prompt. **Edit** beside Chords fills in the current progression. Edit the line and press Enter.

## Presets and sessions

Save your work before changing presets. Each preset replaces the tracks, effects, chords and temporary drone scenes. In Studio, open **Library → Starters**, select a mix and press **Play mix** or **Start empty**. A genre opens its own style list and two named variations. The commands below immediately load a starter from scratch.

| Preset | Command | Tempo | Arrangement |
| --- | --- | --- | --- |
| Acid Bloom | `preset acid` | 136 | Kick, closed hat, clap and 303 bass over Am, Am, F, G |
| House Lights | `preset house` | 124 | Four drums, 808 bass and triangle pad over Dm, B♭, F, C |
| Dusk Drift | `preset dusk` | 92 | Sine pad, triangle lead, shaker and a dark C2 drone over Cm, A♭, E♭, B♭ |
| Empty session | `preset empty` | 130 | Clear the mix and start with an empty grid |

Use **Save** or `save 1` through `save 4` to replace a slot. A dot marks occupied browser slots. Wait for pending bar changes and key detection to finish. Use **Load** or `load 1` through `load 4`, then **Play** to start at bar one. Loading replaces unsaved work. Invalid slots leave the current session intact.

A slot keeps track patterns, sound and mix settings, chords, groove recipes, drone scenes and shortcut bindings. It omits transient audio, delay tails and playback position. The browser uses local storage for the current site. File URLs and private windows can restrict storage. Cardputer ADV uses local NVS flash when space is available. The UART0 fallback has no session storage. Slots do not sync across browsers or devices.

## Sound design and chords

Enter one command per line. Knob values range from 0 to 100. Select an engine without replacing the rhythm, then listen while adjusting the sound.

```text
preset acid
bass1 solo
bass1 tune 50
bass1 attack 5
bass1 decay 70
bass1 tone 60
bass1 resonance 65
bass1 accent 90
bass1 slide 72
bass1 unsolo
chords am f c g
```

| Command | Effect |
| --- | --- |
| `bass1 sound 808` / `bass1 sound 303` | Keep the steps and settings while switching the voice on subsequent triggers. |
| `kick1 tune 50` | Center pitch. The full range spans one octave down to one octave up. |
| `kick1 attack 12` / `kick1 decay 70` | Add up to 200 ms of attack or extend the envelope tail. |
| `snare1 tone 65` | Darken below 50 or emphasize upper frequencies above 50. |
| `bass1 resonance 55` / `bass1 accent 80` / `bass1 slide 60` | Shape the 303 filter, accented steps and glide between overlapping notes. |
| `kick1 step 5` | Toggle one step in the current cycle, or in the incoming cycle if a pattern change is already queued. The edited rhythm becomes manual and stops following its kit or groove recipe. |
| `bass1 solo` / `bass1 unsolo` | Isolate one or more channels. Mutes still apply. |
| `send_master(delay=120,feedback=25,level=75)` | Set delay time (1–150 ms), feedback (0–85) and return level (0–100). |

Use `chords am f c g` for a four-bar loop. Enter one to eight space-separated roots with optional `#` or `b` and a lowercase `m` for minor. The first chord enters at the next bar during playback. Each lasts one bar. Generated bass, lead and pad parts follow the harmony. Explicit notes and reference transcriptions keep their pitches. Use `chords off` to return to the session key.

For an existing pad, use `pad1 voicing root` for the original root–third–fifth, `first` for third–fifth–upper root, `second` for fifth–upper root–upper third, or `open` for root–fifth–upper third. The next generated pad hit uses the voicing; sustained notes, explicit notes and reference transcriptions are unchanged. The chord name and progression do not change. This is a live setting: it stays with that track until you delete it or replace the session; saved mixes still recall with root voicing.

On the ADV, `pad1 tie on` lets a borrowed rhythm's first downbeat extend a pad chord that is still held, with the same pitches and engine. It keeps the oscillator phase and does not retrigger the envelope. Released notes, changed chords, step locks and shifted onsets use their normal trigger; `pad1 tie off` restores ordinary behavior. For a quick demo at 240 BPM, start `tempo 240; chords am; pad1 sine house1`, then set `patch 1 sustain 100`, `rhythm 1 16 16`, `pad1 tie on` and `scene pad1 genre A1 ch8`. The note at the end of the outgoing pattern can meet the matching first hit without a new attack. This is an opt-in live setting, not part of a mix save or MIDI export.

## Start playing

On the Cardputer welcome panel, Tab starts an optional Acid Bloom walkthrough; Enter opens the ordinary console without starting a demo. During the walkthrough, Tab copies the suggested action and Enter runs it. A step advances only after the engine confirms it. Use Backspace with an empty prompt to leave the walkthrough without stopping playback. The exercises are a kick-level change, Undo and a rhythm swap on the next bar.

Native console feedback distinguishes **Applied**, **Next beat**, **Next bar** and **Not applied**. Those labels do not change command syntax or the serial reply protocol. A value may be applied now even if it only becomes audible on the next hit.

On the Cardputer ADV, the opening animation lasts just under a second. Any key skips it and still performs its usual action. Press Enter during startup to start immediately. In the simulator view, press **Enter** at `> littleseed start`. Launch tracks with `track_id engine pattern`. The terminal supplies the `> ` prompt.

```text
kick1 808 techno4
kick2 sub techno4
bass1 303 techno4
drone1 additive cosmic1
drone2 additive cosmic2
```

Give each layer its own ID. Each sequenced instrument accepts IDs 1–8, with eight mixer channels shared across all sequenced tracks. Drones have two dedicated slots. Use `;` to group sequencer actions, as in `kick1 808 techno4; kick2 sub techno4`. Both `;` and `&&` work for numbered and legacy sequencer actions, including a mix of the two. Submit drone commands on their own lines.

The queue holds eight actions, including those already pending. A single live control such as `kick1 level 35` on an existing track does not need a queue slot. If a batch exceeds the space left, the terminal rejects the whole batch with `Queue full. Try after the next bar`. Previously queued actions stay in place.

## Tracks and transport

| Command | Result |
| --- | --- |
| `kick2 sub techno4` | Create Kick 2 or update its engine and pattern. |
| `kick2 level 35` | Set the level of Kick 2 to 35%. Try `kick2 level up 5` or `kick2 level down 5` for a relative move. |
| `kick2 mute` / `kick2 unmute` | Silence or restore output while the pattern advances. Sequenced tracks also accept fades such as `kick2 mute 2s` (1–300 seconds). |
| `kick2 pause` / `kick2 play` | Hold or resume the track. |
| `kick2 stop` | Stop and rewind the track. Use `kick2 play` to start it again. |
| `kick2 del` | Delete the track and its settings, and free the channel. |
| `pause` / `play` / `stop` | Pause, resume, or rewind the session. `stop` keeps configured tracks. **`stop()` (with parentheses) clears the tracks.** Session play respects individual track pause and stop states. |

Both drones support the same track controls from `level` through `del`. Use **G0** on the Cardputer ADV for session stop.

## Patterns and engines

| Track IDs | Engines | Patterns |
| --- | --- | --- |
| `kick1`–`kick8` | `808`, `909`, `sub` | `house1`–`house5`, `techno1`–`techno5` |
| `clap`, `snare`, `closed_hat`, `open_hat`, `shaker`, `percussion` + ID number | `808`, `909` | Same numbered house and techno patterns |
| `bass` + ID number | `303`, `808` | Same numbered house and techno patterns |
| `lead`, `pad` + ID number | `sine`, `triangle`, `pulse` | Same numbered house and techno patterns |
| `drone1`, `drone2` | `additive` | Eight moods and five numbered cosmic scenes |

Each sequenced instrument has its own part in each numbered pattern. Pattern variations and drone scenes are deterministic. Use `kit house2` to set the session pattern and `kick1 follow` to opt a track into that pattern. Launching an ID with an explicit pattern gives it its own pattern again. Launches and kit changes queue for the next bar during playback.

The numbered `kit house2` selects a sequence. For legacy calls, `kit(303)` selects default sounds. The fixed bank intentionally retains overlapping layers. Clap and snare share a rhythm, house uses identical steps for both hats, and techno's open hat steps are a subset of its closed hat steps. Each voice plays its own envelope on shared steps. Print the exact one-based steps with `python3 tools/generate-patterns.py --markdown`.

Lead plays melody and pad plays chords. Try `lead1 pulse techno4` for a rounded square wave with a fixed 50% duty cycle, and `pad1 triangle techno4` for a softer harmonic sound. `synth` is an alias for `sine`. The drum `808` and `909` sounds and the bass `303` and `808` sounds are circuit-inspired models. [Sound and calibration](references.md#sound-and-calibration)

### Borrow one layer's rhythm

`scene kick1 genre A1 ch1` copies only the gate steps and cycle from channel 1 of factory scene `genre A1` into the existing Kick 1. Use `genre`, `study` or `cross`; the source channel must contain the same instrument role. The destination keeps its sound, notes, step edits, locks and mixer settings. Session tempo, harmony and other tracks are not recalled. The destination detaches from its kit or generated groove.

During playback, the pattern starts at the next session bar. A paused session keeps the request queued for its next bar after Play; stopping commits pending settings without starting playback. Whole-scene chains do not accept this command. Scene rhythm borrowing does not read or change saved user slots. On Cardputer ADV, type `help scene` for an example. Tab completes the command, track or bank when the prefix is unique; enter the scene address and source channel yourself. This command is not exposed by the browser simulator.

## Numbered grooves

A groove recipe generates a part for each sequenced instrument. Use a groove ID in the pattern position of a numbered track.

```text
groove1 set house rolling seed 42
groove2 set techno broken seed 19
kick1 808 groove1; bass1 303 groove1
closed_hat1 808 groove2
pad1 triangle house2
grooves
```

There are four recipe slots. `grooves` lists their committed settings. Families are `house`, `techno`, `garage`, `psytrance`, and `subculture`. Variations are `straight`, `rolling`, and `broken`. The seed takes whole numbers from 0 to 999999999. With only a family specified, the recipe uses `straight` and seed 0. Slot 1 starts with `house straight seed 0`.

Each recipe edit occupies one action in the eight-action queue, regardless of how many tracks use it. During playback, `groove1 set house broken seed 42` replaces every bound part together at the next bar. The terminal prepares the new steps when it accepts the command. Tracks using another recipe or a fixed pattern keep their parts. The generated bass avoids its recipe's kick steps. A kick playing another pattern can still overlap. A different seed can leave some parts unchanged.

`groove2 del` detaches its tracks and keeps their current steps, cycle, swing and pitches. The mixer labels those parts `frozen`. Recreating a recipe leaves frozen tracks detached. Deleting `groove1` restores its default recipe for future launches. Other deleted slots become empty. Launching a track on an empty slot or with an empty generated part reports an error. Recipe settings last for the session. `stop()` clears the tracks and keeps the recipe settings. [Legacy groove compatibility](legacy-commands.md#generated-patterns)

## Drone scenes

Both drone tracks accept the same settings. Use the mood or a numbered cosmic scene in the third position. Append option and value pairs to customize it.

```text
drone1 additive dark seed 42 root a2 voices 4 tuning just
drone2 additive nature seed 19 key detected space 60
drone1 mutate 35
drone1 save 0
drone1 load 0
```

| Setting | Values |
| --- | --- |
| Mood | `classic`, `dark`, `bright`, `sacred`, `cosmic`, `minimal`, `industrial`, `nature` |
| `seed` | 0–999999999. `cosmic1` through `cosmic5` default to seeds 1–5. |
| `root` | 28–220 Hz in whole numbers, or a note between A0 and A3. `root a0` uses 27.5 Hz. A scene without `root` or `key detected` derives its root from the seed and mood. |
| `key detected` | Wait for bass, lead or pad audio to establish a pitch. Leave out `root` when using detection. |
| `voices` | 1–6 |
| `scale` | `open`, `suspended`, `minor`, `major`, `stack`, `dark` |
| `tuning` | `just`, `equal`, `drift`. The default is `just`, or `equal` with `key detected`. |
| `air`, `drift`, `time`, `bloom`, `space`, `sub`, `volume` | 0–100 |
| `journey`, `evolve` | 1–60 minutes and 0–600 seconds, respectively |
| `safe` | `on` or `off`. With `safe on`, scene `volume` values of 0–50 keep their normal gain, and higher values are capped at 50%. |

`mutate` takes a value from 0 to 100 for a running scene. Each drone can save and load scene settings in slots 0–9 for the current session. Use `level` for the track fader. The `volume` option sets gain inside the scene.

`key detected` starts analysis as needed and uses one result to set the new scene's root. If there is no usable pitch from bass, lead or pad, the request waits and a scene that is already playing continues. With the sequencer idle, it can use a previously detected pitch. Use `analyze` to inspect the pitch of the sequenced mix. `analyze stop` freezes the last reading and cancels pending detection on both drones.

A new drone stays silent while it waits for pitch. On the ADV, use `clear` to leave the paged `mix` view and look for `drone2` and its level in the main mixer. In the browser, the drone's status and scene details appear below the prompt once it starts.

## Mixer and hotkeys

| Command | Result |
| --- | --- |
| `audio` / `audio reset` | Physical ADV only. Show the current library address, timing, headroom and speaker queue counters since boot or the last reset. Use `audio reset` to start a fresh measurement without interrupting playback. Backspace closes the panel. [Check playback](development.md#diagnose-audio-on-cardputer-adv) |
| `mix` / `tracks` | Show three occupied slots per page. Press **1–8** for sequencer channels, **9** for drone 1 or **0** for drone 2. Press **M** to mute or unmute a selected numbered track. Waiting means the drone needs a pitch. **Backspace** leaves the mixer. |
| `tempo 140` | Set a tempo between 40 and 240 BPM. |
| `vol 80` | Set the master level to 80%. For relative changes, use `vol up 3` or `vol down 5`. |
| `clip hard` / `clip soft` | Select hard or soft clipping on the master output. |
| `kick1 send 20` | Set the sequencer track's send to the shared delay, from 0 to 100. Also accepts `up` or `down`. |
| `kick1 cutoff 45` | Adjust the track's cutoff, from 0 to 100. Relative moves start from the current cutoff target. |
| `kick1 drive 20` / `kick1 tremolo 15` | Adjust the track's drive or tremolo, from 0 to 100. |
| `binds` | List the current shortcuts. |
| `bind fn + vol up 3` | Set the volume-up shortcut. The `+` selects the `=` key. Use `bind fn + kick2 play` to bind a track action. |
| `bind fn - none` | Remove the volume-down shortcut. |
| `clear` | Clear command feedback and return to the ADV mixer. A running scene chain continues. |

**Fn + =** and **Fn + -** adjust master volume by five points by default. The browser simulator uses **Alt** for **Fn**. Save the mix to recall bindings in a later session.

## Keyboard

| Key or command | Result |
| --- | --- |
| **Enter** | Submit the line. With an empty ADV prompt, open the library. Press again to return without loading a scene. |
| **G0** / **Esc** | Stop and rewind. Keep the configured tracks. |
| **Fn + =** / **Fn + -** | Raise or lower master volume by five points by default. Use **Alt** in Studio. |
| **1–8**, **M**, **P** | In [Orbit or Timeline](cardputer-library.md), select a channel before muting it with M. P toggles visual motion. |
| **Fn + Space** / **Alt + Space** | Toggle pause and play on Cardputer / browser where available. |
| **Tab** | Copy a help example or complete a unique prefix at the end of the command. Try `kick1 sound 9` for `909`, `groove1 set house rol` for `rolling` or `hit 3 12 vel` for `velocity`. A prefix like `tech` matches five patterns and stays unchanged. |
| **Backspace** | On the ADV, close a view or dismiss `help`, `mix`, `grooves` or `binds` when the prompt is empty. With text in the prompt, delete the previous character. |
| **Up** / **Down** | Browse the last eight commands. With an empty prompt on the ADV, page through the open list instead. On the ADV, use **Fn + ;** and **Fn + .**. |
| `help` or `--help` | Open the command guide. |

For manual step entry, generated grooves and other commands that use parentheses, see the [advanced and legacy guide](legacy-commands.md).
