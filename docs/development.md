# Build and test

Run the commands from the repository root unless specified otherwise.

## Repository layout

| Path | Purpose |
| --- | --- |
| [firmware/src](../firmware/src/) | Engine, parser, storage and Cardputer display |
| [simulator](../simulator/) | Browser Studio, WebAssembly bridge and integration tests |
| [data](../data/) | Source rhythm patterns and transcription data |
| [tools](../tools/) · [tests](../tests/) | Generation, benchmarking, verification and regression tests |
| [downloads](../downloads/) | Current application image, release notes and checksums |
| [docs](README.md) | Controls, installation, performance results and remaining checks |

## Development loop

Use Make, a C++17 compiler, Python 3 with `venv`, Node.js 22 with npm, and Chrome or Chromium. Run the same checks as the native and browser job in [CI](../.github/workflows/ci.yml).

```sh
make setup
make check
```

Run `make setup` once per checkout and again when the simulator dependencies change. It installs Zig 0.15.2 in `build/wasm/` and the locked npm packages in `simulator/node_modules/`. Subsequent checks reuse those dependencies. Make looks for Chrome or Chromium on your path. Set `CHROMIUM_PATH` to choose an executable.

| While editing | Command | What to inspect |
| --- | --- | --- |
| Rhythm data or docs | `make check-sources` | Generated tables and local links |
| Audio or commands | `make test demo` | Native tests and two WAV files under `build/` |
| Browser UI | `make simulator` | Open `build/simulator.html` locally |
| Offline WebAssembly engine | `make check-wasm` | Fresh bundle, demo export and Node-based engine tests; no browser claim |
| Browser audio or controls | `make check-simulator` | All WebAssembly tests plus playback in a working headless browser |
| USB MIDI transport | `make usb-midi-test` | [Experimental device profile](usb-midi.md) |
| Board support | `make firmware` | [Build the ESP32-S3 application](#cardputer-adv-firmware), then [boot it in ADV-emu](#test-with-adv-emu) |

`make check` runs the first two checks and `make check-simulator`. The firmware toolchain, emulation and physical checks are separate. A local `make check-wasm` is useful when Chromium is unavailable, but is not a substitute for the full browser gate. `make setup` keeps npm cache in ignored `build/npm-cache` by default; override `npm_config_cache` if needed.

## Native engine

Use C++17 and Make. The audio tests exercise stereo peak limiting, room bypass and drone levels at 22.05, 44.1, 48 and 96 kHz. A 44,101 Hz case also checks that fractional ticks accumulate correctly. The demo target writes a sequenced mix and an additive drone to `build/littleseed.wav` and `build/littleseed-drone.wav`.

```sh
make test demo
```

Edit the rhythm data under `data/references/` and regenerate its tables with `python3 tools/generate-references.py`. Regenerate the numbered pattern and drone banks with `python3 tools/generate-patterns.py`. Both scripts support `--check`. Run `python3 .github/check-references.py` to verify local Markdown links. [Reference notes](references.md)

## Native library

The host C++17 compiler builds [the score compiler](../tools/factory.cpp) against the same engine as the firmware. `make build/factory_data.h` converts the scores to checked v2 sessions. The Arduino script runs this automatically and copies the generated header into the sketch. A firmware-only build requires Make and the host compiler in addition to the Arduino tools. Node and the browser are unnecessary for that build.

`make test` renders every hardware scene at 22.05 kHz, checks the difference between A and B, tests chain boundaries, validates invalid edits and writes `build/library.bin`. The last step of `make check` verifies 96 records against the Studio engine and builds the portable genre, study and crossover projects. The extra eight studies use native features and stay in firmware.

Run `make benchmark` to time all 104 scenes in 256-frame mono blocks at 22,050 Hz. The report in `build/benchmark.tsv` lists each command, PCM hash and host CPU seconds per second of audio. Compare repeated runs with the same compiler and workload. Use the board for deadline checks.

For an audio change, save the previous `build/benchmark` executable outside the checkout before rebuilding. Run the following with both binaries compiled on the same host with the same flags.

```sh
make build/benchmark
python3 tools/compare-scenes.py /path/to/previous/benchmark
```

Six alternating rounds compare frame counts and PCM hashes, then write per-scene median times to `build/comparison.tsv`. A mismatch stops the comparison. The timing includes the mono render loop. It excludes scene loading, screen updates, queue waits and hashing. Repeat on hardware before drawing conclusions about the speaker.

## Cardputer ADV firmware

Use Arduino CLI 1.4.1, Espressif Arduino core 3.3.10, M5GFX 0.2.21, M5Unified 0.2.11 and M5Cardputer 1.2.0. Set `ARDUINO_CLI` to the executable if it is outside your path. Use `./tools/build-arduino.sh --libraries /path/to/libraries` if the libraries are outside the Arduino sketchbook. [Installation commands](../.github/workflows/ci.yml)

```sh
make firmware
```

The application is `build/littleseed.bin`. Use it for Launcher OTA. The matching bootloader and partition table are in `build/flash-profile/` and describe a 4 MiB DIO layout on the 8 MiB Cardputer ADV. CI includes both outputs in `cardputer-adv-firmware`. Downloads from the release include the profile in `flash-profile.zip`.

### Test with ADV-emu

Follow the [ADV-emu 0.5.7 installation guide](https://github.com/mdmarinato/adv-emu/blob/v0.5.7/docs/install.md#start-the-local-runner) to extract the runner and patched QEMU on Debian 13 x86-64. Run the following command from the extracted runner directory. The [0.8.5 verification record](../downloads/v0.8.5/README.md#verification-and-limits) documents the earlier cold-start, USB/UART and NVS tests. The [0.8.7 release notes](../downloads/v0.8.7/README.md#verification-and-limits) cover the current GitHub package. The hosted Studio remains a separate deployment.

```sh
python3 -m server.run --qemu ./qemu-cardputer-linux-x86-64/bin/qemu-system-xtensa \
  --cardputer --console usb-serial-jtag --profile /path/to/littleseed/build/flash-profile
```

For a release download, extract `flash-profile.zip` and pass the extracted `flash-profile/` directory to `--profile`. Open the runner at `http://127.0.0.1:3003/` and load `littleseed.bin` as **Application**. Press **Enter** using the virtual **ok** key, then submit `kick1 808 techno4; kick2 sub techno4` under **Serial command**. Try `kick2 pause` and `kick2 play`, then press **G0** to stop. USB Serial/JTAG carries commands and 22.05 kHz mono PCM. For stock QEMU, launch without `--cardputer` and use `--console uart0`. [Archived Windows walkthrough](https://github.com/mdmarinato/littleseed/blob/v0.0.3-beta/PROJECT.md#windows-setup-for-adv-emu)

From the littleseed checkout, test the firmware over both USB Serial/JTAG and UART0. The check boots the application, starts two kicks, checks the prompt and PCM, pauses and resumes playback, adds a drone, and stops the mix. The USB Serial/JTAG test also writes two tracks to emulated NVS, clears the mix, reloads it and checks both the display and PCM. Both paths also launch Acid Bloom, apply a step lock, confirm PCM and check for unexpected resets and guest assertions. The check also plays a granular study, edits the position map and launches a crossover chain on both paths. The USB test verifies the ORBIT, Timeline and library views, opens the mixer, closes it with Backspace and pauses with Fn+Space. It also returns from the current pair, selects a help category, copies an example with Tab and mutes the second drone in the detailed mixer. Add `--screenshots build/lcd` to retain the native panel frames or `--walkthrough` to test the Tab tutorial. Both options require the USB Serial/JTAG path and cannot be combined with `--console uart0`. Use `--qemu /path/to/qemu-system-xtensa` if the patched binary is outside the runner directory.

```sh
python3 tools/check-adv-emu.py /path/to/adv-emu-0.5.7
```

To check a [verified release](install.md#verify-the-files) separately, place `littleseed.bin` and its extracted `flash-profile/` in the same directory. Pass that directory with `--build-dir` to keep the local build intact.

```sh
python3 tools/check-adv-emu.py /path/to/adv-emu-0.5.7 --build-dir /path/to/release
```

To use the public ADV-emu interface, add `--allow-pages` to the local runner command above. In the hosted interface, select **ESP32-S3 binary**, click **Connect to local ADV-emu**, and allow local network access if the browser asks. [Hosted ADV-emu](https://mdmarinato.github.io/adv-emu/)

The console-only Windows check can use an installed ESP32-S3 QEMU executable without the native LCD/QMP path. From PowerShell, with an extracted runner and build directory:

```powershell
py -3.12 tools/check-adv-emu.py C:\path\to\adv-emu --qemu C:\path\to\qemu-system-xtensa.exe --build-dir build --console uart0
```

Use Python 3.12 or newer for pipe support. A pass qualifies only the tested UART0 console, command feedback and PCM path. It does not test keyboard scan, native LCD, NVS, physical USB or Windows drivers. The default without `--console` still requires both emulator paths. See [ADV-emu 0.5.7 installation](https://github.com/mdmarinato/adv-emu/blob/v0.5.7/docs/install.md) for runner setup.

For a disposable NVS persistence check across two emulator boots, run:

```sh
python3 tools/check-adv-emu-nvs.py /path/to/adv-emu /path/to/qemu-system-xtensa build --songs
```

This test uses a fresh flash image, checks four independent mix slots and compares opening PCM after a cold restart. `--songs` also checks two factory song recipes and rejects an invalid overwrite. It never reads from or writes to a physical device. Omit `--songs` when testing a release that predates song slots.

### Diagnose audio on Cardputer ADV

The first test build (`f5e25bf`) stuttered even on a single track. The next build (`39d6788`) improved light playback, with occasional slowdowns still audible. The device reported the following values at 22,050 Hz.

| Workload | Mean | Peak | Late | Empty | Underruns | Rejected |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Kick | 1.809 ms | 3.012 ms | 0 | 0 | 0 | 0 |
| Acid Bloom | 5.384 ms | 9.053 ms | 0 | 0 | 0 | 0 |
| Multitrack library playback | 14.233 ms | about 20 ms | 1,473 of 1,497 | 1,237 | 99 | 0 |

The last reading exceeded the 11.609 ms budget on average. Uplifting Trance was one reported case. The exact variation in the capture is unknown.

The firmware renders ahead of the two speaker slots on core 0. The speaker task runs above the display loop on core 1. The device uses an interpolated 1,024-point oscillator table and keeps voice rendering and mixing in instruction RAM. The 256-sample block size, synthesis rate and 44,100 Hz output request remain unchanged.

1. Start at low volume. Run `genre A1` followed by `audio reset`. Listen for at least 30 seconds. Photograph the counters and record which output you used.
2. Close the panel with Backspace. Repeat with `genre A2` and `genre B8` (Deep House), `genre F6`, `study B5` and `study B6`. Reset after each launch to isolate steady playback. Also listen with the panel closed and in ORBIT.
3. Compare with `kick1 808 techno4` in a fresh session and `preset acid`. Report audible slowdowns even when all counters stay at zero.

| Panel | Interpretation |
| --- | --- |
| Mean / Max | Average and worst service time in microseconds over active blocks since boot or the most recent `audio reset`. |
| >=8707 us | Blocks taking at least 75% of the budget, including late blocks. |
| Late | Blocks taking more than 11,609 microseconds of service time. |
| Empty | Active blocks where a queue check found no audio after the first active block. This can rise even if the queue never fills. |
| Underruns | Times the queue emptied after reaching two blocks. The counter rearms when the queue fills again. |
| Rejected | Submissions refused by the speaker library. |

If the panel reports **Queue inactive**, the queue has never reached two blocks and every check after the first active block has seen an empty slot before or after rendering. Record this even if Rejected stays at zero.

These counters describe the producer and its software queue. They cannot detect every interruption at the DAC. The diagnostic view refreshes less often than the mixer.

### Verify audio under full load on Cardputer ADV

The native `make test` suite exercises this mix for a few seconds, including mutation, key detection, pause, resume and stop. It checks channel activity and sample bounds. Only the board can confirm the speaker queue, heap margin and uninterrupted output over an hour.

Flash the source build under test and open a fresh session. Enter these commands one line at a time. Eight three-note pulse pads exercise the sequencer at full channel count. Both drones run six voices with reverb.

```text
vol 30
clip soft
tempo 240
pad1 pulse house2
pad2 pulse house2
pad3 pulse house2
pad4 pulse house2
pad5 pulse house2
pad6 pulse house2
pad7 pulse house2
pad8 pulse house2
drone1 additive cosmic1 voices 6 space 100 bloom 100 journey 1
drone2 additive cosmic2 voices 6 space 100 bloom 100 journey 1
```

Use `mix` to confirm eight active pads across three pages. Use `clear` to return to the mixer and confirm both drones are playing. Keep the full mix running for one hour and check the speaker and headphones for dropouts or stutter. Record the firmware revision, output used, and any audible interruptions. The hardware pass requires uninterrupted audio with all eight channels and both drones running.

During the run, page through `mix` and return with `clear`. Submit `drone1 mutate 35` and `drone2 mutate 35`. Run `analyze` while the pads and both drones play, then start a replacement scene with `drone2 additive cosmic2 voices 6 space 100 bloom 100 journey 1 key detected`. Confirm the existing scene continues while detection is pending. Run `analyze` again after the new scene starts to exercise ongoing analysis. Record when these actions occur alongside any audio interruption.

Open the Cardputer USB Serial/JTAG port to capture the `littleseed audio` summaries. The firmware reports active block count, mean and maximum service time in microseconds, whether the speaker queue reached two blocks, queue underruns after it was primed, rejected submissions, and minimum free internal heap in bytes. Service time includes command processing, PCM rendering, speaker submission and publishing the UI snapshot. It excludes the intentional wait for a free speaker slot. Reports run outside the audio task. Block counters start at boot or the last `audio reset`. The minimum free heap covers the entire boot.

The serial fields `commands_us`, `render_us`, `snapshot_us` and `wait_us` give mean microseconds per active block. Rendering includes preparing the next chain entry, synthesis and mixing. The UI snapshot measures state publication on the audio task. The speaker wait is reported separately. `p99_upper_us` estimates the 99th percentile with 500 µs buckets through 16 ms and uses the measured maximum for overflow. `peak_scene` identifies the initial scene of the slowest block, numbered from zero in bank order (0–59 genre, 60–91 study, 92–103 cross, 104 custom).

A 256-sample block at 22,050 Hz lasts about 11.61 ms. Target a worst service time below **8.707 ms**, about 75% of the interval. Record the mean and minimum heap with the test result. The software underrun counter measures the producer queue running empty after priming. Keep the one-hour check for uninterrupted audio at the actual output and require zero queue underruns and rejected submissions. The heap baseline and hardware result are pending.

## Audio control checks

`make test` compares two synchronized Acid Bloom mixes for two seconds. It changes one control at a time and checks for a finite change in the output samples. The 14 edits cover eleven 303 knobs, two engine switches and a sequencer step at 22.05, 44.1 and 48 kHz. These 42 checks catch controls that update a display without affecting the signal. They measure signal changes only. [Preset loudness and model limits](references.md#sound-and-calibration)

## Studio integration

The native renderer and WebAssembly share the step scheduler, pitch resolver, oscillator and effects code. The device uses the mono mix. The browser combines the mid and side signals for stereo playback. `make check` builds the offline simulator, renders Night Garden and tests both views in Chromium. The integration test imports a slot captured with the published 0.4.0 browser bundle (`tests/acid-v04.b64`, Acid Bloom with resonance 84), edits notes and locks, exercises history, plays two sections, checks MIDI events, verifies both WAV headers and compares the 24-bit samples with the float master within 1.5 quantization steps, and imports the downloaded project.

The WebAssembly suite checks every sample in a one-bar float master against the direct stereo output and verifies reproducible PCM dither. It stores and reloads 64 distinct patterns, checks the song and project limits, then stresses the stereo effects at 22.05, 44.1, 48 and 96 kHz. A separate browser check used a simulated MIDI input for note launch, CC7 and stop. A physical MIDI controller and the Cardputer's actual speaker and flash remain on the [hardware checklist](roadmap.md).

Run `node simulator/demo.mjs` after `make simulator` to reproduce `build/night-garden.seed`, `build/night-garden.wav`, `build/night-garden-master.wav` and `build/night-garden.mid`. The release bundles these with the two native renders and the three portable banks in `demos.zip`. [Studio manual](studio.md)

## Session storage

The UI task owns flash and shortcuts. It passes a bounded slot buffer through a queue to the audio task for mix capture or restore. The browser passes the same versioned bytes through the worklet port and stores them as base64 inside the project JSON. Version 2 reads version 1 slots, encodes edited steps with sparse bitmaps and stores up to 128 parameter locks. The session buffer is bounded at 12 KiB. Actual NVS capacity depends on available flash pages. A complete range and checksum pass precedes mix replacement. When extending the format, update the version, native round-trip tests and browser reload test together. Test physical NVS capacity and interruptions during a save on the board before reporting hardware results.

## Capture persistence staging

The host tool exercises the native sampler's lossless take format without changing a project's saved mix or doing I/O during audio rendering:

```sh
make build/capture-wav
./build/capture-wav record build/take.wav 'preset acid'
./build/capture-wav copy build/take.wav build/take-copy.wav
cmp build/take.wav build/take-copy.wav
# Convert a local 16-bit PCM WAV, starting at 250 ms:
./build/capture-wav import input.wav build/take-import.wav 250
```

It creates only new files and refuses to replace an existing take. A take is 8,192 mono frames of signed 16-bit PCM at 22,050 Hz, with the fixed 44-byte RIFF/WAVE header written by the exporter. The lossless `copy` command accepts exactly this layout. The separate host-only `import` command reads conventional RIFF/WAVE PCM16 mono or stereo (8–192 kHz), including metadata chunks. It averages stereo, applies a band-limited resampler, crops to 8,192 frames from an optional nonnegative millisecond offset, and zero-pads a short ending. It accepts files up to 512 MiB but reads only the selected audio and filter support. Unsupported encodings, malformed chunks, invalid offsets and existing output paths are rejected; the source file is never changed. An invalid import cannot replace the current take. The mix slot format and factory assets are unchanged.

To audition a converted take through the native engine (rather than just inspect its bytes):

```sh
make build/render
./build/render build/grains.wav 2 'bass1 303 house1' --take build/take-import.wav --edit 'patch 1 osc 6'
./build/render build/slice.wav 2 'bass1 303 house1' --take build/take-import.wav --edit 'patch 1 osc 7'
```

The native `Terminal::importTake` / `exportTake` boundary accepts the exact canonical format only, at 22,050 Hz. The engine owner calls it between render invocations with caller-owned memory. Playback and pause both reject transfers; explicitly stopping clears active voices before replacement. A partial recording refuses import until canceled with `sample builtin`, and cannot be exported. No file I/O or added buffer is present in the engine, and its mix/session bytes stay unchanged. In audition mode, the renderer validates the take and all requested edits before opening a new output file; it refuses to overwrite an existing file, including the input take. This native path is not exposed to the browser emulator or Cardputer UI yet.

### Native take mailbox (host-qualified owner handoff)

`firmware/src/take_mailbox.h` separates UI buffer ownership from the audio owner without adding PCM to the engine or session record. The UI lends a single exact `TakeMailbox::Buffer` (16,428 bytes) to the mailbox; the existing 12,288-byte session slot is too small and remains unchanged. The mailbox contains only metadata and a pointer (24 bytes in the tested 64-bit host build) and requires lock-free 32-bit atomics.

The UI is the sole producer and collector. It fills an import buffer or allocates an export buffer outside audio processing, calls `submit`, and enqueues the returned four-byte epoch ticket on the same FIFO as transport commands (the enqueue callback must be nonblocking and must not throw). At that FIFO position the audio owner calls `service(engine, ticket)` between blocks, never from the sample ISR. This preserves order with stop/play/pause and session operations. No file I/O, waiting, allocation or retry loop occurs in the mailbox owner operation. The owner still rejects non-native sample rate, active/paused transport and incomplete recording as described above.

Only one request may exist, including completed requests awaiting acknowledgment. `collect(ticket)` is nonblocking; only `Completed` or `Cancelled` returns the caller's buffer, and the owner result is valid only for `Completed`. A full queue cancels the unpublished request and admits a later retry. UI cancellation succeeds only before the owner claims the ticket; if cancellation fails, the UI must keep the buffer alive and untouched until collection (a timeout is not permission to reuse it). Each request admitted from an idle mailbox (including a subsequent queue-full rejection) uses a unique nonzero epoch for the mailbox's lifetime; stale and duplicate queue events cannot claim newer work. Epochs saturate instead of wrapping.

The real `capture-wav record` and `render --take` host commands use this same mailbox with a synchronous ticket adapter; `make test` additionally runs two actual host threads through a bounded FIFO, races cancellation against owner service, checks transport order and tests that the mix bytes and unaffected PCM remain identical. This validates the ownership protocol, not FreeRTOS scheduling or Cardputer timing. The physical firmware command queue is not wired to it yet: the future UI adapter must allocate exactly one caller-owned take buffer outside the existing UI/audio stacks and prove heap/atomics/latency on the target. Do not put the 16 KiB buffer on either of the 16 KiB task stacks. No SD access or hardware UI command is enabled by this checkpoint.

### UI persistence controller (host-qualified)

The shared `firmware/src/take_controller.h` composes the mailbox with a UI-bound `TakeStorage` backend. It owns metadata only (80 bytes on the tested host, including the mailbox), never an additional copy of the 16,428-byte WAV. A backend is bound to the selected source or destination, returns explicit storage results, and must not retain the buffer, throw, touch the engine, or run on the audio owner.

| Operation | UI preparation | Owner FIFO | UI acknowledgment and completion |
| --- | --- | --- | --- |
| Import | `begin(Import)` reads into the caller buffer; read failure finishes without a ticket | `dispatch` lends buffer, `service` attempts guarded import | `poll` collects the real owner result; no storage write |
| Export | `begin(Export)` does no storage access | `dispatch` lends buffer, `service` snapshots the completed native take | `poll` returns `ReadyToSave` only on success; explicit `commitExport` writes on UI |

A full queue leaves the prepared data unchanged for an explicit dispatch retry without rereading. An early cancel is collected before buffer reuse; a cancel after import has been claimed is reported as too late, rather than claiming to reverse a successful import. A cancel of an export before commit suppresses the write even if the owner already copied the snapshot. Once commit begins, the synchronous UI backend finishes and reports its actual result. A retryable storage failure (`Unavailable` or `IoError`, whose backend contract guarantees no final or pending transaction) preserves the acknowledged snapshot for an explicit retry or cancel without re-exporting. Conflict, invalid data, pending recovery and published-but-pending-cleanup finish with distinct storage results; do not blindly retry those. The UI observes and resets a finished result before beginning another operation. It must keep the controller alive until stale FIFO events have drained, and never reset/destruct an outstanding owner request.

The real `capture-wav record` and `render --take` host paths now use the controller with the filesystem backend. They drive the same dispatch/service/collect protocol synchronously and commit exports separately. The dedicated test also runs 401 FIFO tickets between two host threads through a mock storage backend that asserts every read/write occurs on the UI, while testing failure, cancel, retry and session-byte preservation. The physical Cardputer UI command queue and storage backend are still not wired: target heap and scheduling checks, bounded caller allocation and read-only SD/mount qualification are prerequisites, not implied by the host result.

### Take slot console rehearsal (host only)

`firmware/src/take_slots.h` defines a UI router over the persistence controller. The grammar reserves just these commands; existing `sample capture`, `sample builtin`, development-only `sample reverse/trim/rotate/normalize/fade`, mix saves and ordinary transport/scene commands still go to the regular console. There are four separate, fixed file slots (`take1.wav` to `take4.wav`); no arbitrary names, path components, overwrite, delete or format command.

| Command | Host rehearsal behavior |
| --- | --- |
| `sample save 1` | Queue a snapshot of the completed take. The UI attempts one commit after owner acknowledgment. Stop transport first; existing slot files are not replaced. |
| `sample load 1` | Read the selected slot on UI and enqueue the guarded owner import. Stop transport first. |
| `sample status` | Inspect current transfer/slot feedback, without file access. |
| `sample retry` | Explicitly retry a full queue (same prepared bytes) or a retryable storage failure (same acknowledged snapshot). Conflict or pending recovery is not retryable here. |
| `sample cancel` | Cancel before claim/commit, otherwise report the actual owner result. |

Run the actual native Player, console grammar, fixed FIFO and transactional file backend in a disposable host directory:

```sh
make build/take-shell
mkdir -p build/takes
./build/take-shell build/takes 'preset acid' drain 'sample capture' drain 'render 8192' stop 'sample save 1' drain 'sample status'
./build/take-shell build/takes 'sample load 1' drain 'study D2' drain 'render 22050'
```

The host rehearsal queues ordinary console commands and take tickets on the same four-entry FIFO. `tick` handles one event, then polls UI; `drain` handles all queued events; `poll` only advances UI acknowledgment/commit; `inspect` reads the quiescent completed take; `render N` runs the native Player for N frames after the FIFO is empty and prints a PCM fingerprint. `measure N` does the same using whole 256-frame blocks with host timing counters. These six scheduling/inspection words are host-tool controls, not Cardputer commands. A script ending with pending work reports failure without implicitly running it or publishing a take. Slot source symlinks, arbitrary paths, malformed files and existing output destinations are rejected. Review any pending transaction with the separate host recovery tool rather than overwriting it.

The eventual native adapter would route `TakeSlots::submit` from the UI's `submitLine`, append only its epoch ticket alongside ordinary transport commands, call `TakeSlots::service` in the audio task's FIFO dispatch before rendering, and call `TakeSlots::poll` only on UI. Router metadata is 112 bytes in the tested host build, with one external 16,428-byte take buffer. This checkpoint does **not** wire the physical command queue, allocate a take on the native stack, enable SD storage or advertise these commands on hardware. Target compiler/heap/atomics, FIFO scheduling and read-only SD qualification are separate gates.

### Explicit sampler edits and dense host rehearsal

The native development command `sample reverse` runs on the audio owner at the existing console FIFO boundary, only when the entire transport is stopped/idle and a complete volatile take exists. It swaps the 8,192 PCM16 frames in place (4,096 swaps), no allocation, file I/O or new playback flag. Reversing twice restores the exact signed samples. The built-in source, partial capture, active or paused transport and malformed command are rejected. Grain/slice playback and the canonical exported take use the same edited data; session bytes and default factory PCM stay unchanged. This is host-qualified source, not hardware timing or a released firmware image.

```sh
make build/take-shell
mkdir -p build/takes
./build/take-shell build/takes 'preset acid' drain 'sample capture' drain 'render 8192' stop 'sample save 1' drain
./build/take-shell build/takes 'sample load 1' drain 'sample reverse' 'sample save 2' drain
./build/take-shell build/takes 'sample load 2' drain 'study D4' drain 'render 22050'
```

Further native take edits use the same stopped/idle owner guard. `sample trim` rotates exact leading zero frames to the end; it neither gates quiet nonzero samples nor allocates a shorter buffer. `sample rotate ±N` shifts circularly (positive left, negative right, magnitude ≤8,191); opposite shifts undo bit-for-bit. The auto-trim offset is not stored, so keep the original source slot for comparison. `sample normalize [1-100]` uses an explicit rounded integer peak target (80% if omitted); it rejects all-zero samples or requested amplification above 16× per call before changing any bytes. Sample magnitude never exceeds the requested positive PCM16 ceiling, including signed −32,768 input, but normalize rounding is not reversible and mixer headroom still matters. The control acts only on the volatile complete take, not a saved file, stock vowel, session data or default playback path.

```sh
# Keep take1.wav; align and boost into a different destination.
./build/take-shell build/takes 'sample load 1' drain 'sample trim' 'sample normalize 80' 'sample save 2' drain
# For an exact reversible edit: sample rotate 128, then sample rotate -128.
```

### Inspect and fade a take without replacing the original

`sample fade IN OUT` applies two independent linear edge fades in frames. Each length is 0–8,192; their sum must not exceed 8,192, so they never overlap. A length of zero leaves that edge intact, length one zeros only the endpoint, and longer fades go from exact zero to exact unity (including signed −32,768 at unity). Integer rounding cannot amplify a sample. This is a bounded, explicit, destructive PCM edit only on the completed stopped/idle take; it does not modify playback defaults or guarantee removal of all clicks. Like normalization, repeated fades compound and are not undoable without the original.

`sample crop START END [FADE]` keeps the half-open zero-based interval [START, END), shifts it to frame zero, and fills the rest of the fixed 8,192-frame buffer with digital zeros. Require 0 ≤ START < END ≤ 8,192 and 0 ≤ FADE ≤ floor((END−START)/2); omitted FADE is zero. Optional equal linear ramps are applied to the retained segment boundaries, even if its end is before the padding. A full-range crop without ramps is an exact no-op. Cropping does not change the buffer length, sample-position mapping or saved session. Use a separate slot/file for the edited take because discarded PCM is not recoverable from it. E.g. `capture-wav edit INPUT.wav NEW.wav "sample crop 512 4096 32"`. As with other edits, this is only accepted on a complete stopped/idle native take.


For choosing crop bounds, `capture-wav waveform INPUT.wav [START END]` prints up to 32 exact signed minimum/maximum bins (256 frames per bin for the full take). Zoom with any valid half-open frame interval; shorter than 32 frames produces one bin per frame. Non-divisible intervals use integer proportional boundaries that cover every frame once. The compact 17-character plot uses a fixed signed PCM16 scale, with the center axis at zero; it is a min/max envelope rather than a sample-accurate trace. The exact row bounds and extrema are printed separately. `take-shell ROOT 'sample load 1' drain 'waveform 512 4096'` exercises the same read-only native snapshot for the volatile take; only after draining the FIFO and stopping with a complete take. E.g. use the printed bounds with `capture-wav edit INPUT.wav NEW.wav "sample crop 512 4096 32"`. No file writes, playback change or extra PCM buffer. The native summary is caller-owned and bounded to 160 bytes; formatting is host-only.

Use the shared host inspector before and after editing:

```sh
make build/capture-wav
./build/capture-wav inspect build/takes/take1.wav
./build/capture-wav edit build/takes/take1.wav build/edited.wav 'sample trim' 'sample normalize 80' 'sample fade 64 128'
./build/capture-wav inspect build/edited.wav
```

`inspect` accepts only a canonical native take. It opens the file read-only; exact integer peak, sum, sum of squares, first/last samples, nonzero/full-scale counts (magnitude ≥32,767) and leading/trailing **digital** zeros are computed without touching the take. The host converts these to peak percentage/dBFS, RMS and signed DC mean; silence displays negative-infinity dBFS. These are sample-code statistics (not true peak, loudness, noise detection or acoustic level). `take-shell ... inspect` reports the same metrics via the native owner API when its FIFO is empty, slot operation finished and transport stopped/idle.

The `edit` command accepts only the existing `sample reverse/trim/rotate/normalize/fade` console commands, one quoted argument per edit. It reads the original via the owner controller, applies each actual native command, then exports and commits a different output through the existing no-replace filesystem transaction **only if every edit succeeded**. A rejected edit leaves no output stage. A storage failure follows the existing pending/recovery rules; the input and an existing destination are never overwritten. Import ordinary DAW WAV into the canonical format first if necessary. No file or statistics display command is enabled on physical hardware by this checkpoint.

For a reproducible dense workload with the real Player and an original locally captured/reversed take, run:

```sh
make sampler-rehearsal
# Optional longer run: 16–5167 whole blocks per section, 1–10 edited rounds.
python3 tools/sampler-rehearsal.py --blocks 2048 --rounds 3
```

The script uses a disposable local slot directory and reopens the take for each run. It schedules eight pads (four grain/four slice), two six-voice drones, 240 BPM, reverb and live position/level/cutoff edits. Each edited run measures two sections; identical runs must match PCM hashes, and an unedited control must match the first section but differ in the edited second section. It checks the actual configured active tracks, grain/slice modes, drone voice count, nonzero PCM, zero full-scale PCM16 samples and unchanged source slot. The quick 16-block variant also runs in `make test`.

`take-shell measure N` reports real wall-clock mean/p99/max for each native Player preparation + 256-frame render block on the host, quantized peak/PCM fingerprint and counts at/over the 8,707 µs goal and 11,609 µs block deadline (late is strictly greater than deadline, matching the existing target thresholds). Timing excludes UI, file I/O, hashing/reporting and speaker/queue waits; the host does not run in real time. These are **not** physical Cardputer speaker/DMA/FreeRTOS queue or underrun measurements. No target performance guarantee or acoustic level is inferred.

### Transactional take files (host only)

The capture tool stages each new take in a same-directory `NEW.wav.ls-pending/` folder. It exclusively creates `take.wav`, flushes and syncs it, reads back the exact bytes, and writes a versioned length/CRC-32 marker (`verified.bin`). Only validated bytes are atomically linked to the new destination; existing output files, symlinks or conflicting stages are not replaced. Normal success removes the staging folder. An interruption before verification does not create a final WAV.

If an operation was interrupted, first inspect the staging folder. With a complete verified stage, retry publication using:

```sh
./build/capture-wav recover build/take-import.wav
```

Recovery verifies both staged length and CRC against the canonical WAV, refuses unverified/truncated/corrupted stages, and never overwrites a conflicting destination. If publication already succeeded but cleanup was interrupted, the matching final WAV and marker permit cleanup without replacing the file. Unknown files in the staging folder block publication/cleanup. Incomplete or conflicting stages (including an empty leftover folder after cleanup) are left untouched for manual review. CRC detects accidental corruption, not malicious modification.

Run this on a trusted host filesystem supporting hard links and exclusive creation, such as Linux ext4. POSIX builds also sync parent directory entries; Windows uses file commit but directory durability and Windows operation are not qualified here. FAT/exFAT, SD-card removal and actual power loss are not covered by this host protocol. If the filesystem cannot publish a hard link, the validated stage remains pending rather than falling back to an unsafe overwrite or partial final file.

This is a host staging step. Device capture is still volatile; the [Cardputer ADV microSD](https://docs.m5stack.com/en/core/Cardputer-Adv#pinmap) path needs separate board verification before exposing writes. In particular, qualify absent/full/removed media and audio timing on the pinned library stack before enabling any export or import controls on the device.

## Offline simulator

After [setup](#development-loop), rebuild and test the standalone simulator. The Make targets select the project Python automatically. For direct npm commands, set `SEED_PYTHON` to the Python executable with Zig 0.15.2.

```sh
make check-simulator
SEED_PYTHON="$PWD/build/wasm/bin/python" npm --prefix simulator run check
```

Open `build/simulator.html` locally in Chrome or Chromium. The second command compares that file against a fresh build. CI uploads the tested HTML and its checksum as `littleseed-simulator`. [Panel snapshot and licenses](../simulator/vendor/adv-emu/) · [Pinned revision](../simulator/adv-emu.rev)

## Hosted simulator

[![Hosted simulator](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml)

[Studio online](https://mdmarinato.github.io/adv-emu/littleseed/) serves the [0.8.6 release bundle](https://github.com/mdmarinato/littleseed/releases/download/v0.8.6/simulator.html) from [CI run 50957745254](https://github.com/mdmarinato/littleseed/actions/runs/50957745254), deployed in [ADV-emu bf3d506](https://github.com/mdmarinato/adv-emu/commit/bf3d506028c6d29aa296af79f8268f2f94947171). The deployed HTML matched the offline release byte for byte. GitHub Pages serves the ADV-emu main branch. Changes here do not publish the site.

The [live check](../.github/workflows/live.yml) verifies the four offline release files against their published manifest and the online simulator against [its own checksum](../simulator/hosted.sha256). Follow these steps to update the online build.

1. Download `littleseed-simulator` from the selected passing CI run. Extract it and run `sha256sum -c simulator.sha256` in that directory.
2. Publish the verified HTML as `littleseed/index.html` in ADV-emu. Compare the deployed page with that build before changing the pin.
3. Copy the verified `simulator.sha256` to `simulator/hosted.sha256` here and update the two source links above. Keep the offline release manifest intact.

## Release package

The release workflow takes an existing draft tag and a successful named CI push or explicit dispatch run at that exact tagged commit (not a pull-request merge ref). It verifies the exact firmware, flash profile, simulator and demo artifact manifests from that run, checks the ZIP member names and content hashes, and uploads only `littleseed.bin`, `simulator.html`, `flash-profile.zip`, `demos.zip` and `SHA256SUMS.txt` to the rechecked draft. The checked-out native diagnostics version and its NUL-terminated literal in the actual application must match the numeric release tag; update the diagnostic label deliberately when staging a new version. The stock CI build also retains `firmware-provenance.json` in its firmware artifact (not a new public release asset): exact committed/copied native and factory source hashes, stock board settings, selected installed compiler/CLI/core hashes, observed clean M5 library tag/commit and metadata versions, cached archive digests when available, and application/bootloader/partition hashes. The packaging gate checks it against the selected source and artifacts. After a fresh local stock build, `python3 tools/firmware-provenance.py emit --output build/firmware-provenance.json` records the same evidence; pass `--arduino-cli` and the same explicit `--config-file` used for installation/compilation. CI sets absolute data/downloads/user directories in its ignored build configuration; CLI default-only configuration is not sufficient provenance. Missing cache archives are marked unavailable, not inferred. The M5Cardputer tag 1.2.0 has `library.properties` version 1.1.1 at the verified commit; the manifest records both. Publishing remains manual after the separate qualification and license checks. [Release workflow](../.github/workflows/release.yml)

### Endurance and level matching

Run `make soak` to synthesize an hour of 22,050 Hz mono audio offline with eight pad tracks, two six-voice drones and reverb. The test checks for nonfinite samples, levels above full scale, silent seconds, missing channels and stopped drones. It reports elapsed host time and object size. Measure DMA underruns, heap and real deadlines separately on the ADV.

After `make simulator`, run `node tools/audition.mjs` with FFmpeg on PATH. The tool measures four bars of each of the 60 variations with EBU R128. It writes 24-bit FLAC copies in `build/audition` at a target of −20 LUFS using a constant gain per file. The JSON report gives the original LUFS, true peak, applied gain, linear sample peak and largest adjacent sample change in either channel. Keep the source tempo and listen for harshness, bass balance and attack definition. No preset gains are changed.

The browser test simulates an input disappearing, reconnecting and disconnecting. It exercises pad notes, CC7, CC74 and transport and reports the time from a virtual CC7 event to the visible master control. This time includes browser automation overhead. Physical MIDI and audio latency require loopback measurements.

### Host command stack profile

For the command parser, run `g++ -std=c++17 -O2 -fstack-usage -c firmware/src/terminal.cpp -o build/parser-stack.o` after creating `build/`, then inspect `build/parser-stack.su`. Repeat with the same compiler and flags on a checkout of `82c8180`.

GCC 14.2.0 on x86-64 reported 6,256 bytes for `submitLine` before the split and 384 bytes after. Help, mixer inspection and transport commands do not enter the 6,208-byte arrangement frame. Staged commands may use both frames (6,592 bytes combined versus 6,256 before, excluding callees); this is not a reduction in worst-case stack or allocated task memory. The reported `Terminal::submit` entry frame remained 112 bytes. These are host compiler measurements, not measurements of ESP32-S3 high-water marks, latency or power.


### Shared native FIFO rehearsal (host only)

`native_fifo.h` defines the shared trivially-copyable console/session/take event envelope (264 bytes on the host, at most line capacity + 8), used by the existing firmware console/session request path and the host FIFO. Take tickets carry only an epoch; session and take streams are independent caller-owned buffers. Existing physical console and session operations still route to the owner; the firmware explicitly has no take event producer/dispatch, no SD storage and no RAM-bank enable switch. The target build/heap/timing has **not** been qualified.

A separate explicit host mode rehearses four no-overwrite volatile take slots and four volatile mix slots in the same four-event FIFO without any file storage. All state disappears on process exit. The RAM take bank holds four canonical WAV buffers (65,712 bytes), separate from the transfer buffer and session banks; this is a host model, not an ESP32 memory budget. Mix `save/load 1-4` use the real Session pack/save/load and Player clear operations, with UI preparation and publication outside the owner service (default hotkeys; no device keyboard/flash simulation). The two namespaces can use the same numeric slot without replacing one another.

```sh
make build/take-shell
./build/take-shell --ram 'preset acid' drain 'sample capture' drain 'render 8192' stop 'sample save 1' 'save 1' drain inspect 'sample reverse' 'sample save 2' drain 'load 1' 'sample load 1' drain inspect
```

Queue-full and retry/cancel use the same TakeSlots controller as file-backed host mode. Session messages report missing/busy/queue-full/failed without silently retrying. The host `tick`/ `drain` model is deterministic, not real FreeRTOS or speaker cadence. No physical take command, automatic mount, flash or device firmware release is enabled.


### Non-destructive sampler audition (host)

```sh
make build/take-preview
./build/take-preview build/takes/take1.wav build/grain-preview.wav grain
./build/take-preview build/takes/take1.wav build/chop-preview.wav slice 'sample crop 512 4096 32' 'sample normalize 80'
```

The preview tool imports the canonical take into a disposable engine through the existing controller and optionally applies the same explicit native take-edit grammar as `capture-wav edit` (reverse/rotate/trim/normalize/fade/crop/loop). It then plays the actual immutable sampler study D2 (grain) or D4 (slice) through host Player prepare/render for exactly 44,100 mono PCM16 frames at 22,050 Hz (2 seconds). The input, volatile live device state, factory presets and session files are untouched. The preview is regular listening WAV, **not** a canonical 8,192-frame take; it is not accepted by slot import. For an edited canonical take, use the existing `capture-wav edit` only after audition. Use waveform bounds to choose crops and preview both versions separately.

Only after input, all edits, and rendering succeed is a dedicated sibling `.ls-preview-pending` directory reserved. Its staged WAV is written exclusively, synced and byte-verified, then published using an atomic no-replace hard link on the host filesystem. Existing final files, symlinks and pending directories are never replaced. A failed write leaves no final output and retains the stage for explicit inspection; use another output filename to repeat a preview. No automatic recovery/cleanup of unknown stages or SD/FAT compatibility is claimed. Host-only; no target integration or physical playback changes.


### Baked loop selection (native, host-qualified)

`sample loop START END [XFADE]` replaces a complete stopped/idle volatile take with repeated copies of the selected half-open interval. For selection length L=END−START and crossfade N, require 0 ≤ START < END ≤ 8,192 and either N=0 (default) or 2 ≤ N ≤ floor(L/2). The baked period P=L−N, so every output frame i reads period frame i mod P. The first N frames blend original range tail at P+j into head at j with weight j/(N−1), using symmetric integer rounding. At the seam the preceding source frame P−1 joins P; the crossfade exits at the original head N−1 and continues at N. These are source-adjacent transitions, not a guarantee of perfectly inaudible clicks. For N=0 the interval is repeated exactly; a single-frame selection is valid without a fade. Full-range/no-fade is an exact no-op. The last 8,192-frame buffer may end in a partial period.

This is an explicit destructive PCM bake, **not** runtime loop-point metadata or a change to grain/slice playback, sampler size, session format, factory defaults or timing. It uses bounded in-place movement, blend and tiling, no extra PCM allocation or I/O. Save the original before editing. Use waveform to select coordinates, audition without writing a new take, then save only if desired:

```sh
make build/take-preview build/capture-wav
./build/take-preview INPUT.wav LOOP-AUDITION.wav grain 'sample loop 512 4096 32'
./build/capture-wav edit INPUT.wav LOOP-TAKE.wav 'sample loop 512 4096 32'
```
The 2-second preview is for listening (not a canonical take). The canonical edit retains exactly 8,192 PCM frames; both tools preserve existing destination/source files. Physical device timing remains unqualified.


### Matched A/B audition (host)

```sh
make build/take-preview
./build/take-preview INPUT.wav COMPARE.wav grain --ab 'sample loop 512 4096 32' 'sample normalize 80'
```

The opt-in `--ab` flag follows the grain/slice mode and requires at least one valid take edit. It writes a single regular listening WAV: original 44,100 frames (2 seconds), exactly 5,512 frames of digital silence (~250 ms), then edited 44,100 frames (2 seconds). At 22,050 Hz, total 93,712 frames (~4.25 seconds). Frame offsets are printed for precise comparisons: A=[0,44100), gap=[44100,49612), B=[49612,93712). Both sections come from independently fresh Terminal/Player instances and the same validated canonical source snapshot, using the same study/transport. No re-read of the input, level matching, automatic fades, effect tail from A, or DSP/preset changes between sections other than requested sample edits. A/B is an honest raw comparison: normalization may sound louder; the boundary to silence is not crossfaded. The default two-second single-preview mode is unchanged.

No source mutation, no output opened before every edit and both renders succeed. The same exclusive, byte-verified no-replace staging applies to the larger A/B output; a failed write even in the second section cannot publish a partial comparison. Use a new filename (not a canonical take or device slot) for each comparison; `capture-wav edit` remains the path to save an approved edited canonical take.


A/B mode also prints read-only measurement lines after successful publication: `ab-a` and `ab-b` report signed PCM peak code, sample peak/RMS dBFS, exact sum of squares and full-scale count (absolute code ≥32767); `ab-diff` reports the number of changed aligned frames, peak and RMS of B−A (codes, not a clipped PCM difference), exact squared difference energy, and `rms_delta_db` (10 log10(sum B² / sum A²)). The silent separator is excluded. Both-silent gain is undefined; if just A or B is silent, the delta is +inf or −inf respectively. These are digital sample-code measurements from the actual rendered WAV, not loudness, true peak, quality scoring, clipping prediction or perceptual similarity. No automatic gain, level matching, or WAV processing is performed; a zero difference means the two sections are exactly identical.


### Read-only cut point suggestions (host)

```sh
make build/capture-wav build/take-shell
./build/capture-wav cutpoints INPUT.wav 512 4096 64
./build/take-shell ROOT 'sample load 1' drain 'cutpoints 512 4096 64'
```

Select a rough [START,END) interval from the waveform. `cutpoints` searches at most RADIUS frames on either side (0–512, default 64) for a sign change or exact digital zero at a sample boundary. For the start it examines the first retained sample (after boundary); for the end it examines the last retained sample (before boundary). It picks the smallest absolute retained sample among qualifying crossings, then nearest displacement, then lower frame. The two candidate ranges are separated at the original midpoint so the result never inverts or collapses a valid selection. At frame 0 or 8,192 an outer edge qualifies only if its actual PCM endpoint is zero, not because outside-buffer display silence is zero. With no crossing the requested point is retained and crossing=0. Exact requested/suggested frame, shift, crossing flag, adjacent PCM codes, retained code and radius are printed. This is a bounded discrete suggestion, not interpolation or a guarantee of an inaudible edit; choose the suggested bounds or keep the original and audition before saving.

No cut is applied automatically. Pass suggested coordinates to `sample crop START END [FADE]` / `sample loop START END [XFADE]` in the preview or canonical edit commands. The native owner snapshot is caller-owned and guarded against active/paused/incomplete/builtin/wrong-rate/invalid access. Host file inspection is read-only; host FIFO inspection requires a drained queue and a completed stopped take. No physical UI, SD or transport changes.


### Persistent source-bound chop maps (host)

```sh
make build/take-chops
./build/take-chops grid INPUT.wav BANK.chops 0 8192 4
./build/take-chops create INPUT.wav MANUAL.chops 512 1024 2050 3072 4096 8192
./build/take-chops list INPUT.wav BANK.chops
./build/take-chops export INPUT.wav BANK.chops 2 CHOP-2.wav 32
./build/take-preview CHOP-2.wav AUDITION.wav slice
```

Chop maps are separate immutable, host-only sidecars with one to eight ordered nonoverlapping half-open regions (gaps are allowed). Grid divides a selected interval into 1–8 contiguous bins by integer proportional boundaries; each is nonempty and every frame is covered exactly once. Manual bounds may be chosen from waveform/cutpoint inspection. Source is the validated canonical take (8,192 frames, 22,050 Hz). Map binds to the CRC32/ISO-HDLC of all source WAV bytes; identical copies may be reused, changed takes and damaged or mismatched records reject. CRC detects accidental changes, not cryptographic identity/authentication.

V1 fixed 52-byte little-endian record: 8-byte magic `LSCHOP01`, 4-byte source CRC, 1-byte count, 3 zero reserved bytes, eight 4-byte region entries (uint16 start/end; unused zero), then 4-byte record CRC over the preceding 48 bytes. Maps are never modified in place. New map publication stages exclusively in `.ls-chops-pending/map.bin`, syncs and byte-verifies the record, then uses no-replace hard-link publication. Incomplete/conflicting stages are kept for explicit inspection; no automatic recovery or SD/FAT implementation.

`list` prints exact bound markers. `export` validates the source/map, uses the real native stopped-engine crop command for the selected 1-based slot with optional symmetric edge fade (default zero), and saves a new canonical 8,192-frame zero-padded take through existing controller/transaction. The source, map, existing output and other chops are never overwritten. No live slice-address metadata, session format or target/hardware changes. Use another output file to edit, preview or load a chop into the existing sampler workflow.


### Chop audition and bank reel (host)

```sh
make build/take-chops
./build/take-chops audition INPUT.wav BANK.chops 2 CHOP-AUDITION.wav grain 32
./build/take-chops reel INPUT.wav BANK.chops BANK-AUDITION.wav slice 32
```

`audition` plays one selected 1-based chop through the real D2 (grain) or D4 (slice) study, without writing an intermediate canonical take. `reel` auditions every marker in order. Both validate the same canonical input snapshot and source-bound sidecar once, apply the real stopped owner crop command with optional common edge fade (default 0), then launch a fresh Terminal/Player per section. All requested fades are validated before rendering: a common fade that exceeds half any region rejects the entire reel. Each section is exactly 44,100 frames at 22,050 Hz mono PCM16 (2 seconds), and a reel with N entries inserts 5,512 digital zero frames (~250 ms) between adjacent sections, no final separator. The single-entry reel equals a single-chop audition. Printed manifest gives each marker's source frame range and exact half-open output frame range; no gain normalization, effect state carryover or automatic click smoothing. Listening WAVs are not loadable canonical takes.

The shared host `take-audition.h` renderer and staged no-replace publisher are also used by the existing `take-preview` and A/B commands, preserving normal output bytes. Reel buffers are host heap scratch only; no firmware PCM/session or renderer state changes. Existing destinations and stage conflicts are preserved, short writes (including later reel sections) leave no partial final. If a chop is approved, use `take-chops export` to get its separate canonical take. No device storage, flash, target compile or live slice routing.

### Native owner queue concurrency and compile-only toolchain

The portable `NativeQueue<4>` used by host `take-shell` is a single-producer/single-consumer ring with four usable 264-byte typed events and one spare slot, lock-free uint32 indices and acquire/release publication. Push/pop are bounded and nonblocking; the consumer alone owns pop/empty and the producer alone owns push. It does not pass PCM or session bytes. The real firmware still uses its FreeRTOS queue and does not enable take routing. The concurrent host test exercises 100,000 ordered mixed event copies plus 300 rounds of actual UI/audio owner transfer: full-queue retry, session save/load ACK, sample reversal/export, cancel-before-claim and stale ticket reuse, with storage assertions on the UI thread. This is a host ownership test, not physical timing or queue qualification.

The repository CI pins Arduino CLI 1.4.1, Espressif Arduino core 3.3.10 and the M5GFX 0.2.21 / M5Unified 0.2.11 / M5Cardputer 1.2.0 tags. A no-device compile can use an isolated, untracked build directory and the official [Arduino CLI releases](https://github.com/arduino/arduino-cli/releases/tag/v1.4.1) checksum file; verify the downloaded archive before extracting. Official [Arduino CLI installation](https://docs.arduino.cc/arduino-cli/installation), [core installation](https://docs.arduino.cc/arduino-cli/commands-reference/arduino-cli_core_install), [compile command](https://docs.arduino.cc/arduino-cli/commands-reference/arduino-cli_compile) and [Espressif installation](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html) document this path. Configure CLI data/download/user paths under `build/toolchain` (avoid a read-only home). On a network requiring a proxy, use the CLI's network proxy setting from the environment; do not store credentials in the repository. The pinned core installation may require several GB of local cache. Use `--config-file` on every isolated CLI call, including version.

```sh
# CLI, core and libraries installed at the pinned versions from CI:
ARDUINO_CLI="$PWD/build/toolchain/bin/arduino-cli" SEED_BUILD_JOBS=4 \
  ./tools/build-arduino.sh --config-file "$PWD/build/toolchain/arduino-cli.yaml" \
    --libraries "$PWD/build/libraries"
```

For a non-overwriting qualification of multiple profiles from one exact local commit, use `python3 tools/qualify-profiles.py --source $(git rev-parse HEAD) --output NEW-DIRECTORY --libraries /path/to/libraries --profile stock --profile ble-only --profile usb-only --profile sd-rtos --profile slot-info` (append `--arduino-cli` and `--config-file` for the configured toolchain if needed). Each selected fixed profile gets a fresh archive of the committed build inputs, separate source/build/log and distinctly named diagnostic artifacts; they are never combined. The runner checks the pinned tools and library sources, actual compiled sketch/FQBN/defines, unchanged partition limit, program/static-global report, app/bootloader/partition digests and expected/foreign diagnostic literals. `report.json` records the exact SHA and compile-only pass or refusal for every attempted profile. Outputs are local qualification evidence, not published firmware; the separate stock CI provenance/release gate and physical checks remain required.

This script is compile-only: it emits local application and flash-profile binaries but never uploads. Do not flash based on compilation alone. Per the official [M5Stack Cardputer-ADV pin map](https://docs.m5stack.com/en/core/Cardputer-Adv#pinmap), device microSD uses CS GPIO12, MOSI GPIO14, CLK GPIO40 and MISO GPIO39, with SPI signal sharing on Cap-Bus. Any future SD test needs explicit pin selection (generic ESP32-S3 board defaults are not sufficient), no auto-format, read-only mount first and hardware-specific heap/timing qualification; no physical Take/SD route has been enabled.

### Compile-gated ADV SD application read probe (not a device qualification)

A separate experimental `SEED_SD_READ_PROBE` build exposes `sample sdcheck 1-4` only after startup, on a detected real Cardputer ADV, with a stopped/unpaused screen snapshot and empty command queue. It is explicitly invoked on the UI task; no mount at boot, no owner event, no live take/session mutation, no NVS/SD writer. Default builds omit the probe. The fixed paths are `/littleseed/take1.wav` through `/littleseed/take4.wav`; no arbitrary user path or traversal. The portable ReadOnlyTakeBank contract validates length, exact complete read, end position and canonical WAV header without allocating a second sampler; failed reads never reach owner, and write always returns Unavailable. The storage interfaces and TakeBuffer are isolated from the atomic TakeMailbox in take_storage.h. During the first real ESP32-S3 probe compile, the pinned Xtensa compiler failed the mailbox's std::atomic<uint32_t>::is_always_lock_free assertion. That guard is deliberately unchanged; the probe needs no owner mailbox. Physical take transfers require a separately qualified synchronization design (e.g. RTOS-owned handoff), not weakening this assertion.

The experimental adapter checks internal free heap and largest block before reserving one 16,428-byte caller WAV buffer (24 KiB advisory total reserve), rejects an already-mounted global SD, then opens a local FSPI instance with explicit ADV pins CLK40/MISO39/MOSI14/CS12. It mounts at conservative 4 MHz with one open file and `format_if_empty=false`, opens only `FILE_READ` with create=false, closes/unmounts and frees the buffer. Pinned M5GFX 0.2.21 configures Cardputer/ADV LCD on SPI3_HOST (GPIO33–37); Arduino ESP32-S3 core 3.3.10 maps FSPI to SPI2, and M5Unified 0.2.11 confirms the ADV SD pin table. Generic board defaults SS10/MOSI11/MISO13/SCK12 are wrong for ADV; shared Cap-Bus SPI40/14/39 means a physical check must not use attached Cap modules (consult [official pin map](https://docs.m5stack.com/en/core/Cardputer-Adv#pinmap), power off before removing a Cap). No detected conflict on these pinned source definitions, not a hardware contention test.

**Important distinction:** Arduino's SD.begin in core 3.3.10 uses FAT mount and registers a disk-write callback; false disables the formatting path but does not enforce a truly block-write-protected mount. This is an **application read-only** probe with no writer, not a guarantee that the filesystem/medium cannot be written. Physical block read-only mount/write-protect and timing/heap behavior remain unqualified. Do not run on the user's media or flash based on this compile check.

To compile without hardware (isolated toolchain configured as above):

```sh
ARDUINO_CLI="$PWD/build/toolchain/bin/arduino-cli" SEED_BUILD_JOBS=4 \
  ./tools/build-arduino.sh --config-file "$PWD/build/toolchain/arduino-cli.yaml" \
    --libraries "$PWD/build/libraries" \
    --build-property compiler.cpp.extra_flags=-DSEED_SD_READ_PROBE
```

Keep this artifact distinctly labeled experimental; `sample sdcheck` never imports a take, and physical `sample load/save` routing remains disabled. Host contract tests exercise fixed paths/pins, malformed length/header, short reads, changed length/non-EOF, failures, close, exact buffer transfer via mock TakeSlots, and no writer.

### Compile-gated RTOS-owned RAM take handoff

The pinned Xtensa compiler cannot guarantee the old C++ atomic mailbox's lock-free requirement. The separate `queued_take.h` protocol therefore uses only the existing typed command FIFO and a one-entry acknowledgment FIFO for cross-task ownership, without weakening the old guard. Distinct TakeImport/TakeExport tags carry a monotonic nonzero epoch; the caller-owned buffer itself has fixed lifetime, and its pointer/PCM never travels in a queue record. UI admits a single request using nonblocking send. On a full queue it retains ownership; after acceptance it must not access or reuse the buffer until a matching epoch + kind ACK. Owner alone services the request in the existing between-block command loop, rejects stale/duplicate epochs, calls native guarded import/export, and sends a small outcome ACK with zero wait. No storage, allocations, polling, waiting, per-sample callback or C++ atomic state is needed in this protocol. An unexpected failed ACK or mismatched ACK leaves the UI pending (fail closed); no timeout releases the buffer. FreeRTOS queue operations are the synchronization boundary, not assumed lock-free atomics. The official [xQueueSendToBack](https://orgwww.freertos.org/Documentation/02-Kernel/04-API-references/06-Queues/05-xQueueSendToBack) and [xQueueReceive](https://centre.freertos.org/Documentation/02-Kernel/04-API-references/06-Queues/09-xQueueReceive) references describe copied queue records and immediate return on full/empty with zero wait.

A separate `SEED_RTOS_TAKE_PROBE` compile flag exposes a **single volatile RAM snapshot** through explicit UI commands:

- `sample ram save`: snapshot a completed stopped take to the fixed 16,428-byte RAM buffer. Cannot replace an existing snapshot.
- `sample ram load`: restore that RAM snapshot only while owner allows it.
- `sample ram status`: empty/saved/waiting.
- `sample ram cancel`: once admitted, import cannot be rolled back; report actual completion. Export is discarded after its ACK; it does not release the buffer early.
- `sample ram discard`: explicitly invalidate the saved snapshot when idle; never during loan.

The optional build reserves one static caller-owned buffer and tiny UI/owner metadata (no runtime storage allocation); default build omits both. Snapshot is lost on reset. No SD/NVS take writer, no automatic sample load, and no change to existing session storage or factory playback. There is deliberately no early-cancel promise once a request entered the FIFO; an explicit separate synchronization mechanism would be needed to add that safely.

Compile without hardware:

```sh
ARDUINO_CLI="$PWD/build/toolchain/bin/arduino-cli" SEED_BUILD_JOBS=4 \
  ./tools/build-arduino.sh --config-file "$PWD/build/toolchain/arduino-cli.yaml" \
    --libraries "$PWD/build/libraries" \
    --build-property compiler.cpp.extra_flags=-DSEED_RTOS_TAKE_PROBE
```

Compile-only and host SPSC/ACK concurrency tests do not qualify target timing, actual RAM headroom, FreeRTOS runtime scheduling or physical audio. Keep the experimental artifact distinctly labeled; no flash based on compilation alone.

### Combined SD app-read-only → RTOS owner import (experimental)

With **both** `SEED_SD_READ_PROBE` and `SEED_RTOS_TAKE_PROBE` defined, an explicit UI `sample sdload 1-4` is available on detected ADV after startup and the same stopped/empty-queue advisory check as sdcheck. The UI and owner are bound to the *same* permanent caller-owned 16,428-byte RAM buffer. Before opening a file, the UI refuses active handoff or an existing snapshot (explicit `sample ram discard` first). The shared read-only target function performs guarded heap/mount admission, reads exactly a canonical take from the fixed slot path into that buffer, then closes/unmounts/releases SPI before returning. It does not allocate another PCM buffer, format, create or write a file. A failed/partial/malformed read produces no valid RAM snapshot or owner event. An additional canonical header check precedes loan even if the backend erroneously reported success.

On complete read, the bytes become a valid volatile RAM snapshot and the existing RTOS queue/ACK import is requested. A full FIFO keeps that snapshot and reports `SD staged. Use sample ram load`; retry uses exactly the already-read bytes without touching SD again. If the transport is busy when the owner receives the event, the real engine guard rejects the import and preserves the RAM snapshot for later retry. Once accepted, the UI must wait for matching ACK (no timeout reuse/rollback); late load cancellation reports the actual result. Existing `sample ram save` cannot overwrite this snapshot and discard is explicit/idle-only. The stock build has no SD/RTOS route; the SD-only build's sdload command reports that the RAM probe is required and never mounts on that command.

This is still **application-read-only**: Arduino SD.begin uses a FAT mount with a disk-write callback; false disables auto-format but does not enforce block-level read-only. No physical SD, flash, target writer, automatic mount or runtime qualification. Preserve the user's media and verify actual write protection/Cap-Bus/heap/latency separately before device testing. The real board must not have conflicting Cap modules attached.

Compile-only combined build:

```sh
ARDUINO_CLI="$PWD/build/toolchain/bin/arduino-cli" SEED_BUILD_JOBS=4 \
  ./tools/build-arduino.sh --config-file "$PWD/build/toolchain/arduino-cli.yaml" \
    --libraries "$PWD/build/libraries" \
    --build-property 'compiler.cpp.extra_flags=-DSEED_SD_READ_PROBE -DSEED_RTOS_TAKE_PROBE'
```

Host tests exercise the actual stopped owner import and ACK path from read-only mock files, including short/invalid reads, existing/busy no-open, queue-full staging with changed source before retry, owner transport rejection, exact stored bytes, and concurrent UI/owner handoff. This does not establish physical FreeRTOS queue timing or FAT write protection.

### Native read-only take browser and visual preview (experimental)

In the SD probe build, explicit `sample sdlist` opens one app-read-only mount and scans the four fixed slots with a single temporary 16,428-byte scratch buffer, then closes/unmounts and keeps only bounded metadata. Each slot records the actual read/validation status (valid, missing, invalid WAV, unavailable or read error). A valid canonical take's exact signed min/max over 16 bins of 512 frames each, sample peak and nonzero count are calculated directly from PCM16 bytes. No second Sampler, live engine mutation or audio playback/preview. Failed slots show no waveform and never reuse prior slot metadata. The combined build also refuses SD operations while the RAM caller buffer is loaned. The existing RAM snapshot is not overwritten by listing.

`sample ram view` in the RTOS probe build inspects the existing valid RAM snapshot **only while no owner loan is active**; no queue request, allocation, storage or playback. Both commands open the same small native visual browser page (one page per SD slot, one for RAM). Use 1–4 or Fn+;/. to choose a slot, Backspace to exit. The fixed-scale signed envelope is visual information, not a sample-accurate trace or loudness measure. Tab on a valid entry drafts `sample sdload N` (combined build only) or `sample ram load` into the console. It does **not** mount, enqueue, load or confirm anything; press Enter separately to run the explicit command. Invalid/missing slots or SD-only mode cannot draft an SD load. SD preview data is a snapshot of the earlier scan; sdload always opens and validates the actual current file again. RAM overwrite/discard and owner ACK guards remain unchanged.

No automatic mount, format, writer, physical SD access, audio audition, or firmware deployment. As before Arduino FAT mounting is not truly block-write protected; this is app-read-only and physical write protection/runtime heap/latency are unqualified. Stock builds exclude browser UI and buffers. Host tests independently verify exact signed extrema/zero bins, slot status and close discipline, no storage operation during navigation/draft, actual selected-slot import PCM and idle/busy RAM inspection.

### Experimental take diagnostics for future bench measurements

`sample diag` in either experimental probe opens a read-only three-page diagnostics view; Fn+;/. changes page and Backspace exits. It does not mount SD, enqueue owner work or run a benchmark. The page snapshots internal heap on explicit open; counters accumulate only from real operations since boot.

- **Queue/owner**: accepted request, queue-full, matching ACK and stale/malformed ACK counters; last/max owner import/export validation-and-copy microseconds measured around the real owner call (before ACK send), last/max UI request-to-consumed-ACK roundtrip microseconds, and outstanding epoch/pending age at diagnostic open. Roundtrip includes queue scheduling, owner work and UI polling; it is *not* exact queue wait or callback latency. An unexpected lost ACK still leaves the UI loan pending, visible via pending age. No timeout releases the buffer.
- **SD**: count, last action (check/list/load), actual result, last/max elapsed milliseconds of the explicit UI operation including mount/read/close/unmount/scratch and metadata work, before/after internal free heap and largest block in KiB. Only invoked operations are timed; busy/occupied/invalid commands rejected before a read callback produce no SD measurement. Successful catalogue scan means the scan completed, not that all slots are valid. Historical minimum is captured before/after and current minimum shown on heap page. No measurement is fabricated when no operation ran.
- **Internal heap**: actual current free bytes, largest free block and historical minimum from ESP heap-cap APIs sampled on the UI task at diagnostic open, not on audio owner. Combined static compile footprint is separate from real runtime heap.

The owner adds only two clock reads around a valid bounded native take transfer and returns elapsed time in the 16-byte ACK. No heap, I/O, queue polling or additional wait in the owner. Old stock audio stats and stock build are unchanged. UI measures with unsigned wrap-safe microsecond subtraction (intervals shorter than one 32-bit clock wrap; counters saturate), and tests use synthetic wrap cases plus actual host Player queue/ACK timestamps. Host timing is not ESP32-S3 performance evidence. Target builds remain compile-only; no physical SD/flash/audio timing/heap qualification, no writer or protected-mount guarantee. Use these pages in a future explicitly authorized device bench session, not as a substitute for measured hardware results.

### SD save admission (experimental, writer still disabled)

`sample sdplan 1-4` is available only in the SD probe, on the same real-ADV/stopped/empty-queue guard as sdcheck (and no outstanding RAM loan in the combined build). It performs one explicit app-read-only mount, checks the existing `/littleseed` directory, fixed final `takeN.wav` and reserved `takeN.tmp` staging names via POSIX stat, and unmounts. Missing is specifically ENOENT; other errors are unknown. A non-regular final (including a directory) blocks use; any staging entry blocks for manual review. “SD clear; writer disabled” only reports an observed vacant namespace, **not** free space, writability, permission to save, a reservation or durability. No snapshot is required or touched; no mkdir, creation, rename, deletion, recovery, allocation of take PCM, owner event or write command exists in the target route. FAT mount remains not block-write protected.

Pinned core evidence (Arduino ESP32 3.3.10 / ESP-IDF 5.5.4, ESP32-S3):
- Installed `libraries/FS/src/FS.h` defines FILE_WRITE as "w"; `vfs_api.cpp` calls fopen and passes Arduino rename to ::rename. The boolean create argument is **not** exclusive creation. Do not use FILE_WRITE/exists as a no-overwrite protocol.
- Inspected the exact installed `esp32s3-libs/3.3.10/lib/libfatfs.a`, SHA256 `8ae6afc25fb5b6f24da6112a1132e33c5f05522224504092823810e47c178317`, via pinned `xtensa-esp32s3-elf-objdump -dr`. In vfs_fat_open, flags 0xA00 (newlib O_CREAT=0x200 + O_EXCL=0x800) take the FA_CREATE_NEW=4 branch; 0x600 (O_CREAT+O_TRUNC) takes FA_CREATE_ALWAYS=8. vfs_fat_rename calls f_rename under its lock, without unlinking the destination. f_rename checks destination path; a distinct existing entry returns FR_EXIST=8 (same-entry rename is a special case); on FR_NO_FILE=4 it registers destination, removes source, then calls sync_fs. These are exact static observations of the pinned binary, not a guarantee on other builds, and **not evidence of power-loss atomicity**, durable close/readback, media integrity or exclusive access.
- Candidate host-only protocol in take_save_plan.h: validate canonical input; stat existing directory/final/stage; create stage exclusively, requiring complete write/flush/close success; exact byte readback; rename no-replace; verify final byte-for-byte and stage absent. A race, short/ambiguous write, readback failure or uncertain rename leaves staging/final for manual review (Pending); failure after successful rename is PublishedPending. No automatic retry or cleanup, and no input mutation. The abstract backend deliberately has no delete or overwrite method. Its mock is not a device filesystem implementation. Backend must distinguish uncertain creation from conflict, and never retain caller input.
- A future target writer requires separately implemented POSIX open/write/fsync/close with observed errors, bounded readback, rechecking actual core/driver semantics, plus author-approved expendable media, power-cut and corruption tests, physical bus/heap/audio qualification and recovery design. No physical writer is compiled here.

### Non-destructive RAM crop plan

In the RTOS probe, first obtain an idle RAM snapshot with `sample ram save` (completed stopped native capture) or the combined SD staging/load workflow. Enter `sample ram crop START END FADE` (0-based inclusive start, exclusive end, 0–8192; symmetric fade in frames, at most half the retained segment; all three arguments required). This selects a **virtual**, single crop plan over the original snapshot; changing it replaces the plan rather than compounding edits. No audio-owner event, sample mutation or SD operation happens at selection. `sample ram view` shows the exact prospective peak, nonzero count and 16 signed envelope bins with CUT title; `sample ram status` indicates a crop plan. `sample ram original` selects the unmodified snapshot at any idle time, without undoing already loaded engine PCM.

Only separate explicit `sample ram load` (or Tab drafting it in the visual browser followed by Enter) sends the selected plan with the existing typed import event, by value in the fixed payload, same queue size/ACK epoch and single buffer loan. The owner validates the canonical source and region before mutation, then imports the cropped/faded/padded PCM directly into its stopped sampler via the same integer frame mapping as preview. No second PCM buffer, storage, session/preset changes, or audio playback triggered by selection. Source RAM WAV remains byte-identical, and SD source is never written. Repeated load uses the same source/plan, and selecting original then loading restores original PCM. Editing and preview are refused while an ACK is pending; queue full and owner Busy preserve plan and source. Discard/new snapshot resets selection. Existing import cancellation is still too late after queue admission. The stock firmware does not expose this workflow; no target timing claim, physical media, writer or flash.

### Non-destructive RAM loop plan

`sample ram loop START END CROSSFADE` selects one immutable loop plan over the idle RAM snapshot (same zero-based half-open region as crop). Crossfade is zero for exact repetition, or 2 through half the region length; one frame and oversized fades are rejected. For nonzero crossfade the period is region length minus crossfade; the first crossfade frames blend the tail into the head with the same signed rounded convex combination as the legacy owner-side `sample loop` edit, rather than fading to silence. The complete 8,192-frame take repeats that period, truncating only the final repetition as necessary.

The existing crop command and loop command replace one another; neither compounds previous edits, mutates PCM, queues playback or changes storage. `sample ram view` reports prospective exact peak/nonzero/envelope under LOOP title; status indicates the loop plan, and separate `sample ram load` confirms the planned owner import. The 8-byte typed plan is sent by value in the existing event payload; owner rejects unknown mode or invalid region before changing its sampler, computes the first blended period directly from immutable WAV, and repeats already-written owner PCM without a second buffer or repeated crossfade computation. Queue/ACK size unchanged. Preview and import share the integer frame mapping. `sample ram original`, then load, restores byte-identical original; Busy, queue full, missing ACK and cancellation retain the existing ownership guards. No SD write or physical timing claim; experimental RTOS probe only.

### Non-destructive RAM peak gain

`sample ram normalize PERCENT` (explicit integer 1–100) selects a virtual normalization plan over the idle original WAV. The target code is rounded (32767 × percent + 50)/100, scaling every signed PCM code by measured absolute peak with the same rounded integer magnitude mapping as legacy `sample normalize`. Negative full-scale -32768 is handled without overflow, zero stays zero, and attenuation is supported. Silent sources and gains greater than 16× are rejected **before** selecting a new plan, preserving the previous selection; exact 16× is valid. This is peak level, not loudness, compression or noise removal.

The gain selection replaces crop/loop selection, not a chain. `sample ram view` shows GAIN with exact prospective peak/nonzero and signed waveform; status indicates the gain plan. Separate `sample ram load` confirms it. Owner independently scans original canonical WAV to derive peak and revalidate the 16× cap and mode fields before any sampler write. The by-value plan contains only percent/mode and zero region fields, no trusted UI-provided gain or sample pointer; preview and owner share the rounded mapping. Two bounded PCM passes when computing/loading gain, no sample-proportional allocation or extra PCM storage, no owner storage I/O. Original RAM and SD sources remain untouched, original + load recovers the initial take. Existing guard/ACK ownership, queue size, and stock exclusion remain; physical timing and any SD writer are not qualified.

### Live owner waveform snapshot

`sample live view` in the RTOS probe requests a one-shot read-only inspection of the actual owner sampler, independent of RAM snapshot contents and edit plan. It is a typed `TakeInspect` request in the same FIFO as console/transfer/session operations. Owner verifies native rate and stopped/unpaused completed capture, then scans exactly 8,192 signed PCM frames once into a bounded 16-bin min/max envelope, peak and nonzero count using the same accumulator as WAV preview. No PCM copy or loan, session/preset mutation, heap allocation, wait, storage I/O, playback or periodic polling. Failure returns status without replacing the existing metadata. Owner sends by value in a separate nonblocking length-one FreeRTOS ACK queue (bounded ≤84 bytes), with independent one-flight epoch and matching-kind validation. A RAM transfer and inspection can be queued in order; inspection never accesses the loaned caller buffer. A missing/corrupt ACK fails closed for that inspection path, never silently releases a RAM loan.

UI renders a LIVE snapshot only if still waiting when its matching ACK arrives; later console action dismisses the pending display. The LIVE page is a read-only point-in-time snapshot, does not draft a load or continuously refresh. Exit with Backspace, explicitly request again after changes. Running/paused or incomplete capture are rejected; it is not a live oscillograph while playing. Stock firmware excludes route, ACK queue and display feedback; no physical runtime/latency/heap qualification or deployment.

### RAM visual cut selection

`sample ram select` opens SEL on an idle original RAM snapshot (use `sample ram original` first if a crop/loop/gain plan is selected). The 16-bin envelope remains the original WAV. Left/right move the requested start boundary one bin (512 frames), up/down expand/contract the requested end. Start/end stay ordered, at least one bin apart. Yellow/cyan lines show the **snapped exact frame** positions, numeric labels show half-open range and Z marks a genuine sign-change or zero boundary. Each boundary searches ±64 frames without crossing the region midpoint: smallest retained-side magnitude, then nearest requested boundary, then smaller frame. If no crossing qualifies, keep the requested boundary; outside-buffer silence is never invented as a crossing. The scan reads caller-owned canonical WAV only while idle, with no sampler copy, engine event or storage traffic.

Enter on SEL drafts `sample ram crop START END 8` into the console (fade capped to half the region); Backspace exits, Tab never drafts a load from SEL. Press Enter separately to select that virtual crop, then use `sample ram view` and explicit `sample ram load` to apply. Movement or draft alone does not select or change PCM. A conservative original-view ticket binds selection to current original snapshot: any RAM queue attempt, loan, discard/new snapshot invalidates it, and a non-original plan disables it; reopen selection rather than use stale coordinates. Source WAV and SD remain byte-unchanged. Current target keys/display untested physically; stock has no native selector route.

### RAM selection zoom and loop drafting

On SEL, digits **1 / 2 / 3** select overview, detail, exact mode. Overview advances requested endpoints 512 frames with ±64 zero-crossing search; detail advances 64 frames with ±8 search while showing a 1,024-frame, 32-bin signed waveform window; exact advances one frame with radius zero in a 128-frame, 32-bin window (four frames per bin). Exact never snaps elsewhere. Left/right still move start, up/down move end; zoom follows the last moved boundary. Switching resolution anchors both currently displayed frame positions without jumping. A move keeps the opposite displayed boundary fixed, clamps to ordered nonempty region and never invents PCM; numerics remain exact even when the other marker lies outside the zoom. Zoom is signed min/max metadata rather than individual trace; direct canonical WAV scan, bounded window only, no extra PCM array or owner event.

Enter drafts a crop as before. **Tab now drafts `sample ram loop START END CROSSFADE`** from the selected exact frames, using 8-frame crossfade or capped half-length, except half=1 becomes zero (one-frame overlap is invalid); a one-frame range is a valid zero-overlap repeated loop. Both drafts only write console text. Enter separately selects virtual plan, preview with `sample ram view`, separate `sample ram load` applies it. Backspace exits. Stale ticket, owner loan, wrong plan and changed snapshot block movement, zoom and draft; source WAV and SD remain immutable. Existing stock rendering/presets unchanged; physical key/display timing unqualified.

### Live cutpoint inspection

`sample live cut START END RADIUS` is the read-only precision query for the actual stopped, completed native owner take (not saved RAM). All three integers required; half-open 0≤start<end≤8192, radius 0..512. The same live metadata FIFO/one-flight epoch and one-entry ACK queue services distinct typed TakeCutInspect events with a small by-value query. Owner revalidates the bounds, native rate, stopped/unpaused/capture guard, then uses existing exact cutpoint algorithm: search each endpoint within radius and its midpoint half, sign change/zero only, minimum retained-side magnitude, nearest distance, smaller index ties; no crossing means requested point unchanged. A bounded query reads canonical owner PCM, returns only requested/snapped frames, adjacent signed codes, crossing flags and radius. UI verifies kind/epoch, echoed query, bounds/distances, fallback and crossing consistency before accepting. No extra PCM buffer, heap/waits/storage in owner, auto edit, audio playback or direct cross-thread sampler access.

LIVE CUT page shows exact request → result, before/after PCM codes, Z marker and radius. Read-only view (Enter/Tab do not draft an engine edit), Backspace exits. To apply safely use original immutable RAM selector workflow, not a stale live inspection. A later explicit command dismisses pending display; matching RAM/session completions still collect/finish normally but no longer overwrite a newer waiting/live page in the UI. Older acknowledgments retain their normal ownership/diagnostics, only presentation precedence changes. Stock excludes this command/feedback, no physical runtime/timing/SD writer or flash.

### Asynchronous take/session outcome arbitration

The RTOS probe uses a small UI-only foreground/ledger model for RAM transfer, live inspection and existing session operation. Successful admission binds the channel's pending ticket to current presentation intent; a new command, deliberate key press/stop or draft dismisses the old foreground (key release alone does not). RAM `sample ram status` while waiting, or explicit cancellation of its outstanding transfer, can re-adopt that ticket. A duplicate live request while pending is reported as pending rather than pretending the earlier result belongs to the new request. Each controller still validates/collects its own ACK before the presentation model sees it; session finish remains in UI storage path with existing one-flight untagged bool ACK.

Only a matching **current foreground** completion can update the console/page or clear the current busy feedback. Older completions still return buffer ownership, finish session storage and update diagnostics; their actual verified terminal result is retained in the per-channel ledger, not an unseen queue. Wrong/stale tickets never overwrite it. Matching non-released protocol fault may report on foreground without clearing ticket/last verified outcome. `sample outcomes` opens a read-only page showing last completed RAM/LIVE/SESSION status, plus pending indicator for each; Backspace exits; no owner event or retry. A newer page or draft no longer gets replaced by an unrelated completion regardless of ACK arrival order. Stock excludes arbiter/outcomes UI; physical keys/display remain untested.

### Live inspection service and latency diagnostics

The RTOS probe adds a fourth page under existing `sample diag`, separate from RAM transfer metrics: actual completed waveform-view and cut-query counts, rejected guard results, per-operation owner last/max microseconds, aggregate request-to-consumed-ACK last/max wall microseconds, full/stale counters and outstanding inspection age. Unmeasured routes explicitly show “not measured.” Owner adds exactly two wrap-safe microsecond clock reads around the live inspection/validation/metadata result, before nonblocking ACK send; it does not query heap, storage or add waits. UI alone updates its own separate timing counters on actual queue attempt and matching released ACK; full/stale/malformed/non-released queries do not count as completed samples. Counters saturate. RTT covers scheduling and UI poll; it is **not** exact FIFO wait. Owner durations are not whole-block DMA/underrun evidence. Physical timing is not measured here; the page merely exposes diagnostics for future authorized bench measurements. Stock excludes this path, SD-only keeps three pages.

Explicit `sample sdplan N` now also records UI-side mount/stat/unmount elapsed and before/after internal heap in the existing SD diag page, with plan-labelled outcome (OK means vacant observed final/stage names only; occupied, staging, missing directory, invalid, unavailable are distinct). No writable-media/space guarantee, mount at boot, writer, automatic recovery, physical media, flash or playback. Acoustic audition remains the isolated host workflow; a native audition would require independent transport/source qualification.

### RAM A/B visual comparison

After choosing an immutable RAM crop, loop or gain plan, `sample ram compare` opens three read-only pages: **1=A original waveform, 2=B prospective waveform, 3=DIFF** (exact changed-frame count, maximum absolute PCM-code delta, rounded mean absolute PCM-code delta, original/planned peak). Both envelopes and differences are calculated directly from the **same current canonical original snapshot and selected plan**, with the same integer sample mapping as owner import; gain derives its source peak first as usual. This is a frame-aligned raw comparison, not alignment detection, loudness, listening or a guarantee of musical quality; shifted/looped material may differ in every frame even if it suits the beat. Negative/positive fullscale difference can reach 65,535 codes; zero delta is valid for identity edits.

Use 1/2/3 or existing Fn page arrows, Backspace exits. Tab deliberately does not draft a load from **any** A/B page: A is original and B is tentative, and the comparison is metadata, never a retained load authorization. Explicit `sample ram load` still applies the currently selected plan under matching owner ACK; `sample ram original` then load restores the source. Compare rejects no snapshot, original-only selection or an outstanding PCM loan; no queue event, playback, owner read, sample mutation, storage or extra PCM buffer. Page is a point-in-time snapshot of both views, replaced by a later command. Host auditory D2/D4 study remains the isolated `take-preview --ab` workflow, not physical playback. Stock excludes A/B route/display; keys/device timing not qualified.

### Host audible preview of the exact native RAM plan

The existing host listening tool now also accepts one exact virtual RAM plan, instead of a chain of destructive owner edits:

```sh
build/take-preview take.wav compare.wav grain --ram-ab 'sample ram crop 512 4096 32'
build/take-preview take.wav loop-preview.wav slice --ram-ab 'sample ram loop 512 4096 96'
build/take-preview take.wav gain-preview.wav grain --ram-ab 'sample ram normalize 80'
```

The host reads the supplied canonical source once through read-only FileStorage into one caller-owned buffer. It drives actual `QueuedTakeUi::loadReadOnly` → typed NativeQueue → `QueuedTakeOwner` → matching ACK on disposable engine A, selects the one native RAM plan with its same grammar/guards, runs `sample ram compare`, then explicitly loads B through the same owner/epoch pathway into a separate fresh engine. No edit or replay of A; no source re-read or write, no separate canonical edited file. Both engines render the existing isolated D2 grain or D4 slice study for exactly 44,100 frames each, separated by 5,512 zero frames, using existing host Player and no-replace preview publication. Output is a regular 93,712-frame listening WAV, not a canonical take. Along with existing audible A/B stats and offsets, `ram-plan:` prints the raw frame-aligned changed/peak/absolute-delta and peak/nonzero terms matching native RAM visual compare. These raw terms compare the original/planned sample before study playback, not the rendered study A/B.

Exactly one crop/loop/normalize command required; malformed, silent/over-cap gain, noncanonical source, conflicting output/stage and short publication fail conservatively with no overwritten source/output. The legacy `--ab` and chain preview modes remain unchanged. This entry is host-only, no physical audio/SD or target firmware change, and tests use synthetic PCM only.

### Sample routing assistant

Experimental `sample live routes` requests a typed owner metadata snapshot of all eight actual mixer channels: instrument/track identity, base oscillator and width (default sample start), count of oscillator/position (=width) step locks, and engine's **shared** sample source (built-in, capture in progress or completed take). It is read-only and can inspect a running mix because no PCM is read or copied; owner scans bounded tracks/lock table, no heap, waits or storage. Same independent live one-flight request/ACK, payload validated before display. The RAM plan remains separate; selecting/editing a plan does not mean it is loaded. The source is global, not eight independent per-pad samples. Step locks can override base oscillator/position; changing a base patch does not remove those locks.

The SAMPLE ROUTE page opens the first melodic channel if present. Digits 1–8 select actual mixer channel (up/down also navigate); Tab drafts existing `patch N osc 6` (grain), Enter drafts `patch N osc 7` (slice) for a bass/lead/pad channel only. It checks the latest available screen mixer identity against the owner snapshot before drafting; changed/missing/drum channels do not draft. This is a point-in-time advisory check, not an owner-side reservation: review the text and press Enter separately to submit the ordinary patch command. No auto-start, load, note trigger, step changes, lock deletion, width or source mutation on inspection/draft; only explicit patch command changes base oscillator. For position use existing `patch N width P` or `map N position ...` with lock priority. Backspace exits. Actual physical display/keys/timing remain unqualified; stock lacks the helper, no device playback/SD writer or flash.

Stock isolation check: the first route-capable cross-build exposed a +28-byte stock footprint drift despite no linked route method (its section was discarded in the map). The stock dispatcher also accidentally classified the newly added typed route tag; Xtensa disassembly showed the discard-range immediate expanding from 5 to 6. The finalized implementation compiles the route owner reader only for host/RTOS probe and leaves the stock dispatcher's previous two inspection tags explicit. Rebuild restored exact prior stock program/global footprint (974,375 / 164,404). ELF section comparison of first vs gated build: .flash.text 384,548→384,508 (-40), .iram0.text 81,411→81,423 (+12), .flash.rodata, DRAM data/BSS unchanged; linker/code layout changed, not a linked physical route implementation. Stock lacks any route producer, UI, ACK allocation or reader, and the target's new feature remains probe-only.

### Sample route position and guarded step-lock drafts

On SAMPLE ROUTE, left/right opens position editor for a melodic channel whose **base** oscillator is already grain (6) or slice (7); if necessary draft/apply its oscillator and re-query routes first. Left/right adjusts the normalized width one point (0–100), displaying exact integer anchor in the shared 8,192-frame sample. Slice anchor = floor((8192−1024) × width / 100); grain anchor = floor((8192−1024−129) × width / 100). The grain algorithm additionally uses overlapping read-head offsets; anchor is not the first audible sample, nor does the display guarantee arbitrary frame resolution. Actual host sampler read tested for all 101 positions in both modes.

Up/down selects base patch (step 0) or step 1..current cycle. The owner route snapshot carries a bounded mask of each step already having an Osc or Width/position lock; such a step refuses the position draft. Base width may be edited independently, but existing step locks still override it. Enter drafts a guarded command `sample routepos CH STEP WIDTH OSC ID INSTRUMENT` (expected channel oscillator, track ID and numeric instrument identity included), Backspace returns to route page. Press Enter separately to execute. At actual owner execution the command revalidates channel identity/melodic role, oscillator 6/7, width range, current cycle, and for step locks confirms no Osc or Width lock already exists. It rejects stale or conflicting commands (including a repeated draft after the lock now exists), and respects the existing bounded lock table. Step 0 changes only base width; positive step adds exactly one Width lock. No automatic route/patch, lock overwrite or deletion, sample load/source change, transport/playback, owner storage I/O or SD writer. The command is compiled for host tests/RTOS probe only, stock parser unchanged. Physical keys/display/audio unqualified.

### Host route-position map audition

Use a canonical take to compare the same sample and groove before and after a specific position map:

```sh
build/take-preview take.wav positions.wav grain --route-ab 0 5 1 100 4 50
build/take-preview take.wav slices.wav slice --route-ab 1 10 4 70 6 30 8 90
```

Each pair is `STEP WIDTH` (0 = base, 1–16 = triggered step, width 0–100); duplicate steps, non-triggered steps, malformed or out-of-range values reject the entire comparison before publication. The host specifically uses fixed-position studies **D1 (grain) / D3 (slice)** because D2/D4 already have position locks on every sample trigger. This leaves original factory locks untouched. The tool locates the single actual melodic sample route in the launched scene, re-inspects owner metadata before each pair, drafts through the native `SampleRouteView`, and submits the exact guarded `sample routepos` via the real Player/Terminal owner before rendering. Both sections import the same read-once canonical source into separate disposable engines. A has the original fixed study settings; B has only the explicit base/step changes. No intermediate canonical take or session writes, no destination replacement, and no change to the connected device. Each section renders 44,100 mono PCM16 frames, separated by 5,512 exact zeros. Manifest reports the actual channel, step, normalized width and exact sampler anchor for each applied pair; audible A/B stats describe the mixed study, not raw PCM change or isolated sample audio. No lock deletion, source change, or automatic device application. The result is a regular listening WAV, not a canonical take. Use synthetic or personally supplied sample material only. This is a host-only rehearsal; device code, stock firmware and the prior preview modes remain unchanged.

### Stopped native anchor audition (experimental)

In the SD/RTOS-take probe (not BLE/USB probe combinations), stop the
instrument, complete or load an existing live take, then explicitly enter
`sample audition grain WIDTH` or `sample audition slice WIDTH` (0–100).
Use the width shown in SAMPLE POS, or open the stopped completed-take
SAMPLE POS page and press lowercase **a** to audition its exact displayed
draft Grain/Slice width (a staged row recalled from review restores its
staged width). Press **b** for the original owner-published base width at
the base or an unlocked step that inherits both oscillator and width.
The screen identifies A Draft/B Original and the exact width for the
matching result. B refuses a step with an existing Osc/Width lock
because the route snapshot has a combined lock mask, not the effective
locked values; it never guesses them. A is a dry preview of the displayed
draft/base oscillator, not a reproduction of other step effects.
Auditioning either side is a deliberate one-shot key, never an
automatic preview or alternation on scrolling, staging or review;
the staged map stays unchanged. The route ACK's source revision must still match the current
owner source snapshot. Repeated explicit auditions are allowed after the
matching owner completion. Pending/rendering/rendered/refused status is
shown on SAMPLE POS; any other deliberate key enqueues targeted cancel
before editing (if the cancel queue is busy, retry the edit). A later
ordinary owner command independently cancels and invalidates the route.
The physical Stop button, emulated GPIO Stop, and standalone UART Stop
dismiss any pending snap intent before attempting the real Stop event.
A successful Stop enqueue cancels audition through ordinary owner
processing (no extra cancellation slot). If the FIFO is full, the
editor stays open, Stop is not applied and queue-busy remains visible.
Other deliberate UART commands use the same targeted preview-cancel
guard as keyboard edits. A hidden/dismissed or stale snap ACK drains
without changing the draft or clearing later unrelated queue-busy
feedback. Already handed-off speaker buffers may finish draining; no
physical playback is claimed. This is a short independent read of the
current completed owner-local take, not a sample edit, staged map apply,
music track, or preview of a saved RAM/SD plan. Built-in and in-progress
capture sources, running/paused/queued transports and stale owner-revision
requests are refused. It is not a source import or storage operation.

The existing native audio owner handles a typed FIFO request tied to the
last ready display revision; any intervening owner command cancels preview
and stale admission fails closed. An actual const sampler oscillator reads
from the chosen Grain/Slice anchor, with its own cursor at nominal C3
unity playback speed, for 2,048 native frames (~93 ms at 22.05 kHz).
It uses the normal sampler grain overlap or one-shot slice behavior,
with a conservative 0.25 preview gain (~−12 dB), 64-frame edge fade and
zero-filled unused block tail. No second PCM buffer, no renderer I/O,
no track/transport/player advance, no mutation, resampling or persistence
of the take. This is a dry anchor audition, not the sound of the complete
mixer patch or final speaker mix.

The owner fills the existing speaker block instead of normal Player
render, only while the stopped taken-source guard remains valid. An
intervening owner event or failed speaker submission disarms immediately;
blocks already accepted by the speaker may finish draining. The status
“audition rendered” means the bounded preview was generated, not proof
that a physical speaker played it. The stopped emulator render branch is
enabled only for that short preview. Device queue timing, acoustic level
and playback remain unqualified; stock firmware excludes the UI and
renderer path.

### Anchor audition host reliability matrix

Run `make build/sample-anchor-matrix-test && ./build/sample-anchor-matrix-test`
(or the ordinary `make test`). The deterministic fixture tests **all 101
widths** on both native oscillators over 30 synthetic full-scale, silent,
crop, loop and normalization scenarios. Logical odd/short source windows
(1, 3, 31, 127, 1,023, 1,025 and 8,191 frames) go through the actual
owner's canonical 8,192-frame crop/pad or loop plan; raw truncated, odd,
oversized or altered WAV headers are rejected, not read as variable-sized
native takes. An independent reference interpolates the actual exported
owner source with explicit finite/index assertions; every actual preview
block is compared against its PCM16 result, including short and odd block
sizes, fade, zero-padding, and the −12 dB bound. The test also checks
source/Studio/transport invariants, resumed real Player PCM parity and
typed owner cancellation plus stale ticket rejection around an actual
queued take replacement. The fixture is synthetic and host-only; it does
not qualify the physical speaker or device scheduling.

### Snap a SAMPLE POS draft to an exact representable crossing

In the stopped SD/RTOS completed-live-take SAMPLE POS editor, lowercase
**z** explicitly requests a nearby low-level crossing for the current
*unlocked* draft position. The owner checks at most nine actual width
values (current ±4, clipped to 0–100), using radius-zero read-only
`inspectCutPoints` at each exact native integer frame. It never takes an
arbitrary crossing and rounds it to the width grid. For Slice the probe
is the displayed anchor itself; for Grain it is anchor+640, the first
audible overlap head at initial cursor zero (the other head has zero
weight initially). This is only a first-read boundary hint, not a
guarantee of zero throughout either oscillator or after effects.

A candidate must have a real adjacent sign change/zero and retained
sample magnitude ≤512 PCM16 (~−36 dBFS). Choose the lowest actual
retained magnitude, then closest width, then lower width; if no
representable candidate qualifies, report no near-zero grid point.
No interpolation of missing PCM or arbitrary sample resampling is
involved. Source/owner revisions bind the read-only query/result, and a
later deliberate edit or owner change invalidates pending application.
The matching ACK changes only the current local draft width; existing
staged pairs, review, one-step stage undo, source and owner state remain
untouched. Tab is still the explicit stage/replace action and the
existing separate map review/console Enter is required to apply.
Use existing **a**/**b** audition to compare the new draft with its known
original. Snap never auto-plays. A busy, capturing, unavailable or
stale source is refused. Existing locked steps remain protected.

The host `make build/sample-anchor-snap-test && ./build/sample-anchor-snap-test`
uses exact synthetic crossings at representable Slice and Grain-head
frames, unrepresentable nearby crossings, loud sign-changes, tie and
edge cases, stale/corrupt ACKs, actual read-only owner metadata, draft-only
updates, exact source export and resumed PCM parity. No board timing or
speaker playback qualification is implied. The extended host reliability
matrix enumerates all 101 requested widths on both oscillator grids over
19 synthetic source/plan scenarios (constant, silent, alternating
extremes, ±threshold, dense grid, off-grid-only crossings and odd
crop/loop plans). Its independent PCM-byte reference evaluates each
representable candidate inside ±4, and compares the actual native
oscillator's first output sample to the retained source value. Every
request checks the original staged pair, source and Studio/transport
invariants; malformed/stale/dismissed ACKs and locked owner queries cannot
apply. Continued playback matches a separate control engine.

### Atomic native position-map draft

In experimental SAMPLE POS, Tab stages the current explicit `step / width` pair locally (base = step 0), up to nine distinct pairs. Moving back to a staged step recalls its staged width; adjusting width then Tab replaces that draft pair, Tab again at the same width removes it. The display shows how many pairs are staged and whether the current step belongs to the map. Press 0 to toggle ALL steps and HITS navigation. Up/Down in HITS mode visits only programmed, snapshot-unlocked rhythm steps and the base patch; the count excludes base. Hit/Rest and Lock are metadata hints, not guarantees of audible triggers (chance, velocity, mute, etc.). Current staged pairs and width are preserved when switching modes; if rhythm changes, the filter uses the latest matching mixer identity/cycle, but stale route/lock metadata must be refreshed. The owner still authoritatively rejects conflicts. No source preview playback or sample mutation occurs during navigation. A locked step cannot be staged; a full map cannot accept another pair until one is removed. Press lowercase u (shown as u Undo after a successful Tab) in SAMPLE POS editing to undo exactly the last successful local stage, replace or remove; the affected step/width is recalled and a removed pair returns to its original review order. Press lowercase y when “y Redo” appears to restore that edit. This includes the exact row order after removing a middle pair. You can alternate u and y. A successful new Tab replaces the one-step history. A locked step or full map leaves it intact. Review is read-only. Leaving the editor or refreshing the snapshot clears history. Neither key writes to the engine, PCM or saved sessions. Backspace cancels the staged map and returns to routes; selecting another channel or refreshing route metadata also clears the local map. No engine action occurs during staging or removal. Enter with no staged pairs retains the single-position draft. Enter with staged pairs first opens a read-only three-row MAP review. Each row shows Base/Step, W (normalized width) and F (exact integer frame anchor). Use Up/Down (or Left/Right) to page through all staged pairs; press 1–3 to jump directly to a displayed staged step and width for editing (Tab replaces it after a width adjustment, or removes it at the same width). Backspace returns to the previous editing position without losing any pair. Empty row numbers are ignored. Enter from review writes the bounded map into the console, excluding any current unstaged width adjustment. Review the text and press Enter separately to apply all of it:

```
sample routemap CH OSC ID INSTRUMENT CYCLE BASE STEP WIDTH [STEP WIDTH ...]
```

Here `BASE` is the expected existing base width from the snapshot, not a requested replacement; include `0 NEW_WIDTH` explicitly to change it. Owner execution (one ordinary FIFO console command) parses the complete map into a nine-pair stack array, checks expected track ID, melodic instrument, oscillator 6/7, exact current cycle and base width, range 0–100, unique steps 0..cycle, no existing Osc/Width lock on any requested positive step, and enough free lock-table slots for every new Width lock. Only then does it append new Width locks and optionally update base width. No overwrite of an existing step lock, no partial application when even the last pair fails or capacity is insufficient, no automatic playback, sample load, SD operation, heap allocation or wait. Base-only maps may explicitly change base width; existing step locks continue to override it. This is position editing, not a rhythm change: even steps without a current trigger can be drafted (unlike the fixed-study host route rehearsal). The shared sample source is not changed or reserved. Use the exact console draft only when intended, and refresh after application rather than reuse stale snapshots. Compiled only for host/RTOS probe; physical display, key and audio behavior remains unqualified.

### Experimental BLE-MIDI leader for MDMA (separate probe)

`SEED_BLE_MIDI_PROBE` is a separate opt-in Arduino build flag, not the stock release or the SD/RTOS take-probe combination. It uses the ESP32 Arduino 3.3.10 BLE central and the standard BLE-MIDI service `03B80E5A-EDE8-4B33-A751-6CE34EC4C700` and characteristic `7772E5DB-3868-4112-A1A9-F2669D106BF3` (notify, write-without-response, CCC). No BLE initialization, scan, connection or auto-reconnect at boot. Enable MIDI I/O on MDMA and explicitly choose its **BLE follower** clock source; LittleSeed is the one leader in this rehearsal, never select a second leader or MIDI Thru. MDMA's existing advertised `MDMA-xxxx` suffix may change per boot. Experimental native commands, only after normal `littleseed start`:

- `ble scan`: explicit 3-second scan; shows count and first matching MDMA name (service and name format filtered). Runs outside audio owner; display input may wait during discovery.
- `ble connect MDMA-xxxx`: exact current name (case-sensitive), service match and unique candidate required; explicit connection, check characteristic properties/CCC and register notify, write CCC with response. A successful compile and CCC write do **not** qualify physical notification/latency/connection reliability.
- `ble status`: leader link and latest count of BLE-owned held keys, **metadata only**, not audible notes. `ble disconnect`: explicit best-effort Stop then link loss and owner key release. No reconnect automatically.

After connection, stop/play locally or launch a fresh local scene. Joining a running or nonzero paused sequencer does not silently transmit a partial clock session. The leader sends MIDI Start (FA) plus initial Clock (F8), then subsequent clocks on exact sample-clock boundaries (six per sequencer sixteenth, 24 per quarter); local pause sends Stop (FC), resumed pause sends Continue (FB) at retained tick position, full stop then play sends fresh Start. Scene/chain restart sends new Start. Drone-only playback does not invent a sequencer clock. BLE timestamps are 13-bit millisecond values from the generated block timeline, not measured acoustic output time or guaranteed receiver phase. No clock is sent from any received message. Song Position Pointer, SysEx, system-common, arbitrary program control, and bidirectional/follower mode are not implemented.

Owner observes the real Player/Terminal position per generated sample only while an explicit BLE link exists, appends to fixed RAM staging (no Bluetooth, I/O, allocation, or queue send in the render observation), then nonblocking queue copies to a UI-side write drain after the block. Bounded 48-event TX queue; generation mismatch, overflow, missing clock boundary or >100 ms stale queued clock fails closed by disconnect (best-effort Stop), rather than sending a catch-up burst. BT notification callback bounded-copies packets (<=64 bytes) into an eight-packet RTOS queue and signals overflow out-of-band. Owner alone decodes and tracks source-local channels 1–16 and notes 0–127, velocity-zero/off and channel-specific CC123 release. Link loss/explicit disconnect, malformed/oversized packet or queue failure clears only that BLE ledger, never local sequencer voices. No RX note-to-audio mapping yet, no RX transport action or RX echo. Decoder accepts timestamped channel voice/selected realtime messages and packet-local running status; unsupported/SysEx/ambiguous malformed sequences fail the link rather than guessing. No claimed general BLE-MIDI protocol conformance or authentication: this is a controlled MDMA interoperability prototype requiring explicit peer selection and future bench qualification.

Actual default 4 MB app partition compile-only fits BLE-only probe but is close to limit (~97%); static globals are not dynamic BLE heap evidence. Do not combine flags or flash from this checkpoint. Stock firmware does not compile probe UI, BLE connection code, render observer or radio library; no change to factory scenes/session format. Bench needs separate authorization: confirmed MDMA follower setting, start/continue/stop, loss/reconnect, MIDI Clock count and jitter, physical audio phase, CPU/DMA/heap/transmit buffer, and held-key release. No hardware, media, or physical playback occurred here.

### Experimental reciprocal BLE follower and optional note monitor

In both isolated probes, received **CC7** (channel volume) scales only
the optional remote monitor on that channel. The session starts at 127.
A volume of zero silences held notes with a short ramp while preserving
their slots, so a fader move can restore them without another Note On.
Note Off and CC123 still release the slots. Reconnecting resets volume.
These controls never edit a scene, enable audio monitoring or echo to TX.

The same **BLE-only** probe can explicitly select either role while disconnected: `ble leader` (default) or `ble follower`. Do not select two clock leaders. For MDMA leader → LittleSeed follower: select internal BLE LEAD on MDMA, select `ble follower` on LittleSeed, scan and connect by exact current MDMA name, then start MDMA. LittleSeed's ordinary local mixer/track edits remain available, but the external clock owns sequencer transport. Load a single local study/scene before starting the remote transport (loading or local play/pause/stop/session reset while following disarms the follower and requires a new remote Start). Predicted local scene-chain progression is deliberately disabled in follower mode (use single scenes). Role is session-only; a separate disconnect and explicit role selection are required to change direction. No follower packet is transmitted, including disconnect Stop; no received event is echoed to BLE or another MIDI port.

Remote FA resets/arms local sequencer, first F8 triggers the actual first step; each following six F8 advances one sixteenth, never advancing from the free-running local sample clock. FC holds phase, FB arms resume on the next F8, then continues with preserved subphase; F8 alone cannot restart after timeout, local disarm, or loss. 500 ms without valid clock while armed/running/resume-armed stops and resets the follower and clears BLE note ownership, but leaves the link available for a fresh FA. A stale RX packet (>100 ms), malformed packet or queue fault instead disconnects; loss stops and clears. Owner processes packets in FIFO at audio-block boundaries, not on BT callback; this verifies exact tick count/phase, **not** sample-accurate remote arrival or phase across physical speakers. Over 24 valid timestamp intervals (8–70 ms each), estimates BPM from the 13-bit wrapped sender timestamps and updates live local tempo in 40–240 BPM for existing envelopes/delay/swing calculations. Invalid intervals discard the estimate window. Phase advances in 24PPQN increments; no timestamp jitter interpolation or external song-position/chains, and local sample-based shift/swing may differ at physical timing. Existing local tempo can be selected again after leaving follower; any explicit user session save follows ordinary session semantics. On disconnect local transport remains stopped, no implicit restart.

Optional `ble notes on` (default off, while disconnected) enables an **independent eight-voice sine monitor**, not eight mixer tracks or sample voices. `ble notes off` retains receive ledger/status only. Channel 1–16/note 0–127 ownership is source-local, note-on velocity controls small monitor level, duplicate on is idempotent, velocity-zero/off releases only that channel/note, CC123 releases only matching BLE channel. Short bounded attack/release, no allocation or radio I/O in render; free voice allocation only, never steal a local sequencer voice or another monitor voice, ninth note is counted as dropped (ledger still receives later off); pitches above Nyquist are likewise dropped. Disconnect/overflow/timeout immediately clears monitor and ledger, no tail. Additive post-mix with signed saturation, bypassed entirely with no monitor voice; not routed to the native mixer effects/capture, no local sequencer mutation, outgoing MIDI note generation or RX echo. `ble status` shows Lead/Follow phase (I idle, A armed, R running, P paused, C continue pending), K held-key count, V active monitor voices, D dropped, and estimated BPM. Actual speaker level, MIDI round-trip, synchronization jitter, BLE memory allocation and performance with eight voices remain unqualified. No flash or physical use.

Keep BLE and USB MIDI as separate experimental target profiles (never dual leaders). No partitions changed; verify compile-only stock isolation and available BLE app margin before deployment.

### Opt-in local sequencer note transmission to MDMA

The separate BLE-only probe now supports real **local sequencer MIDI note TX**, default off. While disconnected select ble leader, then ble tx notes on (or ble tx notes off to keep transport-only behavior), then scan and connect the exact MDMA peer. Follower selection clears this TX option and cannot enable it, preventing received transport or monitor notes from generating remote note echo. When joining an active/paused local sequencer, TX shows “wait” until a full local Stop (not merely pause) and subsequent Play. Choose MDMA BLE follower/one LS leader as before. Status distinguishes TX off/wait/on. No local outgoing notes until an explicitly enabled leader link, no capture of monitor, received MIDI, drones, or USB transport.

Native mapping is explicitly **MDMA**, not General MIDI: MIDI channel 1 feeds its six one-shot lanes by note modulo six. Kick = 36 (KICK), clap = 39 and snare = 45 (both CLAP lane with distinct pitch), closed hat = 37 (HAT), open hat = 38 (OPEN), shaker = 41 (NOISE), percussion = 40 (PERC). Bass maps to MIDI channel 2, lead to 4, pad to 5, using the local engine's actual triggered pitches (including current transpose/chords/voicing) and step velocity scaled from 0–100 to 0–127. Sample/grain/slice patches send musical pitch events, not PCM, sample data, or an instruction to load a sample. MDMA's drum lane uses its native one-shot behavior; the LS local gate does not force its drum tail to stop. No claim of identical timbre or GM compatibility.

The native Terminal trigger emits only eligible local sequencer gates: actual scheduled step including shift/chance/velocity, actual explicit gate duration (or normal one-step duration), no synthetic note from waveform inspection or BLE monitor. Muted/zero-level/non-solo/inactive tracks do not generate new MIDI notes; mute/fade target zero or track stop/delete releases existing gate, and local pause/stop releases all source-owned gates. Existing tied pad extension extends the gate instead of re-triggering. Per-track bounded note refs preserve overlapping same destination channel/key until last local ref is released; repeated independent gate for a sole ref sends off/on, duplicate chord pitches coalesce. Resume starts with subsequent actual triggers, does not restore held pre-pause notes. Local sample processing and PCM are unchanged by TX.

Fixed 64-event local owner stage with sticky overflow, 96-event block staging/TX queue and reference tracking per native track; actual Player sample observer stages clock before local note events from that boundary, no BLE/queue/storage operations in render. UI sends at most 32 queued events per service; simultaneous same-ms events batch into conservative 20-byte ATT payload; different times are not merged or artificially backdated, stale (>100 ms) queue or failure disconnects rather than catch-up. On link loss/overflow/disconnect best-effort MDMA source-local CC123 on profile channels 1/2/4/5 plus FC; the peer must also clear its BLE-owned state on loss. No broad local key panic. Actual radio delivery, jitter, throughput with dense polyphony, receiver audio, BLE heap/DMA and reconnection remain unqualified.

The host actual Player test renders a synthetic fixture through the engine, verifying balanced native note/clock trace, real gate positions, mute and explicit gate changes, reference overlap, bounded overflow, packet size, no monitor/follower echo and identical local PCM. BLE-only compile is close to its unchanged default app partition. No flash or physical playback/device test; keep USB MIDI separate until explicitly qualified.

### BLE outbound due-time scheduler and diagnostics

The BLE leader now timestamps real Player observations on one cumulative generated-frame timeline, not a fresh wall-clock origin per rendered block. It anchors once per leader link to wall time plus **24 ms nominal lookahead**, then advances exact integer milliseconds and fractional remainder for each generated block at 22,050 Hz. This preserves ordering even when the speaker queue lets the owner render several blocks rapidly. Generation-clock skew beyond ±100 ms relative to current owner wall time faults the link instead of silently jumping its phase. The nominal lookahead is not measured speaker latency; generated frames may precede actual I2S output, and a rejected physical speaker block does not establish acoustic sync.

UI write drain now peeks the queue and sends only when the event is due (wrap-safe milliseconds), preserving chronological ordering. Simultaneous same-ms groups may span multiple conservative 20-byte ATT packets; ordinary note groups at distinct already-due times may use the bounded 32-event service budget, since close musical gates can be legitimate. Distinct **realtime** due groups already overdue in one poll, attempted F8 spacing below 8 ms between different clock boundaries, reversed due timestamps, >20 ms stale event or slow write-completion age, and failed write/link/queue trigger fail-closed disconnect/cleanup rather than catch-up clock bursts. Fresh FA resets F8 spacing, including split packets. No future packet is sent simply because several blocks rendered ahead. Existing follower role remains receive-only; source-local notes/CC123, no RX echo, and explicit role/TX selection unchanged.

UI commands ble diag and ble diag fault show the most recent link's observed queue/servicing diagnostics (retained after disconnect, reset on new confirmed link): Q last/max observed depth (capacity 96), L last/max nonnegative due age in ms including UI write completion, G distinct due groups, P accepted ATT write calls, E accepted events. Fault display W waits for future due, S stale/slow completion, B bunched realtime/clock spacing, R reversed timestamps, T write faults, F link or owner faults. Saturating counters and fixed memory; no new polling/network in audio render. These are local UI/owner timestamps and accepted write calls, not confirmed remote receipt, radio scheduling or physical clock jitter. A target display busy enough to violate bounds disconnects deliberately; future hardware work should measure actual MDMA phase, BLE dynamic heap, screen/audio duty and transport reliability, not weaken the guard without data.

Host tests drive actual 240 BPM native Player, local sequencer notes and clock events, rational timeline across 32-bit wrap and a modeled 2 ms UI poll at fixed lookahead, exercising queue depth, exact due times, no future sends, monotonic order, packet grouping, bunched/reversed/stale/slow-completion faults, spacing and split Start reset. Modeled lateness is not a physical measurement. BLE-only compile remains opt-in on unchanged default partition; stock unaffected, USB profile separate.

### BLE receive and follower diagnostics

The optional BLE-only probe now keeps a bounded **audio-owner** receive report for the latest observed link epoch, retained after disconnect and reset on a new observed link. A separate by-value RTOS snapshot is read by the UI; no visible counters are mutated by the Bluetooth callback. Callback still copies bounded packets or signals a fault reason (best effort first observed per epoch; concurrent failures are not an exact per-callback log). Owner measures queue depth before drain and actual callback-to-dequeue age using wrap-safe millisecond clock; the existing >100 ms RX stale limit applies at dequeue, not at the earlier block-start timestamp. Malformed/oversized/overflow/stale or link loss retain existing fail-closed stop/release policy; no new MIDI output, source mapping, transport behavior or render work. Monitor drop counter now saturates.

Explicit native BLE debug commands, useful both connected and after disconnect:

| Command | Values (latest link, not global MIDI traffic) |
|---|---|
| ble diag rx | P popped packets, M successfully decoded messages, Q last/max observed RX depth (limit 8), A last/max callback-to-owner dequeue age ms. |
| ble diag rx clock | F8 seen, A accepted by follower state, I ignored (including leader role/idle/paused), FA/FB/FC received. Accepted is protocol-state acceptance, not a guarantee that a track/voice was active. |
| ble diag rx jitter | W sender timestamp interval min–max ms (13-bit wrap), A callback arrival interval min–max ms (32-bit wrap), D max absolute spacing difference between valid wire and arrival intervals, N comparisons. Zero/count zero means no valid sample yet. |
| ble diag rx notes | Received On (velocity >0), Off (explicit off/velocity-zero), CC123, Drop (monitor allocation/Nyquist rejection accumulated even after monitor reset). This is source-local traffic; ble status gives current unique held keys and active monitor voices. |
| ble diag rx fault | Bad malformed/oversize, Ov RX overflow signal observed by owner, Old stale, Gap wire/arrival invalid interval counts, F other owner-fault losses. |
| ble diag rx state | Tout 500ms follower timeout, Loss link teardown seen by owner, Loc local follower disarm, P panic/reset count, K/V cumulative BLE-owned keys/monitor voices cleared. |

All counts saturate; spacing/age ranges saturate at 65,535ms. Wire intervals use positive ≤100ms and arrival intervals ≤1000ms; invalid intervals count gaps and are excluded from comparison. A batched packet can legitimately report arrival spacing zero while sender timestamps differ. FA/FB/FC, timeout, local disarm, fault/loss reset the interval segment rather than compare across transport boundaries. No synthetic arrival or wire timing is inferred. A notification timestamp is a sender label, callback arrival is local software observation, and dequeue age is owner scheduling delay; their spacing difference is **not** measured RF jitter, one-way latency, acoustic synchronization, or receiver sample accuracy. Physical clock/follower acceptance and link quality must be verified separately on authorized hardware. No flash/physical test, no BLE+USB combined profile, no stock or factory behavior change.

### Browserless MDMA peer selection and native help

The BLE probe's explicit scan now caches the first **eight distinct valid advertised MDMA names** that also advertise the standard BLE MIDI service, sorted for display by observed RSSI among those retained names (unknown signal sorts last). It counts all matching advertising devices in the scan result, duplicate exact names among retained entries, and indicates when additional distinct names were omitted. No selection, pair, connect or radio initialization occurs from looking at the cache/help.

- ble help shows topic names; ble help pair, ble help role, ble help notes, ble help diag, ble help rx and ble help faults give brief native console reminders. Static help does not start radio.
- ble scan explicitly performs the existing 3-second active scan and replaces the cache. If one distinct name was found, it gives its exact name and advisory signal; otherwise it shows candidate count/range and whether more names were omitted.
- ble peer N (N = 1..8) reads one cached name, RSSI dBm or RSSI ? if not supplied, and DUPxN if that exact advertised name appeared on multiple scan-result devices. No re-scan. ble peer shows the currently connected exact name, or the cached count if disconnected.
- ble connect MDMA-xxxx still requires **the user-specified exact case-sensitive name**, then performs a new full scan with service and name validation, independent of cache, order or RSSI. No match reports not found, multiple exact-name candidates refuse connection, even if one has stronger signal. A unique match proceeds to the existing characteristic/CCC checks. An omitted cached name may be explicitly typed if known; it is still matched fresh. The name suffix can change after MDMA reboot; rescan, do not bypass duplicate protection. No implicit peer selection, auto-reconnect, stored peer credentials or new pairing authentication claim.

RSSI is a cached advisory observation and neither distance, authentic identity, nor a link-quality guarantee. The cache is bounded to 8 names and only the current scan result (total/candidate counts saturate). Clearing/re-scanning does not touch the existing owner clock/notes. Device discovery still runs outside audio owner, may block display for the explicit scan period, and is unqualified on physical hardware. Stock remains without BLE features; no flash or physical scan/connect performed in this checkpoint.

### Choose which local MIDI lanes transmit

The optional BLE leader note TX now has an explicit **session-only** MDMA channel allowlist, default 1245 (all existing native profile roles). While disconnected and in leader role, use ble tx lanes 1245 (all), ble tx lanes 2 (bass only), ble tx lanes 4 (lead only), or another nonempty subset of the unique digits 1/2/4/5. Digits may be supplied in any order and are displayed canonically. Channel 1 = native MDMA drum lanes (not GM), 2 = bass, 4 = lead, 5 = pad. ble tx lanes reads the configured selection without changing it; ble help lanes shows the exact labels, ble status includes Lxxxx. Empty, invalid or duplicate digits reject the whole change. Connected or follower role changes refuse; no automatic change of role, TX enable, patch, track, rhythm, local mix, receive monitor or physical connection.

Keep the separate explicit ble tx notes on/off switch: selecting lanes is not transmission authorization. Link epoch snapshots the lane mask along with role and TX flag. The actual native Terminal trigger/LocalNotes owner checks the mask **before acquiring a MIDI note reference**, so excluded roles create no outgoing gate or orphan note-off. A live enabled source rejects mask replacement; disconnect/teardown first, then choose a new mask and reconnect. Gate/overlap/mute/pause/stop rules remain unchanged for selected roles. Best-effort MDMA source-local CC123 on link teardown is restricted to configured lanes (plus leader FC), never a global or excluded-channel panic. Default all-role behavior remains the existing exact trace. No echo of remote monitor/follower messages and no persistent settings or USB+BLE combination.

Host synthetic engine tests compare actual D1 drum-only/lead-only outgoing note pairs and local PCM to independent normal render; masks are not inferred from audio. Physical musical response, throughput and BLE delivery remain unqualified. No flash or partition change.

### Dual-leader conflict interlock

One explicit clock leader is required. In BLE leader mode, a **fresh decoded peer FA or FB** is incompatible with the selected clock role and faults the link immediately. A single F8 (including an old/delayed pulse or duplicate timestamp) is not enough: the bounded evidence guard requires three plausible clock pulses, two consecutive distinct sender timestamp intervals of 8–70ms, callback arrival gaps no larger than 100ms, and at least two distinct arrival observations. Three pulses all in one callback do not by themselves corroborate a second leader; another plausible subsequent arrival can. Duplicate timestamp contributes no confidence, implausible interval/gap restarts the candidate, FC clears evidence, and new link epoch resets it. Malformed/oversized/stale packets retain existing validation and cannot count as conflict evidence. Follower mode does not invoke this guard. No automatic role selection, restart or incoming clock echo.

If corroborated, the owner faults the link epoch, clears only the BLE-owned note monitor and local MIDI TX references, and leaves the **local sequencer and source PCM playing independently**, not auto-stopped or reconfigured. TX service rechecks the fault before every pending ATT write (an already in-flight library write cannot be cancelled); disconnect performs the existing best-effort CC123 on selected profile channels and FC cleanup. Peer should also release source-owned state on loss. ble status warns “BLE conflict; choose one leader” after observed conflict until explicit role selection or new connection. ble diag rx conflict shows saturating conflict count and last reason FA/FB/F8 train; receive loss/ignored clock counters remain separate. User must choose compatible roles on both instruments, then explicitly reconnect and start as usual. No inference of device authenticity or physical clock timing from this software guard.

The portable guard also supports senderTimestamp=false for a future separate USB implementation using actual arrival intervals only (no fabricated sender clock); this checkpoint changes only BLE driver integration. Tests verify immediate fresh FA/FB, no single/duplicate/delayed/batched-only F8 false positives, corroborated clock train across timestamp wrap, FC reset, arrival-only mode and retained local Player PCM after source-local teardown. Actual MDMA peer connection, Bluetooth timing/throughput and acoustic sync still require authorized physical bench work. No partition change or flash.

### Live source-local remote note monitor mute

While explicitly connected (either BLE role), ble monitor off or ble monitor on submits one bounded owner command carrying the active link epoch and nonzero monotonic ticket. ble monitor queries actual acknowledged monitor state with held-key/voice counts, or pending ON/OFF when awaiting the owner. A second command while the prior one is pending reports busy; it does not overwrite/reorder. The owner validates epoch and ticket and acknowledges only after changing the independent monitor. Stale/duplicate/wrong-epoch commands cannot unmute a new link. ble status includes M+ (monitor on), M- (off) or M? (owner not yet acknowledged).

Mute immediately clears only the independent audible monitor voice slots, preserving the BLE-owned key ledger, drop counter, source channel ownership, clock/transport, outgoing local MIDI gate refs, local sequencer and BLE link. Incoming note-on/off/CC123 still maintain the ledger while muted. Re-enable does **not** reconstruct any held note: it remains silent until its normal release and a subsequent fresh attack, and duplicate held on is still idempotent. No note-to-audio change outside this separate monitor, no automatic re-enable or role change, no BLE/network/storage operation from the mute command. Existing disconnected ble notes on/off remains the initial monitor setting for future explicit links; live commands only alter the current epoch. Disconnect/timeout/source loss still perform existing source-local clear. ble diag rx monitor exposes saturating actual monitor changes and audible voice slots cleared by mute, separate from key-panic counters and clock interval segments.

Control queue length one, by-value request/ACK, processed between audio blocks. Actual host Player tests compare local raw PCM and clock events through mute, re-enable, suppressed held notes and new attack; no physical monitor output, radio latency, speaker timing or bench qualification yet. Opt-in BLE-only, stock unchanged, no flash.

### Reproducible native MIDI event trace (host only)

Use the host command below to export the exact local sequencer/clock event sequence into CSV for interoperability fixtures, without a browser, MIDI device, audio file or radio:

```sh
make build/midi-trace
build/midi-trace 'tempo 240; kick1 808 techno4; bass1 303 house1' 22050 --lanes 1245 --stop > trace.csv
build/midi-trace 'study D1' 32768 --lanes 4 --pause 4097 --resume 8193 --stop > pause-trace.csv
build/midi-trace 'study D1' 32768 --clock-only > clock-only.csv
```

The first argument is a local command that actually starts the native sequencer (an existing local study or synthetic pattern); second is 1–176,400 generated frames (at 22,050 Hz, max eight seconds). Default local note lanes 1245, optional nonempty subset or mutually exclusive clock-only. Optional pause and resume must both be provided at increasing nonzero frame boundaries below the length; the tool submits real native pause/play there. **No implicit Stop at the end**: use explicit --stop to submit the actual native stop at the final frame and verify that all outgoing keys are released. Otherwise the reported held-key count reflects the truncated fixture. A malformed/unsupported/not-running command, unsafe length/flags, MIDI event bound or ownership violation exits with no CSV, not partial output.

CSV header frame,due_ms,status,channel,data1,data2: frame is generated sample index from the actual Player; due_ms is the modeled cumulative BLE timeline (+24ms nominal lookahead, integer fractional-frame remainder), not radio/speaker latency; status/data decimal MIDI bytes, channel is one-based for channel messages and 0 for system realtime. Initial FA/F8, pause FC/resume FB, note gates/overlap/role filters and event order come from the **existing native Leader and LocalNotes** observing actual Terminal/Player render; no fabricated events or local voice changes. Host ledger checks no duplicate active key or unmatched off. Trace is limited to 32,768 buffered events and printed only after validation. The stderr summary includes exact frame/event/clock/transport/note counts, still-held keys, local PCM FNV hash and selected lanes, for independent comparison; no audio is emitted. The default all-role notes remain MDMA mapping described above, not GM; no audio samples are transmitted. Fixtures use only synthetic or already-local authorized project material; this is an offline event trace, not physical clock timing, RF delivery or acoustic qualification.

Tests check a 240 BPM synthetic one-second drum-only fixture with exactly 97 clocks (including frame-zero F8), correct gate and explicit final FC, exact pause/resume frame offsets, no implicit stop, deterministic runs, lane selection and clock-only/local PCM parity against the independent existing take-shell block renderer. Host tool/test/Makefile/docs only, **zero changes to firmware source or target artifacts**.

### Offline BLE-MIDI packet manifest and wrap fixtures

The host trace defaults to the event CSV above. Explicit --ble-packets changes only stdout format to a BLE-MIDI packet manifest, using the **same actual event trace** and shared native Packet/codec:

```sh
build/midi-trace 'tempo 240; kick1 808 techno4; bass1 303 house1' 22050 --lanes 1245 --stop --ble-packets > ble-packets.csv
build/midi-trace 'study D1' 32768 --pause 4097 --resume 8193 --anchor-ms 4294967000 --stop --ble-packets > wrap-packets.csv
```

Optional --anchor-ms is an explicit unsigned 32-bit wall origin (default 0). Both output formats use the same rational generated-frame due time, origin +24 ms plus integer frame position at 22,050 Hz modulo 2^32. BLE wire timestamps mask this due time to 13 bits (modulo 8192); anchors near 8192 or 2^32 boundaries exercise wrap without inventing events or altering audio/transport. Frame order remains monotonic even if numeric due_ms wraps. Default CSV columns are unchanged; summary adds anchor_ms, format, packets (0 for CSV).

Packet CSV columns first_frame,last_frame,due_ms,event_count,packet_hex. Consecutive native events with the same full 32-bit due time are appended in order using the actual Packet builder with explicit status bytes and conservative **20-byte ATT payload**; a packet ends before the next event would exceed the bound or has a different due time. A dense same-time chord may span several packets, and multiple frames may share one due millisecond. The entire bounded manifest (at most 32,768 packets/events, no more packets than events) is decoded by the shared BLE-MIDI decoder and compared message-for-message to the original actual event trace before emitting any stdout. Lowercase hexadecimal contains only packet bytes, no GATT handle/connection metadata, no storage/transmit action. Existing explicit pause/resume/Stop fixture behavior unchanged; no implicit stop, no manufactured transport.

Independent host tests decode every emitted packet and compare to CSV, validate maximal same-time grouping and dense split, explicit pause/resume, selected lanes/clock-only, 13-bit/32-bit wrap and upper-bound duration, deterministic output and invalid/no-output handling. This is an offline interoperability manifest of actual local/synthetic project material; it does not mimic radio delivery or prove remote timing. Firmware source, app partitions and existing target artifacts are unchanged, zero new target flash/audio/browser or physical operations.

Use `--usb-packets` (mutually exclusive with `--ble-packets`) to represent that exact same validated host trace as cable-zero USB MIDI 1.0 four-byte event packets instead of native MIDI-message CSV:

```sh
build/midi-trace 'study D1' 32768 --lanes 4 --stop --usb-packets > usb-trace.csv
```

Columns are `frame,due_ms,cable,cin,header,status,data1,data2` (decimal). The last four packet bytes are `header,status,data1,data2`; the header high nibble is cable 0 and low nibble is the actual Code Index Number (CIN). The native USB codec encodes and decodes every source event before any output is written; the representation is one packet row per native event, preserving sequence, source frame, modeled due and data. USB MIDI 1.0 packets contain **no due timestamp**; frame and due are separate fixture metadata only, not measured USB latency or additional wire bytes. The optional shared `--anchor-ms` changes only the modeled due value (with unsigned wrap), never a USB packet byte. No endpoint enumeration, host controller, device write or firmware change. Existing default trace and note/clock ownership semantics remain unchanged. Tests compare actual native and USB-format output across gates, transport, lanes, eight-second clock-only bounds and invalid/duplicate options.

### Offline native MIDI file for DAW import

The existing simulator **Export MIDI** is still the right tool for browser projects and arrangement export (type 0 / 480 PPQN, percussion channel 10, sequencer events before mute/solo, up to five minutes). The native host trace now also writes a bounded Standard MIDI File without a browser, directly from the same LocalNotes gate/refcount/mute and exact frame events used by the MDMA-oriented live MIDI experiment.

```sh
make build/midi-trace
build/midi-trace 'tempo 120; kick1 808 techno4; bass1 303 house1' 88200 --lanes 12 --stop --smf 120 > native-take.mid
```

`--smf BPM` selects binary SMF type 0 (one track, 960 pulses per quarter note); summary stays on stderr. Choose an explicit 40–240 BPM file grid and **include --stop** to close every note via the actual sequencer. The tool rejects clock-only, empty selected lanes, open note traces, anchor and packet output options; invalid input emits no binary stdout. Bound remains 1–176,400 rendered frames (8 seconds at 22,050 Hz), 32,768 native events, at most 229,412 file bytes. Redirect binary stdout in a shell that preserves raw bytes (e.g. a POSIX shell or Windows cmd.exe, not legacy PowerShell text redirection). The binary output stream is explicitly set to binary mode when compiled on Windows; the DAW import itself is not tested here.

File tempo is a fixed explicit metadata setting, not an inferred tempo map. Microseconds/quarter = round(60,000,000 / BPM), ties upward. Each absolute source frame maps independently to tick = round(frame × 960 × 1,000,000 / (22,050 × microseconds/quarter)), ties upward. This keeps rendered-time positions within half a file tick (at 40 BPM ≤0.782 ms); no accumulating rounded deltas. Same-tick notes retain original order, including a gate so short it rounds to zero ticks. End-of-track is set to the selected final frame's tick, including silence. Explicit pause/resume leaves the rendered-time gap in the file; transport realtime bytes are **not** written as SMF events. Use a matching DAW grid tempo to preserve the timing; this does not reconstruct tempo changes, separate track mix, instruments, audio effects, pitch glides or samples.

Channels and pitch numbers are preserved exactly from the native **MDMA** lane profile: MIDI channel 1 drums (custom modulo-six mapping, not GM), channel 2 bass, channel 4 lead, channel 5 pad. Choose or route those channels to appropriate instruments after import, or export separate `--lanes` selections for individual DAW clips. No piano-roll quantization, transposition, new notes, SysEx, program changes, clocks or radio I/O. CSV output remains the default and packet formats remain separate. See [MIDI Association Standard MIDI Files](https://midi.org/standard-midi-files) for the interchange format.

### Offline immutable set rehearsal (RAM mix slots + factory scenes)

Native factory chains and NVS song recipes are unchanged. The host take-shell now makes an explicit, temporary set draft in `--ram`, so edited mixes and immutable factory scenes can be checked together without replacing the currently playing mix or touching persistent storage.

```sh
make build/take-shell
build/take-shell --ram \
  'tempo 137; kick1 808 house1' stop 'save 1' drain \
  'preset house' stop 'save 2' drain \
  'set plan mix1:4 studyA7:1 mix2:1' 'set show' 'set rehearse'
```

Each token is a source plus number of bars: `mix1:4` through `mix4` for the four volatile, successfully acknowledged host mix slots, or `genreA1:1`, `studyA7:1`, `crossB4:1` for one exact factory pad. Spaces separate sources, 1–8 entries per draft, 1–4 bars each, maximum 60 seconds at 22,050 Hz. Drain the FIFO and finish any pending session/take operation before planning or rehearsing. Reject missing, invalid/corrupt, oversized, drone-only/no-clock, malformed or over-bound sources; a rejected later entry never replaces the previous admitted draft. `set clear` clears only this host draft.

Admission copies each bounded Session byte stream and validates/starts it on a scratch engine before committing the complete draft. Saved mixes with any grain/slice oscillator patch or oscillator step lock (Osc 6/7) are conservatively rejected because the session format does **not** save the volatile PCM reference. Explicit factory sample-study sources use the built-in source in the fresh scratch engine. There is no silent substitution for a user's saved take. Captures, gesture memories, playback position and live effect tails are not restored by these session snapshots.

`set show` reports source label, bars, BPM, cumulative start/end frame, byte size and a 32-bit source checksum (not a cryptographic identity). `set rehearse` also reports each segment's PCM hash and total PCM hash; it renders only in a fresh isolated software engine through the existing Session load/play and Player render semantics. A later write to a mix slot cannot change an admitted snapshot; explicitly plan again to use new bytes. The fixed bar duration is ceil(22,050 × 240 × bars / loaded BPM), and the real engine must reach the exact old bar edge before loading the new bytes. Each boundary uses the existing reset of voices and effect tails, not crossfade or seamless ties. Rendering uses bounded blocks and produces no files or audio stream; only the metadata/hashes are printed after successful rehearsal.

Host tests compare saved mixes and factory segments against independent native renders, including fractional 137 BPM durations, all-factory chain boundaries, corrupted/truncated sources, overwrite-after-plan and failed draft admission, FIFO gating, sample-reference refusal, and unchanged live PCM. This supports performance preflight, not a new device set format, NVS slot type, physical timing claim or firmware behavior. No changes to target sources/stock session format.

**Editable host mix files across processes.** Volatile `--ram` slots otherwise disappear when the shell exits. Save an individual acknowledged slot as its exact existing Session record, then import it into an empty RAM slot in a later shell invocation:

```sh
build/take-shell --ram \
  'tempo 137; kick1 808 house1' stop 'save 1' drain \
  'mix export 1 my-mix.lsm'

build/take-shell --ram stop drain \
  'mix import 1 my-mix.lsm' 'slot info 1' drain \
  'set plan mix1:1' 'set rehearse' 'set export-midi my-mix.mid'
```

Both commands are host-only, require explicit stopped transport, drained FIFO and no pending take/session loan, and use a lowercase `.lsm` path (quote the complete command if the path contains spaces). The file is exactly the existing raw Session byte stream, 8–12,288 bytes before full validation, not a new format or a native-device extraction tool. The real Session decoder validates v1/v2 magic, fields, ranges, checksum and exact length on a separate stopped scratch engine. Import reads a bounded regular file from one opened handle, rejecting a final symlink/reparse point, directory, FIFO, oversize or trailing bytes; the Linux host paths are exercised by tests, the Windows handle implementation has not been run on Windows. Ancestor directories resolve as selected by the user; this is not a sandbox or hostile-directory security guarantee. No source is modified. Failed import leaves the destination slot empty, and occupied slots are refused. Import does **not** load the live mix, restore live hotkeys, start transport, replace an already admitted set draft or convert the stored version; the original raw bytes can be exported again exactly. Use a separate ordinary `load N` or `set plan` only when intended.

Export uses the existing verified host publisher with an exclusive `NEW.lsm.ls-mix-pending/mix.lsm` stage, byte-exact readback and atomic no-replace hard link. It refuses existing destinations/stages and requires an existing parent on a hard-link-capable filesystem. A competing export never replaces another, and incomplete writes never publish partial final files; retain failed stages for explicit inspection. Not a power-cut/FAT/SD qualification. The printed version, BPM, tracks, sample-reference flag and diagnostic source hash match `slot info` and the set manifest. Mix files can contain user arrangement and binding text; retain/share them deliberately. They do not contain volatile sample PCM, gesture takes or playback tails. Sample-reference records are preserved exactly, but immutable set planning still refuses them rather than substituting another sample.

Host evidence: a synthetic 137 BPM v2 mix (551 bytes, source `43d20005`) round-tripped in separate processes with identical raw bytes, 38,628 PCM frames/hash `117d552d`, WAV 77,300 bytes, MIDI 73 bytes/8 note events/3,840 ticks, and 525-byte cue JSON. Every output was byte-identical. A synthetic default-studio-equivalent v1 record also round-tripped byte-for-byte without migration and produced identical WAV/MIDI. Tests exercise invalid checksum, range and version, truncated/oversized/extra-byte/empty records, symlink/FIFO, occupied slot/immutable plan/live PCM preservation, sample-reference refusal, stage/destination conflict, concurrent export and short-write injection. No hardware, NVS/SD extraction, radio or firmware change.

**Reopen the same ordered set.** A portable mix file does not store the arrangement of a larger set. A host recipe is a small, explicit, path-free list of the *already admitted* source references, bar counts and exact source identities:

```sh
build/take-shell --ram stop drain \
  'mix import 1 my-mix.lsm' \
  'set plan mix1:1 studyA7:2 mix1:1' 'set export-recipe my-set.lsset'

build/take-shell --ram stop drain \
  'mix import 1 my-mix.lsm' \
  'set import-recipe my-set.lsset' 'set show' 'set rehearse'
```

The lowercase `.lsset` file is strict ASCII with LF, header `LSSET1`, and one line per ordered entry: `SOURCE BARS BYTES SHA256`, single spaces, lowercase 64-hex SHA-256 of the **whole exact binary Session record**. Maximum eight entries and 719 bytes, 1–4 bars per entry and the same 60-second admission cap. Repeated sources are intentional and preserved in order; all instances must match their actual source record. No file paths, Session/PCM payload, MIDI, bindings, cue timing or audio embedded; this is not a backup of each mix or a signature/authentication scheme.

Export hashes the existing immutable plan snapshots, not a later-edited slot, and publishes through the same verified no-replace writer with an exclusive `NEW.lsset.ls-recipe-pending/set.lsset` stage. Import explicitly reads only the recipe using the bounded no-follow opened-handle helper shared with mix files, then resolves references exclusively from the already imported RAM slots and compiled factory scenes. No automatic search/read of `.lsm` files, source recreation, live load or playback. Every source must pass the real plan admission and exactly match recorded byte length and SHA-256 before the candidate replaces the previous plan. An otherwise equivalent v1 and v2 mix is still distinct; no migration on import. The existing 32-bit source checksum printed by slot/cue tools remains diagnostic only, not the recipe identity. Missing/unqualified/changed source, malformed/oversized recipe, link, failed read or later failed entry leaves the prior admitted draft intact. The recipe commands use the normal host set FIFO/take/session gate and do not change device or live state.

**Recover a refused recipe without changing the live mix.** The existing failure prefix is followed by a bounded `set recipe detail` line. It identifies the 1-based entry and generic reference that first failed admission (e.g. missing RAM slot, invalid factory address, sample reference without PCM, no clock or duration cap). If all sources admitted but identities differ, it identifies the first mismatched entry and expected/current record byte count and SHA-256, including a same-size changed mix or equivalent-sounding v1/v2. A malformed row reports only its entry number, never its untrusted contents. A matching filename or the printed 32-bit diagnostic checksum is not sufficient: `mix import` / `mix export` now also print the exact `sha256=` used by the recipe. To recover a missing or stale mix, explicitly import the matching .lsm into the required empty RAM slot and retry; if that slot is occupied, start a fresh stopped host shell rather than silently overwriting the current draft/mix. Existing admitted plans remain available after failed import. A changed factory source requires the matching factory build or an explicit new plan. Even a hash-matching sample-reference mix is refused for immutable set playback because the Session record does not contain volatile PCM; restore/edit an authorized take separately or choose an eligible mix and make a new plan, not an assumed reproduction. No automatic replacement, reconstruction, playback or new file access is introduced. Ancestor paths remain user-selected, not a filesystem sandbox; the Windows handle branch remains runtime-unqualified.

Host validation uses independent Python hashlib vectors at empty/padding-edge/max Session lengths, SHA-256 of actual exported v1/v2 records and raw generated factory bytes, including repeated source order. In a four-entry synthetic set (v2 mix 551 bytes, v1 mix 319 bytes, factory 755 bytes), recipe 314 bytes, total 200,411 frames/hash `40156861`, WAV 400,866 bytes, MIDI 422 bytes/80 note events/four tempos/19,200 ticks and cue JSON 1,547 bytes all round-tripped byte-identically in separate processes. Tests reject same-size different source bytes, equivalent-sound v1/v2 mismatch, stale factory/duplicate hash and incorrect size, invalid syntax/bounds, missing slots despite matching-named local files, occupied destination/stage, symlink/FIFO, short-write and concurrent publication. Source slots, previous admitted plan and live PCM remain unchanged on failure. No firmware, NVS/SD, physical transport or radio operation.

To take the admitted draft into a DAW as one continuous local audio file, add an explicit export:

```sh
build/take-shell --ram \
  'tempo 120; kick1 808 house1' stop 'save 1' drain \
  'preset empty' 'tempo 80; bass1 303 house1' stop 'save 2' drain \
  'set plan mix1:1 mix2:1' 'set rehearse' 'set export native-set.wav'
```

The destination must be a new lowercase `.wav` path with an existing parent directory. Quote the whole `set export PATH` console argument if the path contains spaces. Among set operations, only explicit exports (WAV, MIDI, cues, recipe) write files. The WAV export renders the same admitted snapshots and sample boundaries as rehearsal into exactly-sized preallocated RAM, then writes 22,050 Hz mono signed 16-bit PCM (44-byte header; maximum 2,646,044 bytes for 60 seconds). Printed segment starts/ends and PCM checksums are the same manifest as rehearsal, plus total WAV bytes. No audio device is opened; a later slot overwrite or other live engine edits cannot alter this draft's PCM.

Publication reuses the existing host audition writer: exclusive same-directory `NEW.wav.ls-set-pending/set.wav`, sync and exact read-back of all bytes before atomic no-replace hard link; existing destination, symlink, staging directory or invalid parent are refused. Competing exporters cannot replace each other. A short write or failed publication leaves **no partial final WAV**, and may leave a stage for explicit inspection. A completed final file with a sync/cleanup problem is reported separately. Do not automatically remove an existing stage or treat it as a valid final audio file. Hard-link filesystem support is required; no power-cut/FAT/SD hardware durability claim. This is a disposable host export, not persistent take storage or a new firmware feature.

Host tests independently compare exported PCM byte-for-byte against two native renders, verify per-segment/total hashes, overwrite isolation and live PCM, 60-second cap, concurrent no-overwrite, symlink/stage conflict, and a child-only file-size-limit short-write fault. Existing fixed-size take/preview writers retain their behavior.

For piano-roll editing of the same admitted set, use an explicit new MIDI destination instead of (or in addition to) WAV:

```sh
build/take-shell --ram \
  'tempo 137; kick1 808 house1' stop 'save 1' drain \
  'preset house' stop 'save 2' drain \
  'set plan mix1:4 studyA7:1 mix2:1' 'set rehearse' \
  'set export-midi native-set.mid' 'set export native-set.wav'
```

This reuses the native host SMF encoder and the verified no-replace publication writer (new lowercase `.mid`, existing parent directory, no existing destination or `.ls-set-pending` stage). It renders from the same immutable snapshots and collects the **actual** native LocalNotes events after each generated sample. When Session loads the next mix it emits the old notes' genuine releases before the next tempo meta and new mix's first trigger; the final actual Stop releases remaining keys. A held ledger at a segment boundary, ownership/queue/cap failure or an entirely note-empty set prevents publication. A silent individual segment still has its tempo and elapsed duration. No MIDI-clock, FA/FB/FC, program changes, guessed notes or automatic overlap/crossfade events are written.

Type 0, 960 PPQN, a tempo meta per segment (even equal consecutive tempos), at most eight tempos and 32,768 note messages (on/off events, not pairs; maximum SMF 229,485 bytes). Each segment uses its actual loaded BPM, converted to integer microseconds/quarter by the same tie-up rounding as single-tempo export. Relative tick = round(relative frame × 960 × 1,000,000 / (22,050 × segment microseconds/quarter)). The preceding segment's rounded end tick is the next segment's start; convert each absolute relative position independently, preserve same-tick event order, and never accumulate rounded note deltas within a segment. Local quantization is ≤half a tick (≤0.782 ms at 40 BPM); cumulative segment-edge quantization is conservatively ≤6.25 ms across eight segments. The final End Of Track gives the planned duration. Cue output reports source frame range, MIDI tick range, BPM and number of note messages per segment along with the same PCM hashes as WAV/rehearsal.

Import the file's tempo map in the DAW and route MDMA native channel 1 drums (custom notes, not GM), 2 bass, 4 lead, 5 pad to desired instruments. The WAV preserves actual synthesized mix audio, while MIDI contains only the exported native note gates/velocities and segment tempos; no drone audio, effects, continuous pitch glide, instrument settings or sample PCM in MIDI. No claim that DAW instrument import or physical timing has been qualified. Both outputs use the exact same admitted set, no live mutation or target/storage format change.

For a machine-readable edit handoff, add `set export-cues NEW.json` to the same admitted set, beside the optional WAV and MIDI exports:

```sh
build/take-shell --ram \
  'tempo 137; kick1 808 house1' stop 'save 1' drain \
  'preset house' stop 'save 2' drain \
  'set plan mix1:4 studyA7:1 mix2:1' \
  'set export native-set.wav' 'set export-midi native-set.mid' \
  'set export-cues native-set.json'
```

The versioned `littleseed.set-cues.v1` JSON contains only offline edit metadata: sample rate, MIDI PPQN, total frames, duration in rounded milliseconds, final MIDI tick, total PCM checksum and at most eight segment records. Each segment has its generic admitted source reference (mix slot or factory pad), source byte checksum and size, bars/BPM/integer microseconds per quarter, exact half-open frame range `[start_frame,end_frame_exclusive)`, duration in frames, rounded millisecond start/end/duration, MIDI start/end tick, and PCM checksum. No filesystem paths, session bytes, note events, raw audio or personal identifiers are written. Hashes are 32-bit diagnostic values, not cryptographic proof: source uses the existing FNV-1a byte checksum, PCM uses the existing FNV-style update over each unsigned 16-bit sample.

The cue export runs the same complete isolated PCM rehearsal before publishing and derives ticks from the **same segment timeline** as the MIDI exporter, so its frame edges and tempo markers line up with separately generated WAV and SMF from the unchanged draft. A wholly silent admitted set still has valid cues and optional WAV even when MIDI export correctly refuses an empty note trace. The JSON does not promise a MIDI file exists. Total duration remains ≤60 seconds, metadata is bounded to 8,192 bytes, and the existing verified same-directory no-replace writer is used with `.ls-set-pending/cues.json`. New lowercase `.json` with an existing parent; existing destinations/stages and partial writes are refused. Drafts and live engine are not changed.

For visual sidecars or a video editor, use the documented sample-rate timebase: seconds = exact frame index / sample rate, or use the rounded millisecond fields for convenient manual markers. Each millisecond value is rounded independently from exact frames (ties up), so rounded start + rounded duration can differ from rounded end by 1 ms. MIDI tick rounding retains the segment-local rule above; compare actual files at the same admitted snapshot and manually align their first frame/beat. This is offline timing metadata, **not** a measurement or calibration of physical MDMA, LittleSeed, visual device, USB, BLE or speaker clock synchronization. No device or DAW session was modified or qualified.

The host consistency test decodes each emitted WAV and SMF independently, checks cue source checksum/size against the plan and other exports, exact segment frame/PCM hash and tempo/tick markers, deterministic JSON across slot overwrite, silent/max-duration sets and failed publication without a partial final JSON.

### Native saved-mix cue feasibility: record size and bounded arena (host audit)

```sh
make build/session-budget
build/session-budget
```

This is a sizing/proof tool, not a device command. It loads all 104 actual generated factory records and re-saves via the existing Session codec; measures synthetic dense mixes assembled through accepted native console commands; and exercises a host-only packed two-record arena with a disposable validator engine. No user NVS, audio files, SD, target firmware, partition or driver is accessed.

| Actual host record | Bytes |
|---|---:|
| Factory record median / p95 / min–max (104, upper median) | 858 / 923 / 633–953 |
| Re-saved factory distribution | identical, total 86,863 |
| Empty / Acid / House / Dusk | 515 / 663 / 735 / 648 |
| Eight tracks, 512 edited steps, 128 locks | 3,875 |
| Plus 20 saved drone slots | 4,337 |
| Plus all 12 bindings of 237 command bytes each | 7,150 |

These are actual generated/saved synthetic bytes, not a claim about a user's existing records or mathematical maximum. Capacity is 12,288 data bytes per Session plus 4-byte length. The pinned target partition CSV has a shared NVS partition of only 0x5000 (20,480 raw bytes, before pages/entries/other namespaces). Four of the measured heavy records would already need 28,600 bytes of raw payload, so four arbitrary large records are not guaranteed to fit; actual NVS free pages and write recovery need an authorized target check.

#### Static layout and conditional headroom

Existing actual ESP32-S3 ELF/DWARF artifacts (stock/independent BLE, USB profiles; pinned ESP32 core3.3.10) show Session buffer 12,292 bytes, Terminal 111,648 stock /112,256 with native MIDI capture, Hotkeys 6,672 bytes, triple render buffers 1,536 bytes, NativeEvent 264 bytes, ScreenState 872 bytes, AudioStats 216 bytes. Two task stack requests are 16,384 bytes each. Common queue payloads alone are 8×264 commands + 1 bool +872 screen +216 audio stats =3,201 bytes, excluding RTOS structures/heap overhead. BLE queue payloads add 1,996 bytes (8×76 RX,96×12 TX,12 link,8 fault,28 status,176 reports,12 monitor); USB queues add 1,872 bytes (16×20 RX,8×20 ignored,96×12 TX,12 link,8 fault,28 owner status,180 report,12 monitor). SDK/speaker/DMA/BT/USB heaps, task controls, stack peaks, allocator fragmentation and other dynamic memory are not accounted for.

Latest independent compile-only profile sizes recorded in this branch (root composed LS82 pinned links; separate SD+RTOS snap profile) give these **nominal arithmetic** estimates, not measured heap:

| Profile (never combined with others) | Linked globals / 327,680 | Nominal remainder | After 2 extra full Sessions (+24,584) | After modeled packed arena (+8,220) |
|---|---:|---:|---:|---:|
| Stock | 164,404 | 163,276 | 138,692 | 155,056 |
| BLE | 172,460 | 155,220 | 130,636 | 147,000 |
| USB | 199,572 | 128,108 | 103,524 | 119,888 |
| SD+RTOS | 182,028 | 145,652 | 121,068 | 137,432 |

The generic compile profile leaves the PSRAM menu disabled (no BOARD_HAS_PSRAM define); although the UI asks M5GFX to use PSRAM, the pinned M5GFX SpriteBuffer allocator falls back to DMA/internal memory on failure. Its default RGB565 240×135 sprite is approximately 64,802 allocated payload bytes (before alignment/allocator overhead). Illustratively subtracting both requested stacks, common queue payload, profile BLE/USB payload and that sprite from the nominal packed remainder would leave only about 44,233 bytes BLE and 17,245 USB, **before** all remaining framework/audio/controller/allocator costs. These numbers are conditional subtraction examples, not evidence that such contiguous space is available. In particular a second Terminal of ~112 KiB is not an acceptable design for this feature. BLE also has only 18,653 bytes of spare application flash in the linked profile; no extra firmware was built for this audit.

#### Design proof and non-admission decision

The host-only packed pair retains **one** 8,192-byte array plus two bounded record descriptors and state (actual object 8,220 bytes, no heap/pointer inside it). It does not allocate a second draft or expose a partial pair. Explicit clear is required before replanning an admitted pair. In the audit, one 7,150-byte heavy mix plus largest factory record (953) fits at 8,103 bytes (89 spare); the heavy mix plus 4,337-byte mix is refused (11,487 combined). Corrupt second source, invalid source sizes and source mutation after admission leave no partial ready pair; an admitted snapshot is unaffected by later mutations to its source records. A saved sampler patch/lock is rejected because Session does not preserve volatile PCM, while an explicitly identified immutable factory source can use the builtin sampler in the fresh host engine. Native Session loading currently preserves a captured RAM take across scenes, so a device implementation would need an explicitly bound source or reject uncertain sampler references, not silently assume the host builtin.

The existing Session load/play and Player rendering proof compares packed sources with independent direct Session loads frame-for-frame across two bar boundaries. This uses an isolated validator Terminal on the **host only**. The native implementation does not yet have a public side-effect-free validation/metadata API: Session::validate is private and reads current Terminal fields while traversing a record, then applyValidated resets voices/settings. Do not call it from UI concurrently or use a second scratch Terminal on target.

The historical first proposal was stopped-only metadata preflight with the existing shared sessionSlot and one-flight UI→owner loan/ACK, initially considering the NVS read before the loan. That ordering is superseded by the actual [stopped owner reservation](#standalone-stopped-only-saved-slot-metadata-probe) below: no NVS read before the owner grants the exclusive stopped reservation. The owner validates the full Session without applying; merely checking the record checksum is insufficient. A metadata-only slot reference is not an immutable playback plan after the buffer is reused; re-read/revalidate at a separately explicit load or retain bytes. For a future two-record plan the single arena would be additional static memory, UI stages only while unloaned, owner validates each complete bounded snapshot, ready epoch is published only after both accepted, explicit clear/replan waits for owner ACK. Playback would use retained validated bytes with no NVS read, heap allocation or copied scratch engine in render. Source identity and lifetime must be checked, follower/transport roles guarded, and hotkey restoration policy specified separately. No native code is proposed as release-ready: measure free/minimum internal heap, largest block, both stack high-water marks and validation/apply time under the intended separate profile, with sprite/speaker/radio active, before adding an arena or claiming cue transitions. Keep current host set rehearsal as the safe workflow meanwhile.

### Clean committed-tree integration preflight (host only)

Run `tools/consolidation-preflight.sh BASELINE_COMMIT CANDIDATE_COMMIT`
from a local checkout to compare an ancestor with an exact candidate.
It creates disposable local clones, compiles fresh host binaries, runs
the candidate's native/source suite and compares factory bytes and all
104 reference scene frame counts and PCM fingerprints. It never opens
devices, downloads dependencies, flashes, or publishes. Timing is host
only; stock/opt-in target links, real browser/hosted CI and physical
audio/storage/MIDI qualification are separate gates.

### Standalone stopped-only saved-slot metadata probe

An isolated `SEED_SESSION_INSPECT_PROBE` build exposes a small read-only native command `slot info 1` through `slot info 4`. This is **not** set playback, not a new slot format, and is deliberately not combined with BLE/USB/SD/RTOS probes. The stock build has neither the new command nor its renderer-side metadata fields. Compile-only example with the pinned toolchain:

```sh
./tools/build-arduino.sh --build-property 'compiler.cpp.extra_flags=-DSEED_SESSION_INSPECT_PROBE'
```

Explicitly stop first, then request `slot info N`. The latest stopped screen snapshot and empty UI command FIFO are only a preliminary check: the UI first enqueues a reserve request and **does not read NVS** until the actual audio owner has acknowledged an exclusive stopped reservation (not running or paused). A previously dequeued Play can therefore cause a refusal, but cannot race the storage read. While the reservation is held, the owner rejects all ordinary events, retains the stopped transport and keeps its ordinary bounded render/screen loop; the UI blocks new owner commands and lends only the **existing** Session slot for an explicit validate or cancel close. Only after that close does the owner release the reservation and send the existing one-flight ACK. No additional Session buffer, engine, queue, audio allocation, persistent set or timeout-based optimistic grant. The owner uses the same Session decoder/ranges/checksum as a normal load but never calls apply, changes hotkeys, clears Player, starts transport or writes NVS. A failed/empty/oversized read closes via cancel; a malformed record fails full validation, not just its checksum.

Display example: `M1 551B v2 137BPM T1 layout-ok`. The fields are slot, actual bounded record bytes, format version, stored BPM, count of enabled sequencer tracks, and a conservative layout indicator. `sample-ref` means at least one base grain/slice oscillator (including a dormant patch) or oscillator step lock refers to sample playback whose volatile PCM is not in the record. `no-clock` means no enabled sequencer track. `layout-ok` merely means the validated record has a sequencer track and no such sample reference; it is **not** immutable cue admission, actual playback readiness, a memory reservation, or permission to load. The owner metadata also contains the full-record FNV-style 32-bit diagnostic checksum, identical to the host set source checksum; the compact device display omits that hash.

The host RAM-slot harness rehearses the same bounded service without any NVS/device I/O:

```sh
make build/take-shell
build/take-shell --ram 'tempo 137; kick1 808 house1' stop 'save 1' drain \
  'slot info 1' drain 'set plan mix1:1' 'set show'
```

Host output includes the source checksum and flags. Tests inspect actual v2 records and a structurally equivalent checksum-correct v1 synthetic fixture, detect both base and locked sample references, refuse running/paused/malformed/truncated/range-invalid records (even when a new checksum is supplied), and show unchanged live serialized mix and 8,192 PCM samples. The FIFO/ACK rehearsal verifies source hash against admitted set metadata without loading the slot or consuming any of the live engine's samples. The RAM harness uses the same two-phase exchange and only copies its saved record after an actual owner grant; `tick` can expose the two phases and `slot cancel` dismisses one in flight. The deterministic NativeQueue/Player test models Play already dequeued with the UI still seeing stopped/empty, verifies actual owner refusal with zero reads, rejects queued Play/Stop while held, checks a full FIFO retains and retries the exact close, verifies stopped rendering, tests cancellation/failed reads, and permits a fresh command only after release. The previous stale foreground ACK behavior is still covered: a later command does not lose its busy or feedback to an old inspection completion.

Use `slot cancel` to cancel before grant (or dismiss an already closing read-only inspection). A deliberate new keyboard/UART intent also dismisses the old inspection; the UI always drains and closes the loan. Physical Stop or explicit `stop` during inspection records a pending Stop, prevents new ordinary enqueues, and delivers the actual Stop after reservation closure/refusal, retrying if the FIFO is full; once accepted, only still-current Stop feedback changes from pending to queued. Plain lowercase Stop with surrounding whitespace is recognized; legacy destructive `stop()` and compound commands are not converted or deferred. It does not claim to have stopped transport before the actual owner applies a Stop; if the initial owner grant is refused because a queued Play won, the pending Stop is still delivered. A read-only NVS call happens synchronously on the UI task, so there is no promise of mid-call keyboard responsiveness; cancellation during the close phase cannot undo an already finished read. There is no timeout that returns a loan or allows transport while the UI may still be reading. If the owner/UI task fails permanently an explicit restart is required rather than silently granting access.

This is a software stopped-transport reservation, not certification of physical audio silence at the speaker (already accepted DMA/speaker buffers may drain), NVS/cache-stall behavior, power-loss recovery, real-time physical latency, BLE/USB coexistence, or arbitrary cue playback. No NVS operation occurs in the owner/render path; no flash.

Compile-only evidence for this isolated probe (Arduino CLI/core/libraries as pinned above): 976,623 program / 164,476 globals, +2,248 flash bytes and +72 static RAM bytes against stock 974,375 / 164,404; app 976,768 bytes, SHA256 `5ee27a28cc84bd53f977da83dd739e655462babee10c1532bccb9f2c83ff6445`. Fresh stock link retained exact footprint; stock SHA256 `602614b139a6f0eff2ff78e0bc31af84e93749f2b23cb1166624ff59b3a13bc2`, slot-info strings and symbols absent. The stopped reservation plus deferred Stop presentation added 1,288 program bytes and 8 global bytes over the previous foreground-safe inspection probe. The synthetic 7,150-byte dense record also inspects as 137 BPM, eight sequencer tracks, no sample reference, source hash `eba2d5f1`, without changing the stopped metadata owner's 136 BPM mix. Full host/factory 104 PCM and state hashes, 36 take-shell tests and ASan/UBSan library suite passed. These are compile/host observations, not physical validation of flash timing, heap availability, or the UI on hardware.

### Follower cadence qualification (BLE and USB)

A dropped F8 remains a dropped source pulse; the follower never reconstructs
it or advances beyond accepted clocks. The estimated BPM is explicitly
unknown (`-- BPM` in BLE/USB status) after an interval outside 8–70 ms
or a more-than-1.5× discontinuity between consecutive plausible gaps.
It reacquires after 24 consecutive clean intervals. Local audio timing
uses the prior provisional tempo until a qualified estimate; the native
follower's phase remains driven only by accepted F8. A legitimate queued
tempo change also invalidates the estimate temporarily, rather than
inventing intermediate tempo or clocks.

Host actual Terminal/Player→Leader→native BLE/USB packet codec→Follower
replay at 140 BPM reproduced a single omitted original F8 (430 source,
429 accepted) producing 24 incorrect BPM observations on each profile.
The new guard yields zero wrong observations, reports unknown, reacquires
140, and reacquires a subsequent real queued 40 BPM change. Clean native
40/240 BPM source traces consumed 129/769 pulses each without echo or
phase invention. These are host cases, not measured physical timing or
proof that every missing packet can be inferred from a gap.
