# Little Seed · 0.8.2-rc3 checkpoint

**Private development candidate.** The released 0.7.2 app and consolidated 0.8.2-rc draft were left intact. RC3 is isolated on `work/littleseed-dot-rc3`, starting from `a9571194724dbf218ced3031b3470e6473094ac5`. Do not auto-promote, flash or change published assets.

## Advances

| Surface | RC3 increment |
| --- | --- |
| Cardputer console | `pad1 tie on` carries a still-held, identical pad chord across a borrowed layer rhythm's first downbeat. Different chords, gaps, existing locks and a shifted onset retain the normal attack. No change to defaults, saved mixes, whole-song chains or MIDI. |
| Song slots | `song show 1` previews the validated factory-scene recipe without starting/stopping transport or writing to NVS. Backspace closes it; `song play 1` remains explicit. |
| Capture on host | `make build/capture-wav` creates a canonical 22,050 Hz PCM16 mono WAV from the native sampler. The round-trip preserves all 8,192 samples. Invalid reads leave the existing take unchanged. The CLI never overwrites an existing file. There is no device SD I/O yet. |
| Emulator tooling | `--console uart0` runs the serial path without native LCD/QMP; default remains both console paths. [Development procedure](docs/development.md#test-with-adv-emu) includes a Windows command. Windows itself is not qualified here. |

## Fingerprint and host evidence

ESP32-S3 application: **969,744 bytes**. SHA-256: `e622dc4cb39c4476f7fee054be52cfecb841090ba1b6f2ae87fd89ad909a2866`. Firmware code commit `085f4f38479bb5d4d8378f25ebde42f067d3263c`; subsequent changes only add tests/docs. Pinned build: Arduino CLI 1.4.1, ESP32 core 3.3.10 and the same board libraries as the consolidated RC. Link size: 969,591 bytes of program storage and 164,404 bytes static RAM. The remaining 163,276 bytes are linker budget, not observed heap.

`make check` passed in native C++, WebAssembly and Chromium. A direct Player regression verified the borrowed pad downbeat, no retrigger when tied, and normal attacks for gaps, changed chords, disabled tie and locks. All 104 untouched factory scenes matched the previous candidate's frame counts and PCM hashes. The host WAV CLI independently round-tripped a non-silent capture and rejected truncated input and overwrites.

## Exact build qualification

- ADV-emu 0.5.6: native USB Serial/JTAG and the independent UART0 invocation passed, including command feedback for pad ties, borrowed rhythms, gestures, voicing and undo. Captured the final splash and verified the native song preview layout.
- Native emulated NVS: valid and empty song previews left flash unchanged, did not start stopped audio, and did not interrupt a playing song. All four mix slots and both saved song recipes produced identical opening PCM after a cold emulator restart.
- Cold USB boots on Linux: 10/10 with no injected load and 10/10 with one worker on the same core, one ROM banner each and zero guest assertions. Check window: four seconds after bridge detection.
- Offline stress: 79,380,000 frames from eight pads and two six-voice drones, peak 0.32581 and no full-scale samples. The physical speaker deadline and heap remain unmeasured.

## Remaining gates

1. Back up the real Cardputer and validate the packaged RC3 following the [development checks](docs/development.md#verify-audio-under-full-load-on-cardputer-adv). Record actual sound interruptions, queue counters, minimum heap, safe restart, four mix slots and external MIDI separately. Native emulation and offline rendering are not physical results.
2. Prototype SD capture import/export only after confirming board SPI wiring and the mount path on the actual hardware. Keep file I/O on the UI side, PCM ownership on the audio side, and leave the mix slot format alone. Test absent/full/removed media and interruption recovery before enabling the user command.
3. Arbitrary saved-mix chains need validated immutable references, a bounded preflight buffer and an exact transition proof; do not move NVS reads into the render loop. Extend pad ties to wider pattern transitions and MIDI only after resolving onset/note-off semantics.
4. Keep stereo routing, Windows UART0, reference transcriptions and LauncherHub as separate qualification work. No release, tag, merge or flash without a separate instruction.

## Prior checkpoint

The following records the original and consolidated 0.8.2-rc builds. Do not use their digests to identify RC3.

## Previous 0.8.2-rc checkpoint

**Development candidate only. Do not promote yet.** Public stable remains [0.7.2](downloads/v0.7.2/README.md). This branch starts from `8658abb6b3213d8c9287ad33dac93568e2d2f007` on `main`. Changes belong on `work/littleseed-dot`, via a draft PR only. No merge, tag, release, flash or change to public binaries and checksums is authorized by this checkpoint.

## What to try

1. Start `preset acid`, then queue `tempo 140; chords am f c g`. While it waits, type `kick1 level down 5`, `bass1 send up 10` and `bass1 cutoff down 5`. Those controls change the current track; tempo and chords enter together at the bar.
2. Bind `bind fn 4 bass1 cutoff up 5` and `bind fn 5 bass1 cutoff down 5`. Fn+4/5 prepares the command; add Ctrl to execute it without Enter. Use `mix` to see the current channel and turn.
3. For the startup layout, let the sprout play once and interrupt it with Enter on the second start. The animation is still 960 ms, with **it's just a little seed.** followed by **by mdmarinato**.

## What changed and what stayed put

- A full arrangement queue no longer blocks single live controls of an existing numbered track. A step addressed to the next pattern is not silently applied or lost on the old cycle. Multi-action batches retain all-or-nothing admission; legacy timing and numeric syntax remain.
- Level, Send and Cutoff accept clamped relative moves and Tab completion. [Live timing map](docs/live-performance.md) separates instantaneous values, next triggers, steps, bars, deferred key detection and destructive replacements.
- Host and browser reject damaged sessions without interrupting the current groove; the host compares sample-for-sample through a pending chord change. Storage/NVS format, connection behavior, sample rate, audio buffers and preset PCM were not changed. Only the deliberate live edits alter how a performance responds.

## Evidence and limits

The table records the original 0.8.2-rc package at commit `e1d5195`; that image uses the previous subtitle. Do not use its checksum to identify a build from this newer source checkpoint.

| Environment | Result |
| --- | --- |
| Host | `make setup`, `make test`, `make check`, 104 matched scene PCM hashes and frame counts. Six alternating command tests gave 0.659 → 0.265 CPU µs per fader command with six pending actions; this is not the speaker deadline. Overall offline rendering did not show a speedup. |
| WebAssembly and Chromium | Relative controls produced the same PCM as equivalent absolute settings. A damaged project was rejected while the existing pattern kept producing audio; the existing browser integration passed. |
| ESP32-S3 build | Arduino CLI 1.4.1 / Arduino ESP32 3.3.10, pinned board libraries. `build/littleseed.bin`, 952,416 bytes, SHA-256 `2ddebccc184641a1277dd06c2818f1b868f81e7d27f0056f46c456c2319d3ed9`. Link report: 952,263 bytes of flash and 163,892 bytes of static RAM. That leaves 163,788 bytes in the link budget, not measured free heap or a runtime safety margin. |
| ADV-emu 0.5.6 | The full USB Serial/JTAG and UART0 smoke suites passed on the final image, including the native LCD, Enter, Backspace, Fn+Space, PCM and NVS recall. The final splash was also captured from the emulated 240 × 135 display. These are not physical LCD, keyboard, flash or I2S measurements. |
| Startup fault | The pre-fix RC reproduced the second ROM boot. The UART0 trace identified a stack-canary trap in the FreeRTOS `ipc1` task during GPIO ISR registration. The emulated keyboard now polls its active-low virtual pin and keeps the same TCA8418 FIFO and key map; the physical keyboard driver and stack protections are unchanged. After the fix: 0/10 second boots without injected load and 0/10 under same-core load, all with one ROM boot and no guest assertion. Keep the one-boot assertion. See [boot notes](docs/qualification.md#cold-start-follow-up). |
| Physical Cardputer | Still pending. Use disposable slots, preserve backups, and record `audio reset`, worst service time, p99 bound, min free heap, rejected/empty/underrun counts, and actual dropouts on speaker and headphones. Start with the release unless the owner separately authorizes an RC flash. |

## Consolidation follow-up

- The splash now reads **it's just a little seed.** exactly. The sprout and text shift left to preserve a 4 px screen margin; the previous timing, skip gesture and credit are unchanged.
- Reproduced two failures at `e1d5195`: a beat queue with eight filter sweeps rejected `kick1 step 2`, and a queued legacy pattern reported success while replacing the edit. The first case now makes the edit immediately; the second queues it for the incoming beat. Steps still follow pending bar changes. Batch admission and invalid-step errors are covered by host tests.
- Host and WebAssembly regression tests passed. A 104-scene comparison matched native frame counts and PCM fingerprints against `e1d5195`. The targeted step benchmark measures only command CPU time; see [results and procedure](docs/live-performance.md#software-measurements).

### Live tools in the consolidated RC

| Try | Expected behavior |
| --- | --- |
| `kick1 level down 15`, then `undo` | Restore the last supported immediate edit without losing your place. |
| `scene kick1 genre A1 ch1` | On the ADV, copy just the compatible source rhythm to the kick at the next bar. The rest of the mix stays in place. |
| `gesture kick1 rec 1`, move `kick1 level 55` while recording, then `gesture kick1 play` | Replay up to three control lanes for a single layer. A new manual move takes over just that control. Takes are transient. |
| `pad1 voicing open` | Change the next generated pad chord. This does not alter pinned notes or reference transcriptions; current v1/v2 saves still recall root voicing. |
| `song save 1 genre A1 B2`, then `song play 1` | Save factory-scene references in a slot independent of mixes. Only explicit playback replaces the running mix. |

The expanded code checkpoint is `ef64605034c2f4b1bd8afc33e857079339775c3d`. Its ESP32-S3 application is **968,800 bytes**, SHA-256 `fe40a543cad8d1cd4debc46cceccaf6ae63a3e58be5efffc628170bdb7c841d4`. The pinned toolchain reports 968,647 bytes of program storage and 164,148 bytes of static RAM, leaving 163,532 bytes in the link budget. This is not a measurement of free runtime heap.

On this code checkpoint, `make check` passed: native, WebAssembly, Chromium and reference checks. All 104 unchanged factory scenes matched their baseline frame counts and PCM fingerprints. The offline stress test on the integrated engine rendered 79,380,000 frames with eight pads and two six-voice drones, peak 0.32581 and zero full-scale samples. That test does not use the real speaker queue.

The exact application passed the native USB Serial/JTAG and UART0 smoke tests in ADV-emu 0.5.6. UART0 also exercised undo, layer scene, voicing and recorded gestures. The native NVS run reproduced the opening PCM for all four mix slots and two factory song slots after a cold emulator restart. The final splash was captured at 240 × 135. Cold-start repetition on this exact app gave 10/10 valid single boots with no injected load and 10/10 with same-core load, zero guest assertions. None of these are physical flash, LCD, audio or external MIDI results.

The broader work is not finished: cross-pattern note ties, persistent audio captures, arbitrary mixes in ADV songs, stereo on real hardware, reference transcriptions, Windows UART0 and LauncherHub remain on the [roadmap](docs/roadmap.md#later-work).

### Cardputer acceptance pass (owner-run)

1. Back up the current device and keep one known-good firmware image. Use a spare device or backed-up slots. Exact app image, source revision and SHA-256 accompany the consolidated candidate. Do not count an emulator run as a device result.
2. Cold boot twice: watch the full splash once; interrupt it with Enter once. Start `preset acid`; verify speaker and headphones separately. Try Fn+Space, Tab completion for `kick1 st`, Backspace, and Library → Orbit → Timeline. Try a numbered step while a legacy sweep is running, then while a pattern change waits.
3. After backing up existing slots, save four distinguishable stopped mixes. Check `load 1` through `load 4` after power cycling. Confirm level, pattern, bindings and that playback resumes only on `play`. A missing or invalid slot must leave the current mix intact; do not deliberately corrupt data on the only device.
4. Run the [dense one-hour workload](docs/development.md#verify-audio-under-full-load-on-cardputer-adv), with `audio reset` after playback starts. Record actual dropouts plus max/p99 service time, late/empty/rejected/underrun counters and minimum free heap. Compare with the known-good firmware on the same sound output. Keep MIDI with a real external controller and low-storage recovery separate.
5. A clean hardware result qualifies the candidate for review, not automatic publication. Merging, tagging, flashing from this session and publishing stay out of scope until separately authorized.

## Next-session prompt

> Work only in `mdmarinato/littleseed`. Validate the consolidated RC on the board before changing buffer sizes, CPU scheduling or storage layout. Read this file and the linked live timing and qualification notes. Check the branch, draft PR and current GitHub SHA before changing anything. Retest the corrected 0.8.2-rc on the same ADV-emu runner with the one-boot assertion intact. If a reset returns, record the hash, host load and second ROM banner, capture USB and UART0 together and symbolize any panic against the matching ELF before editing the startup path. Measure the dense Cardputer audio workload before tuning queues or memory. Preserve the sound, NVS format, connectivity and published assets. Record the evidence and the next action in focused commits. Reply in Brazilian Portuguese. No release, tag, merge or flash without separate approval.
