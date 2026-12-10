# Command guide

## Start playing

Press **Enter** at `> littleseed start`. Launch tracks with `track_id engine pattern`. The terminal supplies the `> ` prompt.

```text
kick1 808 techno4
kick2 sub techno4
bass1 303 techno4
drone1 additive cosmic1
drone2 additive cosmic2
```

Give each layer its own ID. Each sequenced instrument accepts IDs 1–8, with eight mixer channels shared across all sequenced tracks. Drones have two dedicated slots. Submit one command per line, or group up to eight sequencer actions with `;` on one line. For example, `kick1 808 techno4; kick2 sub techno4` launches both tracks together. Submit drone commands on their own lines.

## Tracks and transport

| Command | Result |
| --- | --- |
| `kick2 sub techno4` | Create Kick 2 or update its engine and pattern. |
| `kick2 level 35` | Set the level of Kick 2 to 35%. |
| `kick2 mute` / `kick2 unmute` | Silence or restore output while the pattern advances. Sequenced tracks also accept fades such as `kick2 mute 2s` (1–300 seconds). |
| `kick2 pause` / `kick2 play` | Hold or resume the track. |
| `kick2 stop` | Stop and rewind the track. Use `kick2 play` to start it again. |
| `kick2 del` | Delete the track and its settings, and free the channel. |
| `pause` / `play` / `stop` | Pause, resume, or rewind the session. Session stop keeps configured tracks. Session play respects individual track pause and stop states. |

Both drones support the same track controls from `level` through `del`. Use **G0** on the Cardputer ADV for session stop.

## Patterns and engines

| Track IDs | Engines | Patterns |
| --- | --- | --- |
| `kick1`–`kick8` | `808`, `sub` | `house1`–`house5`, `techno1`–`techno5` |
| `clap`, `snare`, `closed_hat`, `open_hat`, `shaker`, `percussion` + ID number | `808` | Same numbered house and techno patterns |
| `bass` + ID number | `303`, `808` | Same numbered house and techno patterns |
| `lead`, `pad` + ID number | `synth` | Same numbered house and techno patterns |
| `drone1`, `drone2` | `additive` | `cosmic1`–`cosmic5` |

Each sequenced instrument has its own part in each numbered pattern. Pattern variations and drone scenes are deterministic. Use `kit house2` to set the session pattern and `kick1 follow` to opt a track into that pattern. Launching an ID with an explicit pattern gives it its own pattern again. Launches and kit changes queue for the next bar during playback.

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
| `bind fn + vol up 3` | Set the volume-up shortcut. Use `bind fn + kick2 play` to bind a track action. |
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
