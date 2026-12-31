# Roadmap

[0.9.0 software checks and historical results](qualification.md) · [Build and test](development.md) · [Commands](commands.md)

## Device validation

Preset playback and Orbit controls passed an initial check on the ADV with 0.7.2. The workloads and counter readings below still need a documented run.

Older builds missed deadlines on dense mixes. The first five checks require a physical Cardputer ADV or an external controller. Keep results separate from offline renders.

- [ ] **Speaker playback.** Check `genre A1`, `genre A2`, `genre B8`, `genre F6`, `study B5` and `study B6`. Compare one kick and `preset acid`. Run `audio reset` after each launch, then repeat in the console and Orbit. Listen for slowdowns and quiet tails. [Diagnostic procedure](development.md#diagnose-audio-on-cardputer-adv)
- [ ] **Sustained load.** Run eight sequencer channels, two six-voice drones, pitch analysis, edits and screen changes for an hour. Aim for worst service time below 8,707 µs per 256 frames, uninterrupted playback and zero late, empty, rejected and underrun events after priming. Record the mean, p99 bound, worst block, queue failures and minimum free heap. [Full workload](development.md#verify-audio-under-full-load-on-cardputer-adv)
- [ ] **Controls.** Switch between Library, Orbit and Timeline. Check **Fn + Space** while editing, both drone mutes, help shortcuts and hotkeys. Confirm `chain study A7 A8` advances during `clear` and stops after `preset empty`. Listen at the transition.
- [ ] **Storage and recovery.** Test M5Launcher OTA, direct flashing, recovery and low storage. Read a 0.4 mix before rewriting it. Verify all four slots across power cycles.
- [ ] **External MIDI.** Check hotplug, notes 36–99, CC7, CC74 and transport on a physical controller in Studio.
- [x] **Emulator startup on the RC.** Reproduced the second ROM boot, isolated the emulated keyboard ISR stack fault, and repeated fresh boots with and without concurrent host load. Keep the one-boot assertion enabled. This is not a physical boot result.

Record the firmware digest, Launcher version, output path, available storage and test duration with [the results](https://github.com/mdmarinato/littleseed/issues/new). Remove personal paths and identifiers from logs.

## Later work

Use hardware timings to decide whether synthesis and mixing need separate instrumented builds. Profile the full chain switch before considering a second scene buffer. Keep eight sequencer tracks and both drones available.

- **Ties across patterns.** RC3 covers opt-in native pad chords on borrowed layer downbeats. For wider coverage, define when a matching pitch and voice may retain phase and envelope across a boundary. Test chance, negative-shift hits, transpose and MIDI note-off parity. A longer gate is not a tie.
- **Persistent captures on the ADV.** RC3 proves a lossless WAV round trip on the host; the on-device mono take is still RAM-only. It does not fit in a v1/v2 mix slot as raw PCM. Keep flash I/O away from the renderer, bound space independently of mix slots and verify interruption recovery before accepting user audio.
- **Set and song storage.** Studio already includes arrange, project import/export and local slots. The ADV RC has four slots for factory-scene chains; RC3 adds a read-only preview. Editable recordings and arbitrary mix references remain separate work.
- **Stereo hardware.** Qualify actual routing and output using the board and an external audio device before promising stereo on the physical path. Do not infer it from Studio stereo exports.
- **Sound and reference material.** Protect current PCM while comparing drum transients and acid filter response with recordings. Keep [original rhythm exercises](references.md) independent of external protected recordings.
- **Windows UART0.** Use [ADV-emu 0.5.7](https://github.com/mdmarinato/adv-emu/blob/v0.5.7/docs/install.md#start-the-local-runner) and run the [PowerShell check](development.md) with `--console uart0` on Windows. Only the Linux run has been verified.

Before [LauncherHub submission](https://github.com/bmorcelli/Launcher/issues/485), publish the physical results, installation and recovery procedure and supported board revision.
