# littleseed changelog

## 0.9.0 source candidate — original exercises (not released)

- Replace historical reference masks and melodic tables with independent generic exercises; keep pattern IDs, scene addresses and v1/v2 schema.
- Remove previous reference datasets and archived firmware binaries from the current source tree, without changing prior Git history.
- Existing immutable set recipes still reject changed source bytes; rebuild stale recipes explicitly.
- Compile/test/provenance gates remain active. Public artifacts, hosted comparisons and release packaging are blocked until the candidate distribution gate is deliberately cleared.


[Install and verify](docs/install.md) · [Roadmap](docs/roadmap.md)

## 0.9.0 · In preparation

- Expand live editing, sample preparation, session inspection tools and offline production checks. Preserve the existing scene and session formats.
- Keep BLE and USB MIDI in separate opt-in builds. Each has explicit leader and follower roles, channel-scoped monitor volume and recovery diagnostics.
- Add local sample-map undo and redo to the SD/RTOS profile. The default firmware does not include experimental MIDI or storage profiles.
- Identify the stock application in diagnostics and document the [remaining binary distribution review](docs/firmware-inputs.md). Published downloads stay on 0.8.8 pending release.

## 0.8.8

- Update the ADV diagnostics label to 0.8.8. The audio engine, save format and flash layout are unchanged.
- Browser Studio gives piano keys and parameter controls more room on narrow screens. The piano roll exposes active notes to screen readers and long status messages wrap in the toolbar.

## 0.8.7

- The ADV-emu smoke command now rejects walkthrough and LCD capture options in UART0-only mode instead of starting the native USB Serial/JTAG path or silently producing no frames.
- Host audio regression tests accumulate PCM error energy in double precision. This changes the test measurement, not the audio engine.
- Documented the existing 0.8.6 M5Burner listing and distinguished the full flash image from the M5Launcher OTA application.
- The ADV audio diagnostics display 0.8.7. No changes to sound, controls, session formats or flash layout.

## 0.8.6

- Studio’s firmware button now downloads the latest stable application. The offline 0.8.5 simulator linked to 0.7.2. For a specific version use that release’s application and matching checksum manifest.
- The ADV audio diagnostics display 0.8.6. The audio engine, controls, saved projects and flash layout are unchanged.

## 0.8.5

- The native welcome screen offers an optional guided Acid Bloom demo. Enter still takes players straight to the console. Feedback now distinguishes applied changes, queued beat/bar changes and rejected commands.
- The native MIX, Orbit and Timeline panels have clearer labels and selection. Motion can be toggled on both rhythm views; Fold belongs to Orbit only.
- The live mixer supports relative moves, one-edit undo, rhythm-only factory scenes, short recordable gestures and generated pad voicings. A matching held pad chord can tie across a borrowed downbeat. Native song slots can preview saved factory chains without interrupting a mix.
- Parser scratch space is kept off simple command paths. DSP, sample rate, buffers and saved mix formats are unchanged by the RC5 refinements.
- Expanded host, emulator and recovery checks. Cardputer speaker timing, physical MIDI and SD persistence remain separate qualification work; the lossless WAV capture utility runs on the host.

The following entry records the last private release candidate before this version.

### 0.8.2-rc5 checkpoint

- **First play (ADV):** Tab starts the optional Acid Bloom walkthrough; Enter goes straight to the regular console. Learn a level move, undo and a next-bar rhythm change without leaving the mix.
- **Command feedback (ADV):** distinguish applied, next beat, next bar and rejected commands without changing the protocol or legacy syntax.
- **MIX:** clearer levels, sends, track state, selected channel and the transport header on the native LCD.
- **Orbit and Timeline:** both label the motion toggle; Fold only works in Orbit.
- **Parser memory:** reserve arrangement scratch only on the path that needs it. Record target frame sizes and the separate worst-case check; keep the audio, storage and USB/UART paths stable.

## 0.8.2-rc3 (unpublished)

- **Native pad ties:** opt into carrying a held, matching pad chord across a borrowed layer rhythm's downbeat without restarting the envelope or oscillator. The default remains off.

- **Song preview (ADV):** read a saved factory recipe without writing to storage or changing the running mix.
- **Captures (host):** round-trip the native sampler as lossless mono PCM16 WAV. Device SD access remains out of scope for this candidate.
- **Tools:** run the ADV-emu UART0 smoke test independently of the native LCD path, including from the Windows validation recipe.

## 0.8.2-rc (unpublished)

- **Live mixer:** a single performance control on an existing numbered track no longer needs space in the arrangement queue. A step edit follows a pending pattern at the beat or bar, and still works while the beat queue is full of sweeps. Level, Send and Cutoff support relative up/down moves and tab completion.
- **Live undo:** revert the last supported immediate step, level, send or cutoff edit without restarting the groove.
- **Layer scenes (ADV):** queue one factory rhythm onto a matching existing layer. Other tracks, tempo, harmony, synth and mixer settings stay in place.
- **Gestures:** record one layer's level, send and cutoff moves for 1–4 bars. Loop them on the step grid, or take over each control by hand. Takes are session-only.
- **Pad voicing:** opt into root, first inversion, second inversion or open voicing for generated pad chords. Existing notes, reference parts and saved mix formats are unchanged.
- **Factory songs (ADV):** save up to four chains of factory scenes separately from mix slots. Only playing a validated slot replaces the current mix.
- **Recovery:** test damaged session rejection during live playback, including corrupt checksums, truncated saves and invalid parameters.
- **Startup:** ease the leaf animation and reveal “it's just a little seed.” and “by mdmarinato” without extending startup or changing the skip gesture.
- **ADV-emu:** avoid the GPIO ISR registration that overflowed the guest IPC stack during keyboard startup. The physical keyboard continues using the vendor driver.
- **Verification:** add a controlled ADV-emu cold-boot probe and a [live command timing guide](docs/live-performance.md).

## 0.7.2

[Download and install](downloads/v0.7.2/README.md) · [Verification](docs/qualification.md)

- **Help** has eight topics. Ask for `help kick`, `help groove`, `help drone` or `help audio` on the ADV. Tab copies one example for editing.
- **Library** opens on the active pair. Enter returns without loading, A and B launch. The detailed mixer includes both drones and waiting states. Use 1–8 or 9/0 to select a slot and M to toggle mute.
- **Transport** cancels stale chains on every valid `preset empty`, including extra spaces. It validates the next factory scene before the transition.
- **Performance** caches fixed coefficients, hat partials and ORBIT geometry, skips silent filter work and refreshes the prompt only when needed. USB reports command, render, snapshot and speaker wait time separately.
- **Physical speaker retest pending.** Multitrack playback exceeded the block deadline on hardware. The revised engine caches voice settings, skips unused oscillators and effect taps, and runs the voice and mixer loops in instruction RAM. The `audio` panel identifies library scenes and counts blocks that miss the headroom target. [Hardware retest](docs/development.md#diagnose-audio-on-cardputer-adv)
- **Startup** shows a short leaf animation and the littleseed wordmark. Press Enter to skip straight to the console.
- **Cardputer ADV** keeps the prompt fixed and the transport visible with eight channels and two drones. The main mixer shows levels or playback states. Open `mix` for channel numbers, engines, patterns, levels and sends. Backspace dismisses a panel when the prompt is empty. The keyboard tracks individual presses, including Fn+Space.
- **Commands** now complete valid engine names for each instrument and suggest groove families, variations, kit patterns and step controls. Try `kick1 sound 9` followed by Tab. Clearing feedback keeps scene chains playing.
- **Playback** starts a sequencer added to a paused drone session and discards stale early hits on track rewind. Studio keeps the song position through invalid preset commands and accepts `pause`, `pause()`, `play` and `play()`. Live pattern changes and stereo exports smooth the transition between parts without shifting MIDI events.
- **Audio** links the limiter across both stereo channels after panning. Disabling all room effects clears old echoes. Drone filters and air levels track the Cardputer reference more closely across sample rates. Scene timing now follows elapsed samples.
- **Verification** adds audio regression tests, an offline endurance render, matched audition clips, MIDI reconnect checks and stronger checks for documentation links and release files. [Development guide](docs/development.md) · [Remaining checks](docs/roadmap.md)

## 0.7.0

- The shared C++ engine improves sine accuracy, blends retriggered notes, extends kick and bass tails and varies the metal response with hit velocity. The stereo room rolls off bass and damps the reflections. Existing mixes retain their settings and may sound different.
- [Studio](docs/studio.md) unifies starters and genre styles in Library. The A/B buttons name each variation and history restores the mix title.
- Live playback requests 48 kHz and displays the actual rate. Studio exports stereo 48 kHz WAV as dithered 24-bit PCM or 32-bit float. The demo pack includes both Night Garden renders.
- [Cardputer ADV](docs/cardputer-library.md) records the post-mixer signal in 16 bits. The native output remains mono at 22.05 kHz.

## 0.6.0

- [Cardputer ADV](docs/cardputer-library.md) gains a keyboard library, one-shot chains, ORBIT and a scrolling Timeline. The C++ score compiler builds 60 genre presets, 32 study pads and 12 crossovers.
- `rhythm`, `map` and `answer` edit cycles, repeated parameters, timing and response patterns. New native oscillators play grains or slices from a generated vowel or a short post-mixer capture. Captured audio stays in RAM.
- [Studio](docs/studio.md) adds Genres, ORBIT and 12 pairs of listening exercises. The demo archive contains three portable banks with 96 sessions verified against the firmware. Both engines support per-step 808 glide.

## 0.5.0

- [Studio](docs/studio.md) adds five workspaces, a piano roll, velocity, gate, probability, swing, signed microtiming and 128 parameter locks per mix.
- The shared engine adds 909-style drums, paired oscillators, envelopes, filter modes, LFO, PWM, FM, three-band EQ, compression, ducking and master effects. The browser has stereo output. Firmware retains the mono speaker path.
- Studio stores 64 pattern snapshots, up to 64 song sections, 16 local timbres and 32 recent edits. Launch pads with Web MIDI and export editable projects, stereo WAV or MIDI.
- The release includes Night Garden and two native demos. The new loader accepts 0.4 sessions. Physical performance, flash capacity and external MIDI hardware remain unverified.

## 0.4.0

- [Studio](docs/commands.md#studio) joins the Cardputer view with an editable sequencer, eight channel strips, live synth controls, two additive drone strips, a delay return and a master waveform.
- Three playable presets introduce [chord progressions and sound design](docs/commands.md#sound-design-and-chords). The drum models and 303 filter, accent and glide have new envelopes and voicing. [Audio measurements](docs/references.md#sound-and-calibration)
- Four local session slots store the mix, groove recipes, drone scenes and hotkeys. Loading starts stopped. Browser storage and Cardputer NVS are independent.

- The emulated Cardputer yields to the keyboard and display between PCM blocks when audio falls behind. The physical speaker path is unchanged.
- [Development checks](docs/development.md#development-loop) now cover an eight-pad mix with both drones, browser audio after pause and G0, and pause and resume on both ADV-emu consoles. Use `make setup` once and `make check` for the native and browser checks.

## 0.3.0

Four numbered groove recipes drive linked tracks. Both drones support scene controls. Lead and pad add sine, triangle and pulse. USB diagnostics report audio timing, queue underruns and heap use. The full-load test on a physical Cardputer ADV remains pending.

## 0.2.0

Introduced numbered tracks and dual drones. [Command guide](https://github.com/mdmarinato/littleseed/blob/v0.2.0/docs/commands.md)

## 0.1.1

The original command syntax shipped with a Launcher application and offline simulator. [Original guide](https://github.com/mdmarinato/littleseed/blob/v0.1.1/README.md)
