# LittleSeed — local development checkpoint 01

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

## Next autonomous checkpoints (all local)
1. Add a bounded, owner-task memory transfer of canonical take bytes to the native engine without changing saved mix format; prove import/restore and no audio/transport regression with host tests before exposing any I/O.
2. Build a disposable file-backed transaction model (temporary file, validation, no overwrite, interrupted-write recovery), test absent/full/media-removal simulation. Keep filesystem I/O on the UI task.
3. Explore Cardputer ADV SD mounting/ownership using pinned board libraries only after pin mapping and actual hardware limitations are confirmed; never flash hardware or claim board timing from host results.
4. After safe take persistence foundation: broaden pad chord ties under explicit opt-in, preserve factory PCM, verify chain and MIDI parity. Continue with `make test check-sources`, `make check` if dependencies available, `make soak` and exact before/after native output fingerprints.

No automatic push, publication or external contact. Resume from this directory, retaining local source and tests.
