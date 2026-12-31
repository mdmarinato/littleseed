# Advanced and legacy commands

These commands cover manual programming, synthesis and routing, and calls used by older scripts. For independent layers and session controls, see the [numbered track guide](commands.md). Bare instrument names in calls address the original slot for that instrument, which is also used by track ID 1. Run `stop()` on its own to clear tracks. Session `stop` keeps them configured.

## Command reference

| Area | Examples |
| --- | --- |
| Terminal | `littleseed --help`, `-h`, `cls`, `stop()` |
| Transport and kits | `tempo(140)` (40–240 BPM), `kit(808)`, `kit(303)` |
| Drums | `kick(sound=808,pattern=techno)`, `clap(steps=(5,13))`, `snare(pattern=garage)`, `closed_hat(pattern=house)`, `open_hat(pattern=house)`, `shaker(pattern=psytrance)`, `percussion(pattern=three_against_four)` |
| Pitched tracks | `bass(sound=303,pattern=shifted)`, `lead(pattern=subculture_alt)`, `pad(pattern=subculture)`, `key(f#,minor)`, `transpose(-12)` |
| Effects | `filter((kick,bass),cutoff=45)`, `fx(all,drive=20,tremolo=15)`, `kick.cutoff(10-40,20s)` |
| Mixer | `mixer(club)`, `master(level=85,clip=hard)`, `send((kick,bass),level=20)`, `send_master(level=65,delay=90,feedback=30)`, `sidechain(source=kick,targets=(bass),send=0)` |
| Performance | `mute(kick)`, `fade((kick,bass),to=40,seconds=4)`, `fade_out(kick,seconds=2)`, `fade_in(kick,seconds=2)`, `return(kick,seconds=2)` |
| Drone and analysis | `analyze()`, `drone(key=detected,seed=42,mood=cosmic)`, `drone_stop`, `drone_mutate(amount=35)`, `drone_save(slot=0)`, `drone_load(slot=0)` |
| Hotkeys | `hotkey(fn+4,return(kick))`, `hotkey(fn+4,clear)` |

Use lowercase commands and values. Separate call options with commas. Both `;` and `&&` can join numbered actions and legacy sequencer calls in one batch. The terminal validates the whole batch first. On Cardputer, use **Shift + 9**, **Shift + 0** and **Shift + 7** for `(`, `)` and `&`.

### Track options

| Option | Meaning | Available values |
| --- | --- | --- |
| `sound=` | How the track sounds | Kick supports `808` and `sub`. Bass supports `303` and `808`. Lead and pad use their own sounds. |
| `pattern=` | When the track plays | Built-in patterns include `default`, `house`, `techno` and `shifted`. Availability depends on the track. |

A kit sets default sounds across the session. `kit(303)` selects 303 bass and 808 drums. A track's explicit `sound=` takes precedence.

Direct presets reproduce the available tracks in their source patterns. For example, House has kick, clap and hats, while the Garage reference has kick, snare and closed hat. Use `pattern=groove` with a selected family to generate a part when a direct reference is incomplete. Patterns and seeded grooves are built into the application.

Manual patterns use one-based steps and a 16-step cycle by default. Use `cycle=1` through `cycle=64` to change the length. `steps=()` removes the layer and frees its channel. An explicit `sound=` overrides the kit. Bass, lead and pad accept `note=a1` or `notes=(a1,c2,e2)` with note names or MIDI values 0–127. `notes=()` restores pattern pitches.

`key(f#,minor)` sets the tonic and a major or minor scale for generated bass, lead and pad. Explicit notes and the direct legacy repeated-pitch exercises keep their pitches under `key()`. Use `key(off)` to restore the original pattern pitches. `transpose()` sets an absolute offset of −24 to +24 semitones for pitched tracks, including explicit notes. Both apply at the next bar and persist across `stop`. Drums retain their tuning.

### Effects and mixer

- Each instrument accepts `cutoff=`, `filter=`, `drive=` and `tremolo=`. Standalone `filter()` and `fx()` accept an instrument, a list or `all`. The filter supports `lowpass`, `highpass` and `off`. Cutoff, drive and tremolo range from 0 to 100. A sweep uses `from=`, `to=` and `seconds=` from 1 to 300. Standalone effects queue at the next beat. A chain with a bar-quantized edit queues at the next bar. The cutoff display follows the kick.
- The mixer assigns the lowest available channel from 1–8, or accepts an explicit `channel=`. `send` feeds the shared delay after the fader. `send_master` controls the wet return. Delay ranges from 1 to 150 ms and feedback from 0 to 85. `mixer(clean)` restores unity faders and zero sends. `mixer(club)` applies lower faders and a short echo.
- Sidechain uses the source envelope before its fader. In `sidechain()`, `send=0` makes a silent trigger and `send=100` keeps the full source signal. Attack ranges from 1 to 500 ms and release from 1 to 2000 ms. Use `amount=0` to clear the route.
- Mute and fade change performance gain separately from channel faders. `return` and `fade_in` restore the saved audible gain. Fades default to one second and accept 1–300 whole seconds. Existing delay tails and pre-fader sidechain keys can continue.

### Drones and pads

Legacy drone commands address the first drone. Both numbered drones expose the scene settings and have separate save slots. [Numbered drone controls](commands.md#drone-scenes)

The drone plays alongside sequencer tracks through the master output. Use `drone_stop` to fade only the drone or `stop` to stop the entire session. Submit drone scene commands separately from sequencer chains. A scene can use a whole-number `root=` in 28–220 Hz or a note from `a0` (27.5 Hz) through `a3`, 1–6 voices, and `tuning=just`, `equal` or `drift`. The default tuning is `just`, or `equal` with `key=detected`. Moods are `classic`, `dark`, `bright`, `sacred`, `cosmic`, `minimal`, `industrial` and `nature`. Scales are `open`, `suspended`, `minor`, `major`, `stack` and `dark`. The `air`, `drift`, `time`, `bloom`, `space`, `sub` and `volume` macros range from 0 to 100. Safe mode caps scene gain at 50% and leaves lower values at their normal gain. `journey` spans 1–60 minutes and `evolve` runs from 0 to 600 seconds. Slots 0–9 last for the current session.

`analyze()` reads the internal bass, lead and pad before delay. `analyze(stop)` freezes the last result. `drone(key=detected)` starts analysis and waits for pitched material if drums are playing alone. A stable key starts a drone in the C2–B2 octave while the rhythm continues. A strong note without a stable scale uses open intervals. `stop` cancels a pending transition. Detected drones default to equal temperament and mutate within the detected major or minor scale.

Up to 12 terminal pads last for the session. Use one alphanumeric key with modifiers, or two distinct alphanumeric keys. Supported labels are `fn`, `ctrl`, `Aa`, `alt` and `opt`. A chord pastes its command or chain for editing. **Ctrl + Fn** runs an assigned Fn pad immediately, with an explicit Ctrl + Fn assignment taking precedence. Desktop **Alt** acts as Fn in the simulator.

### Generated patterns

`groove(family=house,variation=rolling,seed=42)` generates a shared arrangement for instruments set to `pattern=groove`. Families are `house`, `techno`, `garage`, `psytrance` and `subculture`. Variations are `straight`, `rolling` and `broken`. Manual layers can play alongside generated layers.

The legacy `groove(...)` call edits `groove1`, and `pattern=groove` attaches the original slot for that instrument to `groove1`. Both forms can share the same recipe with numbered tracks. [Numbered groove commands](commands.md#numbered-grooves)

Built-in patterns such as `house` are fixed. With a generated pattern, reuse the family, variation and seed to reproduce the rhythm. Changing the seed can leave a part unchanged. For example, `straight` and `rolling` use the base kick rhythm with any seed, and `broken` changes its hits. The generated bass avoids the recipe's kick steps. A manually selected kick or a kick on a fixed pattern can still overlap the bass.
