# Terminal commands

Commands are lowercase. Spaces around punctuation are optional.

| Command | Effect |
| --- | --- |
| `kick(techno,130,sub)` | Plays one kick per beat in 4/4. Set a whole-number tempo from 40 to 240 BPM. The first version offers the `techno` pattern and `sub` timbre. |
| `kick.cutoff(10-40,20s)` | Sweeps the kick's low-pass filter from 10 to 40. Cutoff uses a 0–100 scale, where higher values let more high frequencies through. Duration accepts 1–300 whole seconds. The `s` is optional. |
| `stop()` | Stops playback and cancels pending commands and the active sweep. The current cutoff is retained. |
| `help()` | Shows the kick, cutoff, stop, and chaining syntax. |

The first kick starts immediately on beat 1. During playback, kick changes and filter sweeps start on the next beat. A second `kick(...)` changes the same track and keeps its position within the bar. Join musical commands with `&&` to validate the whole line and schedule its changes for the same beat. A filter sweep needs an active kick or a kick command on the same line. `stop()` and `help()` work on their own.

| Action | Cardputer ADV | Simulator |
| --- | --- | --- |
| Submit | Enter | Enter or Run |
| Recall the last line | Fn + ; | Up arrow, or Fn then ; on the virtual keys |
| Move the cursor | Fn + , or Fn + / | Left and Right arrows |
| Type `(`, `)`, or `&` | Shift + 9, 0, or 7 | Type normally, or tap virtual Shift before each key |
| Stop | G0 or `stop()` | Escape, virtual G0, or `stop()` |
