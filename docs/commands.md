# Command guide

| Area | Examples |
| --- | --- |
| Terminal | `littleseed start`, `--help`, `-h`, `clear`, `cls`, `stop()` |
| Transport and kits | `tempo(140)` (40–240 BPM), `kit(808)`, `kit(303)` |
| Drums | `kick(techno,808)`, `clap(steps=(5,13))`, `snare(garage)`, `closed_hat(house)`, `open_hat(house)`, `shaker(psytrance)`, `percussion(three_against_four)` |
| Pitched tracks | `bass(303,shifted)`, `lead(subculture_alt)`, `pad(subculture)`, `key(f#,minor)`, `transpose(-12)` |
| Groove and effects | `groove(house,variation=rolling,seed=42)`, `filter((kick,bass),cutoff=45)`, `fx(all,drive=20,tremolo=15)`, `kick.cutoff(10-40,20s)` |
| Mixer | `mixer(club)`, `master(level=85)`, `send((kick,bass),level=20)`, `send_master(level=65,delay=90,feedback=30)`, `sidechain(source=kick,targets=(bass),send=0)` |
| Performance | `mute(kick)`, `fade((kick,bass),to=40,seconds=4)`, `fade_out(kick,seconds=2)`, `fade_in(kick,seconds=2)`, `return(kick,seconds=2)` |
| Drone and analysis | `analyze()`, `drone(key=detected,seed=42,mood=cosmic)`, `drone_stop()`, `drone_mutate(amount=35)`, `drone_save(slot=0)`, `drone_load(slot=0)` |
| Hotkeys | `hotkey(fn+4,return(kick))`, `hotkey(fn+4,clear)` |

Press **Enter** at `> littleseed start`. **Up** and **Down** browse the last eight commands. When the command guide is open, those keys browse its categories instead. `clear` clears feedback during playback. On Cardputer, use **Shift + 9**, **Shift + 0** and **Shift + 7** for `(`, `)` and `&`.

Use lowercase commands and values, commas between arguments, and parentheses for both calls and lists. Whitespace around separators is optional. `kick(techno,sub)`, `kick(sub,techno)` and `kick(pattern=techno,sound=sub)` are equivalent. Use named arguments when you need extra settings. The fixed-order shortcut `kick.sub.techno` selects the same track, sound and pattern. The engine validates a whole `&&` chain before applying it. Commands start at beat 1. Pattern, kit and tempo edits during playback queue for the next bar. Enter `stop()` and `help()` on their own.

### Instrument, engine and pattern

| Part | Selects | Example |
| --- | --- | --- |
| Instrument | The track you are adding or editing | `kick`, `clap`, `bass`, `lead`, `pad` |
| Engine | How the track generates sound | `808` for drums or bass, `sub` for kick, `303` for bass |
| Pattern | When notes or hits play | `house`, `techno`, `shifted`, `groove` |

Use `instrument.engine.pattern` for a short command, or `kick(pattern=house,sound=808,level=75)` for a track with extra settings. Lead and pad have their own sounds and use the parenthesized form. `kit(303)` selects 303 bass and 808 drums as session defaults. `kick.303.house` returns an error because the 303 engine is a bass voice.

Direct presets reproduce the available tracks in their source patterns. For example, House has kick, clap and hats, while the Garage reference has kick, snare and closed hat. Use `pattern=groove` with a selected family to generate a part when a direct reference is incomplete. Patterns and seeded grooves are built into the application.

Manual patterns use one-based steps and a 16-step cycle by default. Use `cycle=1` through `cycle=64` to change the length. `steps=()` removes the layer and frees its channel. An explicit `sound=` overrides the kit. Bass, lead and pad accept `note=a1` or `notes=(a1,c2,e2)` with note names or MIDI values 0–127. `notes=()` restores pattern pitches.

`groove(house,variation=rolling,seed=42)` generates a shared arrangement for instruments set to `pattern=groove`. Families are `house`, `techno`, `garage`, `psytrance` and `subculture`. Variations are `straight`, `rolling` and `broken`. Manual layers can play alongside generated layers.

`key(f#,minor)` sets the tonic and a major or minor scale for generated bass, lead and pad. Explicit notes and the direct Subculture transcriptions keep their pitches under `key()`. Use `key(off)` to restore the original pattern pitches. `transpose()` sets an absolute offset of −24 to +24 semitones for pitched tracks, including explicit notes. Both apply at the next bar and persist across `stop()`. Drums retain their tuning.

### Effects and mixer

- Each instrument accepts `cutoff=`, `filter=`, `drive=` and `tremolo=`. Standalone `filter()` and `fx()` accept an instrument, a list or `all`. The filter supports `lowpass`, `highpass` and `off`. Cutoff, drive and tremolo range from 0 to 100. A sweep uses `from=`, `to=` and `seconds=` from 1 to 300. Standalone effects queue at the next beat. A chain with a bar-quantized edit queues at the next bar. The cutoff display follows the kick.
- The mixer assigns the lowest available channel from 1–8, or accepts an explicit `channel=`. `send` feeds the shared delay after the fader. `send_master` controls the wet return. Delay ranges from 1 to 150 ms and feedback from 0 to 85. `mixer(clean)` restores unity faders and zero sends. `mixer(club)` applies lower faders and a short echo.
- Sidechain uses the source envelope before its fader. In `sidechain()`, `send=0` makes a silent trigger and `send=100` keeps the full source signal. Attack ranges from 1 to 500 ms and release from 1 to 2000 ms. Use `amount=0` to clear the route.
- Mute and fade change performance gain separately from channel faders. `return` and `fade_in` restore the saved audible gain. Fades default to one second and accept 1–300 whole seconds. Existing delay tails and pre-fader sidechain keys can continue.

### Drones and pads

The drone plays alongside sequencer tracks through the master output. Use `drone_stop()` to fade only the drone or `stop()` to stop the entire session. Submit drone scene commands separately from sequencer chains. A scene can use `root=` in 28–220 Hz or a note from `a0` through `a3`, 1–6 voices, and `tuning=just`, `equal` or `drift`. Moods are `classic`, `dark`, `bright`, `sacred`, `cosmic`, `minimal`, `industrial` and `nature`. Scales are `open`, `suspended`, `minor`, `major`, `stack` and `dark`. The `air`, `drift`, `time`, `bloom`, `space`, `sub` and `volume` macros range from 0 to 100. The safe mode caps drone gain at 50%. `journey` spans 1–60 minutes and `evolve` runs from 0 to 600 seconds. Slots 0–9 last for the current session.

`analyze()` reads the internal bass, lead and pad before delay. `analyze(stop)` freezes the last result. `drone(key=detected)` starts analysis and waits for pitched material if drums are playing alone. A stable key starts a drone in the C2–B2 octave while the rhythm continues. A strong note without a stable scale uses open intervals. `stop()` cancels a pending transition. Detected drones default to equal temperament and mutate within the detected major or minor scale.

Up to 12 terminal pads last for the session. Use one alphanumeric key with modifiers, or two distinct alphanumeric keys. Supported labels are `fn`, `ctrl`, `Aa`, `alt` and `opt`. A chord pastes its command or chain for editing. **Ctrl + Fn** runs an assigned Fn pad immediately, with an explicit Ctrl + Fn assignment taking precedence. Desktop **Alt** acts as Fn in the simulator.
