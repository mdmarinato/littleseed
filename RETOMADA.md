# LittleSeed 0.9.0 · official OTA release

[Release](https://github.com/mdmarinato/littleseed/releases/tag/v0.9.0) · [Files and checksums](downloads/README.md) · [Install and recover](docs/install.md) · [Software checks](docs/qualification.md)

Application revision `7b6b10264a31411de71e73aabe144162e543f8a6`. No physical validation is claimed. Earlier checkpoints below describe their own builds and release status.

## Historical record · Little Seed · 0.8.8 release checkpoint

[GitHub release](https://github.com/mdmarinato/littleseed/releases/tag/v0.8.8) built from commit 2723e825318974525730e343aa55b492da04fca7. [CI](https://github.com/mdmarinato/littleseed/actions/runs/52317633083) and [packaging](https://github.com/mdmarinato/littleseed/actions/runs/52318166681) passed. All four downloads matched the manifest. Physical ADV validation is pending. The external M5Burner listing is independent.

# Little Seed · 0.8.7 release checkpoint

The patch version changes the on-device diagnostics label and includes improvements to test tooling and installation documentation. The audio engine and storage formats are unchanged. Follow the [device-validation checklist](docs/roadmap.md#device-validation) for physical speaker timing and flash persistence; external MIDI qualification is for Studio. GitHub releases, the M5Burner catalog and the hosted Studio are tracked separately. The M5Burner listing documented in [Install](docs/install.md#m5burner-and-launcher-catalog) is for 0.8.6.

For packaging, use the successful CI run of the exact tagged commit with the [release workflow](.github/workflows/release.yml). Verify all four downloaded assets against the published manifest. Do not use an older firmware image or copy its hashes. The [0.8.7 package notes](downloads/v0.8.7/README.md) explain firmware and simulator verification. Update the hosted Studio evidence separately if the online bundle is replaced.

# Little Seed · 0.8.6 release checkpoint

[0.8.6](downloads/v0.8.6/README.md) fixes the Studio firmware link and changes only the ADV diagnostic version label on the board. [PR #34](https://github.com/mdmarinato/littleseed/pull/34) merged at `841bfc3`. [Main CI](https://github.com/mdmarinato/littleseed/actions/runs/50957745254) supplied the [release workflow](https://github.com/mdmarinato/littleseed/actions/runs/50958073287). All four assets passed [SHA-256 verification](downloads/v0.8.6/SHA256SUMS.txt). The [hosted simulator](docs/development.md#hosted-simulator) matched the release HTML.

Use ADV-emu to check USB, UART0, cold boots and storage recovery. Physical speaker timing, MIDI and SD remain on the [board checklist](docs/roadmap.md#device-validation).

## Prompt de retomada

> Retome o Little Seed pela `main` atual e compare com a tag `v0.8.7`. Confira a release e os hashes antes de mexer no código. Leia o checklist de bancada em `docs/roadmap.md`. Priorize falhas reproduzíveis, preserve os projetos salvos e teste cada correção. Rode `make check` e `make soak`, registre o commit e separe resultados de host, emulador e Cardputer ADV. Não marque áudio no alto-falante, MIDI físico ou persistência na flash interna como aprovados sem evidências da placa.

The following entries are historical, including the previous scope and pre-release checksums.

# Little Seed · 0.8.5 release checkpoint

[0.8.5](downloads/v0.8.5/README.md) promotes RC5 with an updated diagnostic version label and no further audio changes. [PR #32](https://github.com/mdmarinato/littleseed/pull/32) merged at `f2ac66c`. [Main CI](https://github.com/mdmarinato/littleseed/actions/runs/50952980084) supplied the assets for the [release workflow](https://github.com/mdmarinato/littleseed/actions/runs/50954356085). All four assets passed [SHA-256 verification](downloads/v0.8.5/SHA256SUMS.txt).

# Little Seed · 0.8.2-rc5 checkpoint

**Private development candidate.** RC5 starts from the physically tried RC3 at `82c8180c1e5f99f22b4af6f482332ec500d1a0b0`. There is no intermediate RC4 package. The RC5 branch contains main, the sole active draft PR #32's original head, the validated RC3, and the RC5 work. No active independent memory patch was omitted. Historical PRs and branches were not rewritten, merged or deleted; older equivalent and obsolete patch sets were not replayed.

## Try this first

- **Tab** on the native welcome panel starts Acid Bloom. **Enter** opens the normal console without starting audio. From the demo, use **Tab** to copy, then **Enter** to submit a level edit, undo, and a rhythm edit. The tutorial advances only on the expected engine reply. Backspace exits the tutorial without stopping playback.
- **MIX**: named levels and sends in aligned columns, separate selection/state, and a readable fixed header. The classic compact console and preset identity stay in place.
- **Motion**: **P** now shows the action in both views; Orbit toggles the moving head/flash and Timeline toggles smooth travel versus step movement. The option remains shared. **F** only affects Orbit, and no longer changes its fold state from Timeline.
- **Command feedback**: the native console distinguishes Applied, Next beat, Next bar, and Not applied. Syntax, audio stream, USB/UART reply protocol, session storage, sampler and buffers are unchanged.

## Measurement, not estimates

| Measure | RC3 | RC5 | Interpretation |
| --- | ---: | ---: | --- |
| ESP32-S3 parser's simple path frame | 6,272 B | 480 B | GCC `-fstack-usage` with actual target compilation flags. This is not free heap. |
| ESP32-S3 staged parse frames | 6,272 B | 480 + 6,112 B | Conservative sum of the relevant parser frames; worst case can grow by 320 B. No change to the reserved task stack. |
| Linked program | 969,591 B | 971,931 B | UI and help have a flash cost. |
| Static RAM | 164,404 B | 164,404 B | No increase in linked static RAM; runtime free heap still needs a board reading. |

The native host check, WebAssembly and Chromium passed. All 104 unchanged factory scenes matched RC3's frame counts and PCM fingerprints. In six alternating host rounds, the fader command CPU medians were 0.365 µs and 0.330 µs; the ranges overlapped and this is not proof of a hardware speedup.

Compiled app: **972,080 bytes**, SHA-256 `5a10eb2ce2ab7f69c51692a4034d398a201fef32930677b9cb46c37aae524b46`, code checkpoint `37485b824936b88d65c448c0d481204c54e3c2d8`. Arduino CLI 1.4.1, ESP32 core 3.3.10, and pinned board libraries.

## Exact emulator evidence

Native USB Serial/JTAG and UART0 both passed in ADV-emu 0.5.6. On the native keyboard, Tab started the optional demo, three Tab/Enter lessons passed, and Backspace closed the guide without stopping audio. Verified stable MIX, Orbit and Timeline LCD captures. All four mix slots and two factory recipes survived a disposable emulator restart with matched opening PCM. Cold USB runs: 10/10 without injected load and 10/10 with a same-core worker, one ROM and zero guest assertions per run. Offline stress: 79,380,000 frames, peak 0.32581, zero samples at full scale.

```sh
make check
make benchmark
make soak
python3 tools/check-adv-emu.py /path/to/adv-emu --qemu /path/to/qemu-system-xtensa --walkthrough --screenshots build/lcd
python3 tools/check-adv-emu-nvs.py /path/to/adv-emu /path/to/qemu-system-xtensa build --songs
python3 tools/check-adv-emu-boots.py /path/to/adv-emu /path/to/qemu-system-xtensa build --trials 10 --observe 4
```

## Physical A/B gate

Start the same scene on RC3 and RC5 at the same volume and output. Use `audio reset` after playback starts. Run the same fader moves, menu switches, and Library/Orbit/Timeline gestures. Record max/p99 service, queue late/empty/rejected/underrun counts, min heap and audible dropouts. Repeat on speaker and headphones and use the [one-hour stress workload](docs/development.md#verify-audio-under-full-load-on-cardputer-adv) before considering release. USB/MIDI and low-space storage on hardware are separate checks. No analog fidelity, latency or connectivity improvement is inferred from software tests.

## Prior checkpoint

### Little Seed · 0.8.2-rc3 checkpoint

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
4. Keep stereo routing, Windows UART0, original exercise tables and LauncherHub as separate qualification work. No release, tag, merge or flash without a separate instruction.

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
| `pad1 voicing open` | Change the next generated pad chord. This does not alter pinned notes or original exercise tables; current v1/v2 saves still recall root voicing. |
| `song save 1 genre A1 B2`, then `song play 1` | Save factory-scene references in a slot independent of mixes. Only explicit playback replaces the running mix. |

The expanded code checkpoint is `ef64605034c2f4b1bd8afc33e857079339775c3d`. Its ESP32-S3 application is **968,800 bytes**, SHA-256 `fe40a543cad8d1cd4debc46cceccaf6ae63a3e58be5efffc628170bdb7c841d4`. The pinned toolchain reports 968,647 bytes of program storage and 164,148 bytes of static RAM, leaving 163,532 bytes in the link budget. This is not a measurement of free runtime heap.

On this code checkpoint, `make check` passed: native, WebAssembly, Chromium and reference checks. All 104 unchanged factory scenes matched their baseline frame counts and PCM fingerprints. The offline stress test on the integrated engine rendered 79,380,000 frames with eight pads and two six-voice drones, peak 0.32581 and zero full-scale samples. That test does not use the real speaker queue.

The exact application passed the native USB Serial/JTAG and UART0 smoke tests in ADV-emu 0.5.6. UART0 also exercised undo, layer scene, voicing and recorded gestures. The native NVS run reproduced the opening PCM for all four mix slots and two factory song slots after a cold emulator restart. The final splash was captured at 240 × 135. Cold-start repetition on this exact app gave 10/10 valid single boots with no injected load and 10/10 with same-core load, zero guest assertions. None of these are physical flash, LCD, audio or external MIDI results.

The broader work is not finished: cross-pattern note ties, persistent audio captures, arbitrary mixes in ADV songs, stereo on real hardware, original exercise tables, Windows UART0 and LauncherHub remain on the [roadmap](docs/roadmap.md#later-work).

### Cardputer acceptance pass (owner-run)

1. Back up the current device and keep one known-good firmware image. Use a spare device or backed-up slots. Exact app image, source revision and SHA-256 accompany the consolidated candidate. Do not count an emulator run as a device result.
2. Cold boot twice: watch the full splash once; interrupt it with Enter once. Start `preset acid`; verify speaker and headphones separately. Try Fn+Space, Tab completion for `kick1 st`, Backspace, and Library → Orbit → Timeline. Try a numbered step while a legacy sweep is running, then while a pattern change waits.
3. After backing up existing slots, save four distinguishable stopped mixes. Check `load 1` through `load 4` after power cycling. Confirm level, pattern, bindings and that playback resumes only on `play`. A missing or invalid slot must leave the current mix intact; do not deliberately corrupt data on the only device.
4. Run the [dense one-hour workload](docs/development.md#verify-audio-under-full-load-on-cardputer-adv), with `audio reset` after playback starts. Record actual dropouts plus max/p99 service time, late/empty/rejected/underrun counters and minimum free heap. Compare with the known-good firmware on the same sound output. Keep MIDI with a real external controller and low-storage recovery separate.
5. A clean hardware result qualifies the candidate for review, not automatic publication. Merging, tagging, flashing from this session and publishing stay out of scope until separately authorized.

## Next-session prompt

> Work only in `mdmarinato/littleseed`. Validate the consolidated RC on the board before changing buffer sizes, CPU scheduling or storage layout. Read this file and the linked live timing and qualification notes. Check the branch, draft PR and current GitHub SHA before changing anything. Retest the corrected 0.8.2-rc on the same ADV-emu runner with the one-boot assertion intact. If a reset returns, record the hash, host load and second ROM banner, capture USB and UART0 together and symbolize any panic against the matching ELF before editing the startup path. Measure the dense Cardputer audio workload before tuning queues or memory. Preserve the sound, NVS format, connectivity and published assets. Record the evidence and the next action in focused commits. Reply in Brazilian Portuguese. No release, tag, merge or flash without separate approval.
