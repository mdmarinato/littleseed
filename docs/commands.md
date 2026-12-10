# Command guide

This guide covers the v0.3.0 preview, including numbered groove recipes and custom scenes on both drone slots. [v0.2.0 command guide](https://github.com/mdmarinato/littleseed/blob/v0.2.0/docs/commands.md)

## Start playing

Press **Enter** at `> littleseed start`. Launch tracks with `track_id engine pattern`. The terminal supplies the `> ` prompt.

```text
kick1 808 techno4
kick2 sub techno4
bass1 303 techno4
drone1 additive cosmic1
drone2 additive cosmic2
```

Give each layer its own ID. Each sequenced instrument accepts IDs 1–8, with eight mixer channels shared across all sequenced tracks. Drones have two dedicated slots. Use `;` to group sequencer actions, as in `kick1 808 techno4; kick2 sub techno4`. Both `;` and `&&` work for numbered and legacy sequencer actions, including a mix of the two. Submit drone commands on their own lines.

The queue holds eight actions, including those already pending. If a batch exceeds the space left, the terminal rejects the whole batch with `Queue full. Try after the next bar`. Previously queued actions stay in place.

## Tracks and transport

| Command | Result |
| --- | --- |
| `kick2 sub techno4` | Create Kick 2 or update its engine and pattern. |
| `kick2 level 35` | Set the level of Kick 2 to 35%. |
| `kick2 mute` / `kick2 unmute` | Silence or restore output while the pattern advances. Sequenced tracks also accept fades such as `kick2 mute 2s` (1–300 seconds). |
| `kick2 pause` / `kick2 play` | Hold or resume the track. |
| `kick2 stop` | Stop and rewind the track. Use `kick2 play` to start it again. |
| `kick2 del` | Delete the track and its settings, and free the channel. |
| `pause` / `play` / `stop` | Pause, resume, or rewind the session. `stop` keeps configured tracks. **`stop()` (with parentheses) clears the tracks.** Session play respects individual track pause and stop states. |

Both drones support the same track controls from `level` through `del`. Use **G0** on the Cardputer ADV for session stop.

## Patterns and engines

| Track IDs | Engines | Patterns |
| --- | --- | --- |
| `kick1`–`kick8` | `808`, `sub` | `house1`–`house5`, `techno1`–`techno5` |
| `clap`, `snare`, `closed_hat`, `open_hat`, `shaker`, `percussion` + ID number | `808` | Same numbered house and techno patterns |
| `bass` + ID number | `303`, `808` | Same numbered house and techno patterns |
| `lead`, `pad` + ID number | `sine`, `triangle`, `pulse` | Same numbered house and techno patterns |
| `drone1`, `drone2` | `additive` | Eight moods and five numbered cosmic scenes |

Each sequenced instrument has its own part in each numbered pattern. Pattern variations and drone scenes are deterministic. Use `kit house2` to set the session pattern and `kick1 follow` to opt a track into that pattern. Launching an ID with an explicit pattern gives it its own pattern again. Launches and kit changes queue for the next bar during playback.

The numbered `kit house2` selects a sequence. For legacy calls, `kit(303)` selects default sounds. The fixed bank intentionally retains overlapping layers. Clap and snare share a rhythm, house uses identical steps for both hats, and techno's open hat steps are a subset of its closed hat steps. Each voice plays its own envelope on shared steps. Print the exact one-based steps with `python3 tools/generate-patterns.py --markdown`.

Lead plays melody and pad plays chords. Try `lead1 pulse techno4` for a rounded square wave with a fixed 50% duty cycle, and `pad1 triangle techno4` for a softer harmonic sound. `synth` is an alias for `sine`. The drum `808` sounds and the bass `303` and `808` sounds are circuit-inspired models. [Sound and calibration](references.md#sound-and-calibration)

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

A new drone stays silent while it waits for pitch. On the ADV, use `clear` to leave the paged `mix` view and check for `drone2 Playing` in the main mixer. In the browser, the drone's status and scene details appear below the prompt once it starts.

## Mixer and hotkeys

| Command | Result |
| --- | --- |
| `mix` / `tracks` | Inspect sequencer IDs, engines, patterns and levels. Use the help navigation on the ADV to browse the channels. |
| `tempo 140` | Set a tempo between 40 and 240 BPM. |
| `vol 80` | Set the master level to 80%. For relative changes, use `vol up 3` or `vol down 5`. |
| `clip hard` / `clip soft` | Select hard or soft clipping on the master output. |
| `kick1 send 20` | Set the sequencer track's send to the shared delay, from 0 to 100. |
| `kick1 cutoff 45` | Adjust the track's cutoff, from 0 to 100. |
| `kick1 drive 20` / `kick1 tremolo 15` | Adjust the track's drive or tremolo, from 0 to 100. |
| `binds` | List the current shortcuts. |
| `bind fn + vol up 3` | Set the volume-up shortcut. The `+` selects the `=` key. Use `bind fn + kick2 play` to bind a track action. |
| `bind fn - none` | Remove the volume-down shortcut. |
| `clear` | Clear command feedback and return to the ADV mixer. |

**Fn + =** and **Fn + -** adjust master volume by five points by default. The browser simulator uses **Alt** for **Fn**. Binding changes last for the current session.

## Keyboard

| Key or command | Result |
| --- | --- |
| **Enter** | Submit a command. |
| **Tab** | Complete a unique prefix. |
| **Up** / **Down** | Browse the last eight commands, or move through open help pages. On the ADV, use **Fn + ;** and **Fn + .**. |
| `help` or `--help` | Open the command guide. |

For manual step entry, generated grooves and other commands that use parentheses, see the [advanced and legacy guide](legacy-commands.md).
