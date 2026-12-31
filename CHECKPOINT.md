# LittleSeed — checkpoint 02/100

Base for the sequence: `71d942e`; previous checkpoint: `594cfe5`. Work is on `dot/checkpoints`, not main. No release, tag, version change or device flash.

## Completed
- Added native owner-task `Terminal::importTake` / `exportTake` with caller-owned canonical WAV memory, exact signed PCM16, native-rate check, idle guard, explicit capture-cancel guard and transactional rejection. No new engine buffer, storage I/O, mix serialization or render-loop changes.
- Wired the real host renderer to `--take TAKE.wav --edit 'patch 1 osc 6'` (grain) or oscillator 7 (slice); the take is loaded before voices start. It uses exclusive output creation for audition mode and rejects malformed input/invalid edits before opening output.
- `capture-wav record` now stops the owner and exports through the same guarded engine API.
- Automated native tests cover wrong rate, incomplete capture, running/paused rejection, exact transfer, unchanged session bytes, factory-scene persistence, audible grain/slice difference, and bit-identical unaffected drum mix. CLI tests exercise generated-tone take audition and no overwrite/rejected input.

```sh
make build/capture-wav build/render
./build/capture-wav import input.wav build/take.wav 250
./build/render build/preview.wav 2 'bass1 303 house1' --take build/take.wav --edit 'patch 1 osc 6'
```

## Evidence
- `make test check-sources` passed, including owner transfer and actual renderer CLI tests.
- `python3 tools/compare-scenes.py build/benchmark-checkpoint01 build/benchmark --rounds 1`: all 104 factory PCM hashes and frame counts identical. The single-round timing is not a hardware benchmark.
- `sha256sum -c build/checkpoint01-state.sha256`: factory_data.h and library.bin unchanged exactly. The original two-second Acid Bloom renderer output also matches the baseline byte-for-byte (SHA-256 `9c9caca5dc2d1c5b8f766714812360b686960b69173c61912ef917536892f47d`).
- `make soak`: 79,380,000 frames, peak 0.32581, zero full-scale samples, 111,648 bytes per Terminal and 51.71 s on this host (not a board measurement).
- Physical Cardputer ADV, real SD, firmware build and WebAssembly remain unverified. The on-device UI does not yet expose import/export, and an owner-task transfer time must be measured before any live transfer.
- Host operation is deliberately quiescent: running or paused transport rejects import/export, and stop clears active voices. An unfinished capture needs an explicit `sample builtin` cancellation before replacing it.

## Next checkpoint
1. Build standalone file-backed take persistence transaction with exclusive output, temporary validation and interruption/failure tests. Simulate absent, full, truncated and stale media; keep actual file I/O outside the render task.
2. Define a bounded UI/audio mailbox ownership handoff with one transfer at a time (not a second engine or format change); measure host copy and test busy/retry. Do not expose SD until mount/pin wiring and target timing can be validated.
3. Later checkpoint: qualified pad ties across whole-scene boundaries and dense soak/fingerprints.

---

# LittleSeed — checkpoint 01/100

Base: 71d942e (main, release 0.8.8 generation). Local branch: `local/wav-take-import`. GitHub push URL deliberately disabled; no remote writes, release, tag, version change, or device flash.

## Result
The first concrete advance toward persistent sample takes is a host-side bridge from ordinary DAW WAV files to the exact native take format. `capture-wav import INPUT.wav NEW.wav [START_MS]` accepts local RIFF PCM16 mono/stereo, 8–192 kHz; it downmixes, band-limits and resamples to 22,050 Hz, takes 8,192 mono frames (~372 ms), and zero-pads the ending when short. All chunk lengths are bounded; duplicates, invalid format, offset and corrupted input reject before opening output. Source remains read-only; existing outputs never overwritten. `copy` remains strict canonical/lossless. No sampler, firmware, renderer, mix slot or factory asset formats changed.

Example (with a locally provided WAV):
```sh
make build/capture-wav
./build/capture-wav import input.wav build/take.wav 250
./build/capture-wav copy build/take.wav build/take-copy.wav
cmp build/take.wav build/take-copy.wav
```

## Tests
- Before edits: `make test check-sources` passed (terminal, 104-scene library, audio, CLI/source checks).
- After edits: `make test check-sources` passed again, including all existing tests and the four new WAV regression groups: bit-exact signed PCM with odd metadata/data order, stereo and offset/padding, 48 kHz anti-alias rejection, malformed RIFF/invalid offsets/no overwrite. Generated mathematical tones only.
- `git diff --check` clean.
- Physical Cardputer ADV, Arduino firmware build, browser simulator and SD media have not been tested. Host-only change means the physical firmware remains unchanged.

## Historical next-step plan at checkpoint 01
1. Add a bounded, owner-task memory transfer of canonical take bytes to the native engine without changing saved mix format; prove import/restore and no audio/transport regression with host tests before exposing any I/O.
2. Build a disposable file-backed transaction model (temporary file, validation, no overwrite, interrupted-write recovery), test absent/full/media-removal simulation. Keep filesystem I/O on the UI task.
3. Explore Cardputer ADV SD mounting/ownership using pinned board libraries only after pin mapping and actual hardware limitations are confirmed; never flash hardware or claim board timing from host results.
4. After safe take persistence foundation: broaden pad chord ties under explicit opt-in, preserve factory PCM, verify chain and MIDI parity. Continue with `make test check-sources`, `make check` if dependencies available, `make soak` and exact before/after native output fingerprints.

No automatic push, publication or external contact. Resume from this directory, retaining local source and tests.
