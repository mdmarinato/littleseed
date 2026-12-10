# Command guide

## Start playing

Type one command per line. The terminal supplies the `>` prompt.

| Command | What it does |
| --- | --- |
| `kick1 808 techno4` | Create and launch Kick 1. Repeat with a new engine or pattern to update the same track. |
| `kick2 sub techno4` | Add a second kick on a separate channel. |
| `kick2 level 35` | Adjust only Kick 2. |
| `kick2 mute` / `kick2 unmute` | Silence or restore its output while its pattern advances. Add `2s` for a two-second fade. |
| `kick2 pause` / `kick2 play` | Hold or resume the track's step position on the session clock. |
| `kick2 stop` | Park the track at step one. Use `kick2 play` to start it again. |
| `kick2 del` | Delete its session settings and free the channel. Recreating the ID starts with defaults. |
| `drone1 additive cosmic1` | Launch a drone. Use `drone2 additive cosmic2` to add an independent layer. Both support level, mute, unmute, pause, stop, play and del. |
| `pause` / `play` / `stop` | Control the session. Session play preserves individual pause and stop states. |

Use the full track ID, including its number. The mixer has eight sequencer channels, and two separate drone slots, `drone1` and `drone2`. Changes made during playback can be queued. Use `;` to submit sequencer commands as a group, for example `kick1 808 techno4; kick2 sub techno4`. Submit drone commands separately. Old parenthesized and dotted calls remain available for existing scripts. The legacy `stop()` clears tracks.

### Patterns and engines

`house1` through `house5` and `techno1` through `techno5` contain fixed parts for each sequenced instrument. `cosmic1` through `cosmic5` are separate deterministic scenes for the additive drone.

| Tracks | Engines |
| --- | --- |
| Kick | `808`, `sub` |
| Clap, snare, closed hat, open hat, shaker, percussion | `808` |
| Bass | `303`, `808` |
| Lead, pad | `synth` |
| Drone | `additive` |

`kit house2` chooses a numbered pattern for tracks explicitly set to follow the kit with `kick1 follow`. Creating or editing a track with an explicit pattern gives that track its own pattern.

### Mixer and hotkeys

- `mix` shows each configured sequencer track, its engine, pattern and level. Use `kick1 level 70` to change one track and `tempo 140` to set BPM. On the ADV, use the same navigation as help to see the other channels and `clear` to return to the mixer.
- `vol 80` sets the master level. Use `vol up 3` or `vol down 5` for relative changes, and choose `clip hard` or `clip soft`.
- **Fn + =** and **Fn + -** raise or lower master volume by five points. The simulator uses **Alt** in place of **Fn**.
- `binds` lists the current bindings. Use `bind fn + vol up 3` to rebind volume up and `bind fn - none` to remove volume down. Bind a track action with `bind fn + kick2 play`. Changes last for the current session.

## Command reference

| Area | Examples |
| --- | --- |
| Terminal | `littleseed start`, `--help`, `-h`, `clear`, `cls`, `stop` |
| Transport and kits | `tempo(140)` (40–240 BPM), `kit(808)`, `kit(303)` |
| Drums | `kick(sound=808,pattern=techno)`, `clap(steps=(5,13))`, `snare(pattern=garage)`, `closed_hat(pattern=house)`, `open_hat(pattern=house)`, `shaker(pattern=psytrance)`, `percussion(pattern=three_against_four)` |
| Pitched tracks | `bass(sound=303,pattern=shifted)`, `lead(pattern=subculture_alt)`, `pad(pattern=subculture)`, `key(f#,minor)`, `transpose(-12)` |
| Effects | `filter((kick,bass),cutoff=45)`, `fx(all,drive=20,tremolo=15)`, `kick.cutoff(10-40,20s)` |
| Mixer | `mixer(club)`, `master(level=85,clip=hard)`, `send((kick,bass),level=20)`, `send_master(level=65,delay=90,feedback=30)`, `sidechain(source=kick,targets=(bass),send=0)` |
| Performance | `mute(kick)`, `fade((kick,bass),to=40,seconds=4)`, `fade_out(kick,seconds=2)`, `fade_in(kick,seconds=2)`, `return(kick,seconds=2)` |
| Drone and analysis | `analyze()`, `drone(key=detected,seed=42,mood=cosmic)`, `drone_stop`, `drone_mutate(amount=35)`, `drone_save(slot=0)`, `drone_load(slot=0)` |
| Hotkeys | `hotkey(fn+4,return(kick))`, `hotkey(fn+4,clear)` |

Press **Enter** at `> littleseed start`. **Tab** completes a unique prefix in the current input. **Up** and **Down** browse the last eight commands. When the command guide is open, those keys browse its categories instead. `clear` clears feedback during playback. On Cardputer, use **Shift + 9**, **Shift + 0** and **Shift + 7** for `(`, `)` and `&`.

Use lowercase commands and values. Put options inside parentheses and separate them with commas. Use `kick1 808 techno4; clap1 808 techno4` to launch both tracks in one line. The terminal validates the whole chain before applying it. Enter `stop` and `help` on their own.

### Track options

| Option | Meaning | Available values |
| --- | --- | --- |
| `sound=` | How the track sounds | Kick supports `808` and `sub`. Bass supports `303` and `808`. Lead and pad use their own sounds. |
| `pattern=` | When the track plays | Built-in patterns include `default`, `house`, `techno` and `shifted`. Availability depends on the track. |

A kit sets default sounds across the session. `kit(303)` selects 303 bass and 808 drums. A track's explicit `sound=` takes precedence.

Direct presets reproduce the available tracks in their source patterns. For example, House has kick, clap and hats, while the Garage reference has kick, snare and closed hat. Use `pattern=groove` with a selected family to generate a part when a direct reference is incomplete. Patterns and seeded grooves are built into the application.

Manual patterns use one-based steps and a 16-step cycle by default. Use `cycle=1` through `cycle=64` to change the length. `steps=()` removes the layer and frees its channel. An explicit `sound=` overrides the kit. Bass, lead and pad accept `note=a1` or `notes=(a1,c2,e2)` with note names or MIDI values 0–127. `notes=()` restores pattern pitches.

`key(f#,minor)` sets the tonic and a major or minor scale for generated bass, lead and pad. Explicit notes and the direct Subculture transcriptions keep their pitches under `key()`. Use `key(off)` to restore the original pattern pitches. `transpose()` sets an absolute offset of −24 to +24 semitones for pitched tracks, including explicit notes. Both apply at the next bar and persist across `stop`. Drums retain their tuning.

### Effects and mixer

- Each instrument accepts `cutoff=`, `filter=`, `drive=` and `tremolo=`. Standalone `filter()` and `fx()` accept an instrument, a list or `all`. The filter supports `lowpass`, `highpass` and `off`. Cutoff, drive and tremolo range from 0 to 100. A sweep uses `from=`, `to=` and `seconds=` from 1 to 300. Standalone effects queue at the next beat. A chain with a bar-quantized edit queues at the next bar. The cutoff display follows the kick.
- The mixer assigns the lowest available channel from 1–8, or accepts an explicit `channel=`. `send` feeds the shared delay after the fader. `send_master` controls the wet return. Delay ranges from 1 to 150 ms and feedback from 0 to 85. `mixer(clean)` restores unity faders and zero sends. `mixer(club)` applies lower faders and a short echo.
- Sidechain uses the source envelope before its fader. In `sidechain()`, `send=0` makes a silent trigger and `send=100` keeps the full source signal. Attack ranges from 1 to 500 ms and release from 1 to 2000 ms. Use `amount=0` to clear the route.
- Mute and fade change performance gain separately from channel faders. `return` and `fade_in` restore the saved audible gain. Fades default to one second and accept 1–300 whole seconds. Existing delay tails and pre-fader sidechain keys can continue.

### Drones and pads

The drone plays alongside sequencer tracks through the master output. Use `drone_stop` to fade only the drone or `stop` to stop the entire session. Submit drone scene commands separately from sequencer chains. A scene can use `root=` in 28–220 Hz or a note from `a0` through `a3`, 1–6 voices, and `tuning=just`, `equal` or `drift`. Moods are `classic`, `dark`, `bright`, `sacred`, `cosmic`, `minimal`, `industrial` and `nature`. Scales are `open`, `suspended`, `minor`, `major`, `stack` and `dark`. The `air`, `drift`, `time`, `bloom`, `space`, `sub` and `volume` macros range from 0 to 100. The safe mode caps drone gain at 50%. `journey` spans 1–60 minutes and `evolve` runs from 0 to 600 seconds. Slots 0–9 last for the current session.

`analyze()` reads the internal bass, lead and pad before delay. `analyze(stop)` freezes the last result. `drone(key=detected)` starts analysis and waits for pitched material if drums are playing alone. A stable key starts a drone in the C2–B2 octave while the rhythm continues. A strong note without a stable scale uses open intervals. `stop` cancels a pending transition. Detected drones default to equal temperament and mutate within the detected major or minor scale.

Up to 12 terminal pads last for the session. Use one alphanumeric key with modifiers, or two distinct alphanumeric keys. Supported labels are `fn`, `ctrl`, `Aa`, `alt` and `opt`. A chord pastes its command or chain for editing. **Ctrl + Fn** runs an assigned Fn pad immediately, with an explicit Ctrl + Fn assignment taking precedence. Desktop **Alt** acts as Fn in the simulator.

### Generated patterns

`groove(family=house,variation=rolling,seed=42)` generates a shared arrangement for instruments set to `pattern=groove`. Families are `house`, `techno`, `garage`, `psytrance` and `subculture`. Variations are `straight`, `rolling` and `broken`. Manual layers can play alongside generated layers.

Built-in patterns such as `house` are fixed. With a generated pattern, reuse the family, variation and seed to reproduce the rhythm.
