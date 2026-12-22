# Live performance controls

[Command reference](commands.md) · [Legacy syntax](legacy-commands.md) · [Library, Orbit and Timeline](cardputer-library.md) · [On-device profiling](development.md#verify-audio-under-full-load-on-cardputer-adv)

## Read the timing from the command

Use one numbered target for a live gesture: `kick1 level 35`, `bass1 cutoff 52`, `drone2 mute`. Use one line per movement. Group structural moves with `;` to submit an atomic batch. Numbered track IDs are not mixer channel numbers: `bass1` is the first bass; `patch 4 ...` refers to mixer channel 4. Use `mix` to confirm the channel before editing it.

| Command family | When it applies | Performance rule |
| --- | --- | --- |
| `play`, `pause`, `stop` | On command; Fn+Space toggles pause/play, G0 stops on the ADV. | Pause holds the groove. Stop rewinds and keeps tracks. Legacy `stop()` clears tracks; do not use as a mute. |
| Numbered `level`, `send`, `cutoff`, `drive`, `tremolo` | A single command changes the current track without waiting for the arrangement queue. | 0–100. Level, Send and Cutoff also take `up N` / `down N`, where N is 1–100 points, clamped at the endpoints. The value may update before the effect is audible: a silent track, existing envelope or step lock still matters. |
| `undo` | Restore one immediate numbered step, level, send or cutoff edit without rewinding. | Read-only commands and invalid input keep the undo available. Stop, session replacement, other accepted numbered edits and applied queued changes end it. It cannot restart an interrupted sweep or undo a batch. |
| Numbered `mute`, `unmute`, `solo`, `unsolo` | Single live commands; optional mute fades take 1–300 s. | Mute does not stop rhythm. Solo combines tracks but does not cancel mutes. |
| Numbered `pause`, `play`, `stop` | Current track, separately from master transport. | Hold, resume or rewind one part. Do not substitute `del`: it frees a channel and removes settings. |
| Numbered `sound`, `tune`, `attack`, `decay`, `tone`, `resonance`, `accent`, `slide` | Control changes now; listen for the next hit or the corresponding synth event. | Load an engine without relaunching an existing pattern. Tune centers at 50. Accent and slide require a voice or step that uses them. |
| `vol`, `clip`, `master(...)`, `send_master(...)` | Single commands apply immediately; a batch follows batch timing. | Absolute volume and `vol up/down` remain separate from layer levels. The shared delay distinguishes send, return, delay time and feedback. |
| Numbered launch, `follow`, `kit`, `grooveN set/del`, `tempo`, `chords`, `key(...)`, `transpose(...)` | Next bar while playing. | Prepare the arrangement while the current one plays. A group is rejected as a whole if it does not fit. Groove deletion freezes its linked steps rather than erasing them. |
| Numbered `step` and `del` | A single step edits now even if the beat queue is full of filter sweeps. It follows pending bar changes and legacy beat changes that replace the pattern. Delete is queued while running. | Steps start at 1. A step toggle detaches that track from the generated recipe. Delete only if you mean to free the channel. |
| `patch`, `bus`, `hit`, `lock` | Edit a channel or parameter now; hit and lock affect step events. | `patch` changes timbre, `hit` changes note/velocity/gate/chance/shift and `lock` overrides a parameter on one step. `bus swing` changes timing; verb/chorus/flanger/distort/limit change the shared processing. |
| ADV-only `rhythm`, `map`, `answer`, `sample capture/builtin` | Work on the session's channel map, steps or transient sample. | `rhythm` sets hits and cycle; `map` assigns values across hits; `answer` copies/rotates; sample capture requires playing audio. These are not a file import path. |
| Legacy `filter/fx`, `mute/fade/return`, `mixer/send/sidechain`, dot-call sweeps | Shared beat/bar queue, except dedicated immediate master controls. A pending bar change can delay these controls. | Use numbered single gestures on stage. Keep older quantities, timing and spellings compatible rather than silently changing mixes. |
| `drone1/2 additive`, `mutate`, `level`, track transport, `save/load 0–9`; `analyze [stop]` | Two independent scenes. `key detected` can defer a new scene while the previous one keeps playing. | Scene `volume` is internal gain; `level` is the mixer fader. `analyze stop` cancels waiting, not the current scene. Drone slots are session-only. |
| `preset`, `genre`, `study`, `cross`, `chain`, `preset empty` | Explicit mix replacement or chain preparation. | Save first. These are starting points or structured changes, not momentary gestures. |
| `save/load 1–4`, `bind/binds`, `hotkey/hotkeys` | Storage, recall and gesture setup, not DSP controls. | Load validates first; a valid load requires Play again. Bind typical moves and save a slot to retain the binding. NVS and browser storage are independent. |
| `mix/tracks`, `grooves`, `orbit`, `timeline`, `bank`, `help`, `audio [reset]`, `clear` | Inspection or UI navigation. | Backspace returns from views; `clear` leaves the music and chain running. Native audio counters do not reset transport. |

## A short live pass

Start with `preset acid`. Over the groove, enter `kick1 level 65`, `bass1 cutoff 42`, `bass1 send 22`, then `drone1 additive cosmic1` and `drone1 level 25`. Queue `tempo 140; chords am f c g`, then move `bass1 cutoff up 5` while the change waits. For repeatable keyboard moves, bind `bind fn 4 bass1 cutoff up 5` and `bind fn 5 bass1 cutoff down 5` as a pair. Fn+4/5 fills the prompt; Fn+Ctrl+4/5 executes directly. The same commands also work at the prompt. Pause only the bass with `bass1 pause`; return with `bass1 play`. Use `mix` and Backspace to check routing without breaking playback.

## Record and loop a live mix gesture

1. Start a mix with the target already playing. Enter `gesture bass1 rec 1` to arm one bar; any length from one to four bars works. Recording starts on the next bar and replaces the previous take.
2. During that bar, move `bass1 level`, `bass1 send`, or `bass1 cutoff` with their normal absolute or relative commands. The controls respond live. The take stores the resulting values on the shared sixteenth-note grid; the last accepted edit for each control on a step wins. A silent recording with no moves is discarded.
3. After the capture ends, use `gesture bass1 play` to loop from the next bar. Move a recorded control manually to take it back; the other recorded controls keep looping. Issue `gesture bass1 play` again to restart and hand all recorded controls back at the next bar. `gesture bass1` reports its status.
4. Use `gesture bass1 off` to stop automation and hold the current control settings, or `gesture bass1 clear` to erase it. Master Pause freezes phase; Stop rewinds the song and turns automation off. The clock follows tempo changes without shifting the recorded steps.

One numbered track can have a take at a time. Recording is session-only: normal saves retain the current control values and bindings, not the take. Deleting the track or replacing the mix clears it. Grouped commands, master volume, step locks and legacy filter sweeps are not recorded.

Undo while recording writes the restored setting at the current step. Undoing a manual override while a take plays restores the value, but leaves that control in your hands until you re-arm playback.

## Software measurements

Run `make benchmark-live` to time 300,000 single fader commands on an existing kick while six tempo changes wait. For a baseline, copy `tools/benchmark-live-command.cpp` to the equivalent `tools/` directory of a separate `8658abb` checkout and compile it with C++17, `-O2` and the five shared engine sources from its Makefile. On one pinned x86-64 host CPU, six alternating runs per revision gave median **0.659 → 0.265 µs per command** (about **60% less command CPU time**). All commands were accepted in this benchmark. The full-queue case is a separate regression test.

Six alternating [scene benchmark](development.md#native-library) rounds matched frame counts and mono PCM fingerprints for all 104 scenes against the same base. Render medians were 2.5936 s and 2.7552 s. This does **not** establish a rendering speedup or the ESP32-S3 speaker margin; only the command path showed a measured host gain.

The step-path follow-up uses `make build/benchmark-live && ./build/benchmark-live --steps`. It toggles the same step 300,000 times with six beat-queued sweeps and checks that all edits were accepted. In six paired runs on one pinned x86-64 CPU, median command CPU time fell from 1.012 µs at `e1d5195` to 0.367 µs (64% lower). This measures command admission, not rendered audio or the speaker deadline.

In the consolidated RC with undo and gesture tracking installed, a separate six-round repeat against `e1d5195` gave step median **0.829 → 0.323 µs** and fader median **0.251 → 0.335 µs**. The active-control path does more bookkeeping now; do not generalize the step improvement to every control. These are host CPU times, not end-to-end latency or an estimate of the hardware margin.

## Next optimization gate

1. Measure frozen baselines on both speaker and headphones. Record `audio reset`, service max and p99, command/render/snapshot time, minimum internal heap and rejected/empty/underrun counts. Inspect a dense mix and an ordinary Acid Bloom groove before deciding what to optimize.
2. Obey the live/structure split: measure command admission separately from onset and digital audio continuity. Test a full arrangement queue, rapid repeated fader input, transitions, a paused track and an invalid slot. Keep staging and storage atomic; do not parse, write flash or move network traffic into the PCM render loop merely to simplify the UI.
3. Standardize help and feedback before introducing aliases: preferred text should distinguish an applied setting from the next trigger, the next bar, or a deferred pitch. Keep legacy parsers available. Prioritize a clearer channel address in the mixer and deterministic fast feedback over adding a new syntax dialect.
4. Test one proposed change at a time and compare all scene PCM fingerprints when the change is not intended to alter sound. The physical deadline and heap headroom are acceptance criteria, not numbers that host benchmarks, an emulator or a linked memory report can certify. Leave storage formats, released images, network and MIDI behavior unchanged unless a dedicated test demonstrates a need.
