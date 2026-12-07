# littleseed and ADV-emu

This is the shared development plan and technical reference for littleseed firmware, its standalone simulator, and ADV-emu.

## Current status

| Project | Current beta | Scope |
| --- | --- | --- |
| littleseed | [0.0.2 beta](https://github.com/mdmarinato/littleseed/releases/tag/v0.0.2-beta) | Ten instrument types, seeded grooves, eight mixer channels, shared delay and sidechain, performance cues, live key analysis, an exclusive drone session and terminal hotkeys. |
| ADV-emu | [0.0.3 beta](https://github.com/mdmarinato/adv-emu/releases/tag/v0.0.3-beta) | Local QEMU, offline JavaScript and ZIP playback, 255-character serial input, and opt-in access from GitHub Pages. The official Pages deployment is pending. |

littleseed uses the same C++ engine in the ESP32-S3 build, the WebAssembly simulator and the native WAV renderer. ADV-emu boots the application binary in Espressif QEMU with its matching flash profile. littleseed's UART bridge supplies LCD state and mono PCM. Other compatible firmware can use QEMU's UART. Direct display, keyboard and codec support is still pending for firmware that uses the board peripherals.

The development build adds opt-in session harmony with `key()` and `transpose()`, and a startup prompt. These changes are planned for the next release. On the Cardputer and standalone simulator, press **Enter** at `> littleseed start`. In ADV-emu binary mode, send `littleseed start` through **Serial command** when it appears on the LCD. The `--help`, `-h` and `help` forms show startup guidance before launch and command help afterward. Use **Up** and **Down** to browse the last eight commands in the firmware or standalone simulator. `clear` and `cls` clear feedback during playback. `stop()` clears playback and returns to the open prompt.

## Tuning and tonal balance

| Layer | Current behavior |
| --- | --- |
| Kick and drums | The kick oscillator falls toward 49 Hz in `sub` and 54 Hz in `808`. Clap, snare, hats, shaker and percussion use fixed oscillators, noise or both. Their tuning is independent of the pitched tracks. These oscillator values are synthesis parameters. |
| Bass | The ordinary patterns default to A1. Generated grooves use A1, or F♯2 for the Subculture family, and select the root, fifth or octave while avoiding generated kick onsets. The direct Subculture preset plays the transcribed F♯4 and D4 events, including the source pickup overlap. |
| Lead and pad | A default lead uses A4, C5 and E♭5. The default pad uses A3, C♯4 and E4. These defaults can produce a C/C♯ clash when played together. Bass, lead and pad accept a single explicit MIDI pitch with `note=`. |
| Subculture harmony | The pad uses A major followed by E major. The two lead transcriptions share rhythm and differ in pitch. A major and F♯ minor are the source's unconfirmed tonal centers. Choose `lead(subculture)` or `lead(subculture_alt)` according to the reference being reproduced. |
| Drone | The exclusive session has its own root in hertz, scale, mood and tuning. The engine uses interval templates for `just`, `equal` or `drift` and adds a sub voice at half the root frequency. It clears rhythm tracks when it starts. |

The pitched instruments use equal-tempered MIDI frequencies. With session harmony enabled, generated pitches for bass, lead and pad share a major or minor tonic. The bass generator coordinates rhythm with the kick and selects the root, fifth or octave. Chord progressions and shared scale degrees across successive bars remain future work. Live key analysis can transfer an estimate from the pitched parts of the current mix to the drone session.

Each instrument has its own gain envelope, low-pass or high-pass filter, drive and tremolo. The channel fader, performance gain and sidechain shape the dry mix and the send to the shared delay. The final mono mix uses a master gain and sample clamp. There is no automatic loudness matching, tonal balance correction, or true-peak limiter. The drone has its own volume, safety cap and soft clipping.

### Reference renders

These are measurements of isolated 24-second native renders at 22.05 kHz in mono, starting from a fresh engine. Integrated loudness and true peak were measured with FFmpeg EBU R128. Loudness depends on the arrangement and gain settings.

| Scene | Integrated loudness | True peak |
| --- | --- | --- |
| House, 808 kick, clap and shifted 303 bass | −18.1 LUFS | −0.3 dBTP |
| Subculture, 808 kick, 303 bass, slide 3 lead and pad | −17.1 LUFS | −1.1 dBTP |
| Cosmic drone, seed 42, root 55 Hz and four voices | −33.9 LUFS | −20.5 dBTP |

```sh
make build/render
./build/render house.wav 24 'tempo(140) && kit(808) && kick(house) && clap(house) && bass(303, shifted)'
./build/render subculture.wav 24 'tempo(140) && kick(subculture,808) && bass(subculture,303) && lead(subculture) && pad(subculture)'
./build/render drone.wav 24 'drone(seed=42,mood=cosmic,root=55,voices=4,space=45,air=48,journey=1)'
ffmpeg -hide_banner -i house.wav -af ebur128=peak=true -f null -
```

The source values such as −6.7 LUFS, a 22 dB bass drop at the beat, and a pad level 6 dB below the lead are research references. Playback does not enforce those values. [Casepeat measurement plan](data/references/casepeat_subculture_midi_database.json)

## Roadmap

Expose each playback feature through the same lowercase terminal grammar before adding a visual control for it. Keep one command path for the firmware and simulator. Physical key labels such as `Aa` can retain their printed case. Record generated choices by seed and provide a manual command for the musical settings they vary.

1. **Verify on hardware.** Test the current binary on a physical Cardputer ADV with Launcher. Check prompt entry, hotkeys, long commands, channel routing, volume, cutoff, return and drone transitions. Run a one-hour sound and latency check. Verify the packaged ADV-emu setup on Windows.
2. **Extend generated arrangements.** Build on the session tonic, scale and transposition with progression changes and seeded variation across bass, lead and pad. Add per-step velocity and timing controls and give drum engines independent octave, envelope and resampling controls.
3. **Calibrate the audio.** Measure the kick spectrum and bass during and between beats, check pad and lead levels per scene, and set mix headroom and true-peak targets. Define separate playback targets for rhythm and drone after listening on headphones and the built-in speaker.
4. **Finish session controls.** Persist drone scenes and terminal pads, improve the mixer and drone views from their existing state snapshots, and measure whether stereo output and adaptive voice limits fit the hardware budget.
5. **Extend ADV-emu compatibility.** Deploy the Pages interface with the local-service connection. Model the ST7789 display over SPI, the TCA8418 keyboard over I²C, then I²S and codec audio. Verify the board models with a separate firmware that uses those drivers directly.

Native tests, Chromium and WebAssembly tests, ESP32-S3 builds, and Linux ADV-emu/QEMU smoke tests cover the current workspace. Those results cover the littleseed UART bridge. Physical Cardputer and Windows verification remain open.

### LauncherHub and USB installation

Use **littleseed** as the public name, `littleseed` as the repository name, and **mdmarinato** as the author. Keep the release asset name `little-seed-cardputer-adv.bin` stable so LauncherHub can track future releases by filename.

The 0.0.2 beta application binary is published and its SHA-256 matches the release checksums. Install it from the Launcher SD menu or the Web UI served by the Launcher already running on the device. The official Launcher Web Flasher installs Launcher itself over USB. ADV-emu boots the same littleseed application binary using the matching `flash-profile.zip`. [littleseed release and checksums](https://github.com/mdmarinato/littleseed/releases/tag/v0.0.2-beta) · [Launcher Web Flasher](https://bmorcelli.github.io/Launcher/webflasher.html)

1. **Verify the beta on a physical Cardputer ADV.** Install through Launcher, boot littleseed, enter `kick(techno,130,sub)`, check speaker playback, and confirm you can reopen Launcher. Record the Launcher version and installation method.
2. **Request a LauncherHub listing.** Open an issue in the Launcher repository with the name **littleseed**, author **mdmarinato**, MIT license, and **M5Stack Cardputer ADV only**. The current Launcher source uses the `cardputer-adv` device tag. Include the tagged `v0.0.2-beta` release, the direct application binary link, and the hardware test result. Use the description “Command-line drum machine, sequencer, and drone synth for the Cardputer ADV.” Confirm whether LauncherHub tracks GitHub prereleases, then check that the entry appears on the ADV and installs over OTA. M5Burner is another submission route. LauncherHub mirrors approved M5Burner entries. [GitHub listing precedent](https://github.com/bmorcelli/Launcher/issues/485) · [Release tracking guidance](https://github.com/bmorcelli/Launcher/issues/497#issuecomment-7346970628) · [M5Burner guidance](https://github.com/bmorcelli/Launcher/issues/488#issuecomment-7080802111)
3. **Add a standalone USB installer.** Build a separate full flash image with the matching bootloader, partition table, application and any other required flash parts. Test it from a clean flash on a physical Cardputer ADV and document its effect on an existing Launcher installation. Publish it under a distinct name and keep the application binary available for LauncherHub and ADV-emu.

## littleseed command reference

0.0.2 implements **33 engine commands** and one terminal hotkey command. The development build adds two engine commands for session harmony. The sequencer has ten instrument types and eight simultaneous mixer channels.

| Command example | Effect |
| --- | --- |
| `tempo(140)` | Set the session tempo from 40 to 240 beats per minute. |
| `kit(808)` | Select the session sounds. `808` gives the drums an 808-style kit and the bass a sine voice. `303` keeps the 808-style drums and selects a filtered saw bass. |
| `key(c, minor)` | Set the tonic and scale for automatic bass, lead and pad pitches. Development build. |
| `transpose(-12)` | Set the session transposition for pitched sequencer tracks. Development build. |
| `kick(techno, 808)` | Play a kick. Patterns include `techno`, `house`, `garage`, `psytrance`, and `subculture`. Sounds include `sub` and `808`. |
| `clap(steps=(5,13))` | Play claps on selected steps. Patterns include `house` and `psytrance`. |
| `snare(garage)` | Play a snare. Patterns include `garage` and `psytrance`. |
| `closed_hat(house)` | Play short hats. Patterns include `house`, `garage`, and `psytrance`. |
| `open_hat(steps=(3,7,11,15))` | Play longer hats. Patterns include `house` and `psytrance`. |
| `shaker(psytrance)` | Play a synthesized shaker. |
| `percussion(three_against_four)` | Play a percussion hit every three beats against the shared four-beat bar. |
| `bass(303, shifted)` | Play bass using `303` or `808`. Patterns include `psytrance`, `subculture`, `quantized`, and `shifted`. |
| `lead(subculture_alt)` | Play the source note events from `subculture` or its alternate reading `subculture_alt`. |
| `pad(subculture)` | Play sustained chords from the Subculture study. |
| `filter((kick,bass), cutoff=45)` | Set or sweep the filter on selected instruments. |
| `fx(all, drive=20, tremolo=15)` | Set saturation and beat-synced tremolo on selected instruments. |
| `kick.cutoff(from=10, to=40, seconds=20)` | Sweep the kick low-pass filter from 0 to 100 over 1–300 whole seconds. |
| `groove(house, variation=rolling, seed=42)` | Generate related rhythms for instruments using `pattern=groove`. |
| `mixer(club)` | Load the `clean` or `club` mixer settings. |
| `master(level=85)` | Set the final mix level. |
| `send_master(level=65, delay=90, feedback=30)` | Set the shared delay return level, time in milliseconds, and feedback. |
| `send((kick,bass), level=20)` | Set an instrument send to the shared return. |
| `sidechain(source=kick, targets=(bass), send=0)` | Duck the target with the kick envelope and silence the kick in the mix. |
| `mute(kick)` | Silence a layer at the next beat while its sequence keeps running. |
| `fade((kick,bass), to=40, seconds=4)` | Fade the performance gain to a percentage. |
| `fade_out(kick, seconds=2)` | Fade the layer to silence. |
| `fade_in(kick, seconds=2)` | Fade back to the last saved performance gain. |
| `return(kick, seconds=2)` | Restore the last saved performance gain. Omit the duration for a quick return. |
| `drone(seed=42, mood=dark, voices=4)` | Start an exclusive drone session. |
| `analyze()` | Listen to the rendered bass, lead and pad and report their dominant note and likely key. |
| `drone_mutate(amount=35)` | Introduce a seeded change to the current scene. |
| `drone_save(slot=0)` | Save the current drone settings in a session slot. |
| `drone_load(slot=0)` | Restart a drone from a saved slot. |
| `hotkey(fn+4, return(kick))` | Assign a terminal pad that can fill the prompt or execute directly. |
| `stop()` | Stop the sequencer immediately or fade out the exclusive drone session. |
| `help()` | Show command guidance. |

Type `(`, `)`, and `&` on the physical keyboard with **Shift + 9**, **Shift + 0**, and **Shift + 7**. The original `kick(techno,130,sub)` and `kick.cutoff(10-40,20s)` forms still work. They queue at the next beat when submitted without bar-quantized changes. A cutoff sweep needs an active kick or a kick in the same chain.

## Build and verify littleseed

Use a C++17 compiler and Make for the native checks and WAV demo.

```sh
make test demo
```

Build the ESP32-S3 target with Arduino CLI 1.4.1 and Espressif Arduino core 3.3.10. Install M5GFX 0.2.21, M5Unified 0.2.11, and M5Cardputer 1.2.0 in your Arduino libraries directory.

```sh
make firmware
```

The build creates `build/little-seed-cardputer-adv.bin` for Launcher and `build/flash-profile/` for ADV-emu. It uses a 4 MiB DIO flash layout on the Cardputer ADV's 8 MiB chip. Use `./tools/build-arduino.sh --libraries /path/to/libraries` for libraries outside Arduino's default directory. [GitHub CI](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)

Use Node.js 22 and Zig 0.15.2 to regenerate and test the standalone HTML.

```sh
python3 -m venv build/wasm
build/wasm/bin/python -m pip install 'ziglang==0.15.2'
export SEED_PYTHON="$PWD/build/wasm/bin/python"
npm --prefix simulator ci
npm --prefix simulator run build
npm --prefix simulator run check
npm --prefix simulator test
npm --prefix simulator run test:browser
python3 .github/check-references.py
```

The browser test uses installed Chrome, or Chromium specified with `CHROMIUM_PATH`. For manual browser testing over HTTP, run `python3 -m http.server 3002 --bind 127.0.0.1 --directory docs`. After updating the supported reference patterns, regenerate their tables with `python3 tools/generate-references.py`. Use `--check` to verify the checked-in tables.

The firmware, standalone HTML, and native renderer run offline. The simulator build uses a local snapshot of the pinned ADV-emu panel, controls, and Velxio artwork. The Arduino packages and libraries, Zig, and Node packages need to be installed or cached before an offline rebuild. [Local simulator assets and licenses](simulator/vendor/adv-emu/) · [Pinned ADV-emu revision](simulator/adv-emu.rev)

## Sequencing and sessions

### Reference database for 0.0.2

Keep the transcription in `data/references/` and cite the source by archive and filename. Store the original screenshots and archives outside the repository. For new batches, use an English JSON record with source metadata, `studies`, and a `metric_plan`. Each study records its source files, tempo, visible bars, grid, layers, variants, and open questions where applicable. Record zero-based steps within each visible bar and identify the bar separately. Use `null` for unknown values and label observations, estimates, and inferences. Keep measurements such as swing labels and spectral peaks in their source units. The earlier Casepeat import retains its original format and uses zero-based steps across the full loop.

- Four-bar Casepeat Subculture loop at 140 beats per minute. [Note events and metric plan](data/references/casepeat_subculture_midi_database.json)
- Psytrance grid, bass timing comparison, and kick-centered cycles. [First batch of rhythm studies](data/references/anexos_rhythm_studies.json)
- House drums, UK garage, techno three against four, and corroborating psytrance frames. [Second batch of rhythm studies](data/references/anexos_1_rhythm_studies.json)

### Play and edit a session

Use full English names and keep the instrument first. A named pattern provides a rhythm for one instrument. A step list lets you write that rhythm manually. Both forms can share a session.

```text
tempo(140)
kick(pattern=techno, sound=sub)
clap(steps=(5,13))
kick(steps=(1,5,9,13))
```

Run the lines one at a time. Adding the clap keeps the kick playing. The last line edits the kick rhythm and keeps its selected sound. Step 1 is beat 1. Steps 5, 9, and 13 are beats 2, 3, and 4. A manual pattern loops over 16 steps by default. Set `cycle=` to 1–64 steps for a different length, such as `percussion(steps=(1,7), cycle=12)`. Use `steps=()` to remove a layer and release its channel. An explicit `sound=` takes precedence over the kit for its instrument.

Bass, lead and pad accept a single pitch with `note=a1` or a list with `notes=(a1,c2,e2)`. The list repeats across the instrument's active steps in grid order. Use `notes=()` to clear a pitch override and play the pattern's pitches again. Notes accept flats, sharps, and MIDI numbers from 0 to 127. Drum commands use sound, rhythm and effects controls.

### Session harmony

In the development build, set a tonic and scale before starting the sequencer or change them during playback.

```text
key(f#, minor) && kick(house) && bass(303, shifted) && lead() && pad()
transpose(-12)
```

`key(minor, f#)` and `key(root=f#, scale=minor)` give the same result. Use `major` or `minor` and name the tonic without an octave. Bass uses the nearest tonic in its register, lead cycles through the chord tones, and pad voices the triad. Explicit `note=` and `notes=` values and the direct Subculture transcriptions keep their pitches under `key()`. Use `key(off)` to restore the patterns' original pitch selection.

`transpose()` sets an absolute offset from −24 to +24 semitones for bass, lead and pad, including explicit notes and Subculture transcriptions. Use `transpose(0)` to reset it. Notes that move outside the MIDI range wrap by octaves into range. The commands apply at the next bar during playback and stay set across `stop()`. Drums keep their own tuning. The drone session uses its own root and scale settings.

For quick entry, `kick(techno, sub)` and `kick(sub, techno)` both mean `kick(pattern=techno, sound=sub)` at the current session tempo. Each bare name must match a single kind of option for that instrument. If a name can refer to either a pattern or a sound, the terminal asks for `pattern=` or `sound=`. An unknown name produces an error.

Write commands, options, preset names and note names in lowercase. Use parentheses for calls and lists, commas to separate values, and `name=value` to identify settings that need a label. Spaces around the separators are optional. For example, `tempo ( 140 )`, `clap ( steps = ( 5 , 13 ) )`, and `stop ( )` all follow the same grammar. Named arguments may appear in any order. Bare values can change order when their meaning is unambiguous, as in `kick(sub, techno)`.

Join musical commands with `&&`. The terminal validates the full chain before applying any change. The first instrument starts the clock at beat 1. Pattern, kit and tempo edits take effect at the next bar in a running session. Enter `stop()` and `help()` on their own.

### Filters and effects

Every instrument accepts `cutoff=`, `filter=`, `drive=`, and `tremolo=` when starting or editing a loop. To change effects on an existing loop without editing its pattern, send a standalone effect command.

```text
bass(303, shifted, cutoff=32, drive=25)
filter(targets=(kick,bass,clap), mode=lowpass, from=20, to=65, seconds=8)
fx(all, drive=12, tremolo=20)
closed_hat.cutoff(55)
pad.fx(tremolo=40)
```

`filter(...)` and `fx(...)` accept one instrument, a list in parentheses of instruments, or `all`. They can prepare effects on silent instruments. `all` applies the same settings independently to each instrument. For a chain, write complete commands separated by `&&`. A standalone effect change takes effect on the next beat. A chain with pattern, tempo, or kit changes takes effect at the next bar during playback.

Cutoff is 0–100. Use `mode=lowpass` or `mode=highpass` to select the filter and `mode=off` to bypass it. Inside instrument commands, use `filter=` for the mode. Setting cutoff on a bypassed filter enables low-pass by default. For a sweep, give `from=`, `to=`, and `seconds=` from 1 to 300. The display's cutoff reading follows the kick. Drive and tremolo range from 0 to 100, with 0 disabling each effect. The signal passes through the filter, drive, and tremolo in that order, then mixes with the other instruments. Tremolo follows the shared beat. The shorthand `instrument.cutoff(...)` and `instrument.fx(...)` works on all ten instruments.

House and garage presets repeat their visible source bar. Psytrance bass uses the larger markers as playable steps. The shifted bass preset uses authored delays of one twelfth and one sixth of a sixteenth note. The screenshots establish that the second delay is larger. Swing offsets, velocities and the three obscured lead events remain untranscribed. The 303 and 808 voices are original approximations with locally synthesized audio.

### Generate groove variations

Choose a rhythmic family, a named variation, and a seed. Generate the kick, bass and supporting rhythms together so every layer uses the same arrangement. Choose kit and sound independently of the rhythm. Manual steps can replace any generated layer.

```text
groove(house, variation=rolling, seed=42)
kick(pattern=groove, sound=808)
bass(pattern=groove, sound=303)
clap(steps=(5,13))
```

The offline compiler reads the local JSON and writes the reference tables used by the shared engine. The generator supports `house`, `techno`, `garage`, `psytrance`, and `subculture`. Choose `straight`, `rolling`, or `broken`. Rolling fills out the bass and hats. Broken moves a kick hit and reshapes the bass and hats. Rolling and broken add seeded delays to even-numbered terminal steps. Rolling techno also gives the percussion its three-beat cycle. The seeded bass uses gaps in the generated kick pattern and chooses root, fifth, and octave notes. Direct reference presets keep their transcribed notes, including the Subculture pickup overlap. Changing the groove updates instruments set to `pattern=groove` at the next bar. Other instruments keep their programmed patterns.

### Mixer and routing

The mixer has eight instrument channels, a master, and one shared send master. On first use, an instrument takes the lowest free channel. Set `channel=1` through `channel=8` to place it directly. An occupied channel or a ninth simultaneous instrument produces an error. Edits keep the existing channel. Use `steps=()` to release it. `mixer(clean)` sets unity levels and zero sends. `mixer(club)` sets lower faders and a short shared echo. Both preserve channel assignments, patterns and sidechains.

```text
kick(808, channel=1)
bass(303, channel=2, level=85, send=15)
send(channel=2, level=25)
send_master(level=65, delay=100, feedback=30)
sidechain(source=kick, targets=(bass), amount=70, attack=5, release=120, send=0)
```

`level` is the channel fader. Channel `send` copies 0–100% of its post-fader audio to the shared delay, and `send_master(level=...)` controls the wet return into the master. The channel's direct signal remains in the mix. Set sends inline, with `send(channel=2, level=25)`, or by instrument name. Delay time ranges from 1 to 150 milliseconds and feedback from 0 to 85.

Sidechain listens before the source fader and uses the audio envelope to duck its targets. The sidechain command's `send` controls how much of the source stays audible through its own channel. `send=0` makes it a silent trigger, `send=20` lets a little through, and `send=100` retains its full channel signal. `amount` controls ducking strength. Attack is 1–500 milliseconds and release is 1–2000 milliseconds. Use `sidechain(source=kick, amount=0)` to clear that route. Routing edits take effect at the next beat, or at the next bar in a chain with a pattern edit.

The simulator shows occupied channels, instrument names, sounds, patterns, and signal peaks for channels and both buses. Hover on an instrument for its level, send, and current step. A silent trigger is labeled **sidechain only**, with its meter showing the input that drives ducking. Firmware displays channel positions and the C++ mixer snapshot exposes track step masks and meters for future interfaces.

### Live mutes and fades

```text
mute(kick)
return(kick)
fade_out((clap,bass), seconds=4)
fade_in((clap,bass), seconds=2)
return(all)
```

These commands use the same targets as the mixer effects. They change a separate performance gain, so the channel fader, send level, timing and pattern are preserved. The latest audible performance gain is saved when a fade changes it or a cue silences it. `return` and `fade_in` restore that saved gain. For example, a track faded to 55% and then muted returns to 55%. `fade`, `fade_out`, and `fade_in` default to one second. An explicit duration is 1–300 whole seconds. A mute or a return with no duration uses a short ramp to avoid a click.

Mute and fade affect the channel's signal and new audio on its send. Existing delay tails can decay, and a pre-fader sidechain keeps receiving its key. `steps=()` releases a channel and clears its saved gain. The simulator reports muted and fading states beside the channel name.

### Exclusive drone session

```text
drone(seed=42, mood=cosmic, root=55, voices=4, tuning=just, space=45, journey=5)
drone_mutate(amount=35)
drone_save(slot=0)
stop()
drone_load(slot=0)
```

Starting a drone clears the sequencer tracks and takes over the common audio output. Use `stop()` to fade out and go back to rhythm commands. A new scene also fades between seeds. Drone slots 0–9 retain scene settings until the app or device restarts.

The original shared C++ drone engine uses up to six paired wavetable voices with sub, body, halo and filtered noise. Separate seeded streams drive pitch, timbre, motion, events and noise. Slow breathing, pitch glides, a damped four-line reverb and the repeating arrival, bloom, suspend and dissolve phases evolve the scene continuously. For a given build and sample rate, starting with the same seed and settings reproduces the same stream. The session view shows seed, root, mood, scale, tuning, voice count, phase and output level.

| Setting | Values |
| --- | --- |
| `mood` | `classic`, `dark`, `bright`, `sacred`, `cosmic`, `minimal`, `industrial`, `nature` |
| `scale` | `open`, `suspended`, `minor`, `major`, `stack`, `dark`. The mood supplies the default. |
| `tuning` | `just`, `equal` for 12-tone equal temperament, or `drift` for seeded detuning around just ratios. |
| `root`, `voices` | Root in whole hertz from 28–220 or as a note from `a0` through `a3`. Omit it for a seed-selected root. Voices from 1–6. |
| `air`, `drift`, `time`, `bloom`, `space`, `sub`, `volume` | Macros from 0–100. `safe=on` caps the drone gain at 50% by default. |
| `journey`, `evolve` | Journey length from 1–60 minutes. Periodic mutation interval from 0–600 seconds. Zero disables timed mutations between journey loops. |

The drone session follows the supplied DRONEGEN brief. Inspiration includes tonic and interval layers and journeys from mdrone, mood-based generation from Mantice, and the browser-first workflow of Ambience. littleseed uses its existing mono output. Hardware endurance, stereo headphone output, persistent banks and adaptive voice throttling remain future work. [mdrone](https://github.com/gdamdam/mdrone) · [Mantice](https://github.com/bassimatte/mantice) · [Ambience reference at the reviewed revision](https://github.com/xow/ambience/tree/36901c2b776546ca40d679656f89fe9795aaecec)

### Live key analysis

```text
tempo(140) && kick(808) && pad(steps=(1), cycle=4)
analyze()
drone(key=detected, seed=42, mood=cosmic)
```

`analyze()` starts a fresh live reading of the engine's audible bass, lead and pad. It reports the dominant note and suggests a major or minor key when the recent pitch classes support one. The confidence meter represents how clearly one candidate separated from the others. `analyze(stop)` keeps the last reading. The detector uses the internal pitched channels before the shared delay send returns. Drum channels and microphone input are outside that path.

`drone(key=detected)` starts the analysis automatically while rhythm tracks are playing. It leaves the rhythm running while listening. When a key is stable, it fades the rhythm into silence and starts the exclusive drone session with the detected root in the C2–B2 octave. If only a dominant note is supported after several audible windows, the drone uses its open interval set. A drum-only mix waits for pitched material. Use `stop()` to cancel a pending transition. With playback stopped, the last frozen reading is available for reusing the key.

Detected drones default to equal temperament to match the sequencer. Their major and minor mutations use diatonic notes. You can still set a scale or tuning explicitly. A drone launched with `root=` uses that manual root.

### Terminal pads

```text
hotkey(fn+4, drone(seed=42, mood=dark))
hotkey(Aa+b, mute((kick,bass)))
hotkey(a+b, return(all, seconds=2))
hotkey(fn+4, clear)
```

A chord can use one alphanumeric key with modifiers or two distinct alphanumeric keys pressed together. Use the ADV key labels `fn`, `ctrl`, `Aa`, `alt` and `opt`. A hotkey accepts one command or a chain with `&&` inside the parentheses. Press the chord to fill the prompt for editing, then **Enter** to run it. **ctrl + fn + 4** executes the **fn + 4** pad directly. An explicitly assigned Control + Fn chord takes precedence. Use the virtual **fn** key in the simulator, or **Alt** as Fn on a desktop keyboard. Up to 12 pads are kept for the current session. The earlier `hotkey(key=fn+4, command="...")` form is also accepted.

## ADV-emu

The application mode assembles a private 4 MiB or 8 MiB virtual flash with the matching bootloader and partition table. The uploaded application bytes go into the factory or first OTA slot. Full flash mode accepts a merged image and can start without a profile. The release workflow assembles `little-seed-full-flash.bin` from the same verified application, bootloader and partition table, and lists its SHA-256 in `SHA256SUMS.txt`. Select **Full flash** in ADV-emu to load that release asset. QEMU receives a synthetic ADC calibration value in its virtual eFuse storage for ESP-IDF builds that expect factory calibration. All firmware processing is local.

The JavaScript runner accepts .js, .mjs, or a ZIP containing main.js. A module exports setup(M5), loop(M5), or both. The API includes LCD, keyboard, G0 and SIDE buttons, speaker, browser-backed SD, serial output and IR logging. JavaScript module examples can run on a static host. ZIP import uses a bundled copy of JSZip 3.10.1. [ADV-emu source and examples](https://github.com/mdmarinato/adv-emu)

### Build and verify ADV-emu

Run from the ADV-emu repository.

```sh
python3 -m unittest discover -s tests
node --test tests/speaker.test.mjs
python3 .github/check-references.py
```

The beta was tested with Espressif QEMU 9.2.2 on Linux. For a report, include the input format, firmware build, QEMU version and serial output. [Espressif QEMU setup](https://github.com/espressif/esp-toolchain-docs/blob/main/qemu/esp32s3/README.md)

The physical board adapter uses M5Stack libraries. The simulator uses a pinned local ADV-emu snapshot and the original Velxio board artwork. [ADV-emu licenses and attribution](https://github.com/mdmarinato/adv-emu#attribution-and-use)

## Windows setup for ADV-emu

These steps are for Windows x64. The beta was tested on Linux with Espressif QEMU 9.2.2. The full Windows workflow still needs verification.

### Download the files

Install Python 3.12 or later and save the other four files to **Downloads**. [Python for Windows](https://www.python.org/downloads/windows/)

- [ADV-emu 0.0.3 Beta ZIP](https://github.com/mdmarinato/adv-emu/releases/download/v0.0.3-beta/adv-emu-0.0.3-beta.zip)
- [littleseed 0.0.2 Beta firmware](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/little-seed-cardputer-adv.bin)
- [littleseed flash profile ZIP](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/flash-profile.zip)
- [Espressif QEMU for Windows x64](https://github.com/espressif/qemu/releases/download/esp-develop-9.2.2-20260417/qemu-xtensa-softmmu-esp_develop_9.2.2_20260417-x86_64-w64-mingw32.tar.xz)

### Start the local service

Open PowerShell and extract the archives. The flash profile supplies the bootloader and partition table for the littleseed application binary.

```powershell
Set-Location "$HOME\Downloads"
Expand-Archive .\adv-emu-0.0.3-beta.zip -DestinationPath .
Expand-Archive .\flash-profile.zip -DestinationPath .
New-Item -ItemType Directory -Force .\esp-qemu | Out-Null
tar -xf .\qemu-xtensa-softmmu-esp_develop_9.2.2_20260417-x86_64-w64-mingw32.tar.xz -C .\esp-qemu

$qemu = (Get-ChildItem .\esp-qemu -Recurse -Filter qemu-system-xtensa.exe |
  Select-Object -First 1).FullName
& $qemu -machine help | Select-String esp32s3
```

Once the machine list shows `esp32s3`, start ADV-emu and keep PowerShell open while you use it.

```powershell
Set-Location .\adv-emu-0.0.3-beta
py -3 -m server.run --profile ..\flash-profile --qemu "$qemu"
```

### Load the firmware and play a kick

1. Open [the local ADV-emu interface](http://127.0.0.1:3003/) in Chrome or Edge.
2. Select **ESP32-S3 binary**, choose **Application**, and open `little-seed-cardputer-adv.bin`.
3. Click **Run QEMU**. If the board LCD shows `> littleseed start`, send `littleseed start` in **Serial command** to open the session. Then enter the following line and click **Send**.

   ```text
   kick(techno,130,sub) && kick.cutoff(10-40,20s)
   ```

The firmware plays one sub kick per beat at 130 BPM and sweeps the cutoff from 10 to 40 over 20 seconds. Click **G0** to stop the kick or **Stop** to end the QEMU session.

For a quick audio test, open the standalone HTML in your browser and enter the same command. [littleseed browser simulator](https://github.com/mdmarinato/littleseed/releases/download/v0.0.2-beta/simulator.html)

### GitHub Pages deployment

ADV-emu 0.0.3 beta supports the connection with `--allow-pages`. The official deployment remains pending. Enable Pages for the ADV-emu repository using **Settings → Pages → Deploy from a branch → main → / (root)**.

```sh
python3 -m server.run --profile /path/to/flash-profile --allow-pages
```

From the hosted interface select **ESP32-S3 binary** and **Connect to local ADV-emu**. Grant local network access if the browser asks. Keep the service on port 3003. If the browser blocks the connection, open http://127.0.0.1:3003/ to run it locally. [Expected Pages URL](https://mdmarinato.github.io/adv-emu/)

## License and credits

littleseed's original code is MIT. The bundled standalone browser work includes GPL-3.0-only board controls from **ADV-emu by mdmarinato** and AGPL-3.0-or-later Cardputer ADV art from **Velxio by David Montero Crespo**. The HTML embeds the license texts. [littleseed license](LICENSE) · [ADV-emu](https://github.com/mdmarinato/adv-emu) · [Original Velxio asset](https://github.com/davidmonterocrespo24/velxio/blob/a7336ecd038c066bec0d33cba4edae4fb727796b/docs/img/boards/cardputer-adv.png)

Design references are archived locally with their upstream commit and license. The synthesis implementation is original littleseed code.

- **Aciduino** for independent bass and drum step sequencing. [Upstream](https://github.com/midilab/aciduino) · [Local snapshot](data/references/upstream/aciduino/)
- **AcidBox** for concurrent acid bass and drum synthesis on ESP32. [Upstream](https://github.com/copych/AcidBox) · [Local snapshot](data/references/upstream/AcidBox/)
- **BoomBaby** for shaping the kick's sub oscillator and transient separately. [Upstream](https://github.com/auditive-tokyo/BoomBaby) · [Local snapshot](data/references/upstream/BoomBaby/)
- **DaisySP** for embedded oscillator, envelope, noise, and filter design. [Upstream](https://github.com/daisyaudio/DaisySP) · [Local snapshot](data/references/upstream/DaisySP/)
- **acidflow** for terminal-first step sequencing and resonant bass synthesis. [Upstream](https://github.com/1ay1/acidflow) · [Local snapshot](data/references/upstream/acidflow/)
- **ESP32Synth** for ESP32 voice mixing and block streaming. [Upstream](https://github.com/danilogcrf2-oss/ESP32Synth) · [Local snapshot](data/references/upstream/ESP32Synth/)
