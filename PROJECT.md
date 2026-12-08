# littleseed

Project status, command reference and build guide.

## Current status

- **Published downloads** include the application binary for the native OTA WebUI in [M5Launcher 3.0.0 by bmorcelli (Pirata)](https://github.com/bmorcelli/Launcher/tree/3.0.0), the offline simulator and SHA-256 checksums. [Latest release](https://github.com/mdmarinato/littleseed/releases/latest)
- **littleseed** supports the native ST7789 LCD and TCA8418 keypad in ADV-emu v0.5.2. USB Serial/JTAG carries commands and 22.05 kHz mono PCM. UART0 remains available for stock QEMU and littleseed 0.0.3 beta. [Integration](https://github.com/mdmarinato/littleseed/pull/4) · [ADV-emu release](https://github.com/mdmarinato/adv-emu/releases/tag/v0.5.2)
- **Verified on Debian 13 x86-64 and Chromium** with both application and full-flash images. Virtual Enter opened the terminal, a 130 BPM kick played with a cutoff sweep, G0 stopped playback and reset restored the startup prompt. The UART0 fallback, native engine, standalone WebAssembly and CI firmware build also passed. [CI run](https://github.com/mdmarinato/littleseed/actions/runs/47948178274)

## Open work

| Priority | Pending | Completion check |
| --- | --- | --- |
| Next | Verify physical Cardputer ADV through Launcher | Install the application, boot, enter commands from the keypad, play through the speaker and verify cutoff, mute and fade, routing and drone handoff. Record G0, reset and one-hour playback results. |
| Next | Verify direct USB flashing and Launcher recovery | Test the merged image on hardware and record how to restore Launcher. The application binary is the Launcher input. |
| After hardware validation | Submit to LauncherHub | Use the verified release and application filename `little-seed-cardputer-adv.bin`. Keep the catalog name `littleseed`, author `mdmarinato`, MIT and Cardputer ADV support. [LauncherHub precedent](https://github.com/bmorcelli/Launcher/issues/485) |
| Compatibility | Verify Windows and hosted Pages connections | Boot and play via stock QEMU and UART0 on Windows. Test Pages-to-local upload and playback with `--allow-pages`. Follow native emulator platform support upstream. [ADV-emu guide](https://github.com/mdmarinato/adv-emu/blob/v0.5.2/README.md) · [ADV-emu plan](https://github.com/mdmarinato/adv-emu/blob/v0.5.2/PROJECT.md) |
| Audio | Measure headroom, timing and voice limits on hardware | Capture loudness, peak and underrun results for drums, bass, lead, pad and drone on speaker and headphones. Use the results to scope stereo output and adaptive voice limits. |
| Sequencing | Extend pitched and rhythmic variation | Add chord progressions across bars, seeded pitched variations and per-step velocity and timing. Preserve manual patterns and seed reproducibility. Prototype byte-driven scale-degree selection for lead and pad on the existing step grid. [linuxwave reference](data/references/upstream/linuxwave/SOURCE.txt) |
| Sessions | Persist pads and drone banks | Save, restart and restore terminal hotkeys and drone scenes on device. |
| References | Complete unresolved transcriptions | Record swing offsets, velocities and three obscured lead events when source evidence is available. Keep unknown values as `null`. |

## littleseed command reference

| Area | Examples |
| --- | --- |
| Terminal | `littleseed start`, `--help`, `-h`, `clear`, `cls`, `stop()` |
| Transport and kits | `tempo(140)` (40–240 BPM), `kit(808)`, `kit(303)` |
| Drums | `kick(techno,808)`, `clap(steps=(5,13))`, `snare(garage)`, `closed_hat(house)`, `open_hat(house)`, `shaker(psytrance)`, `percussion(three_against_four)` |
| Pitched tracks | `bass(303,shifted)`, `lead(subculture_alt)`, `pad(subculture)`, `key(f#,minor)`, `transpose(-12)` |
| Groove and effects | `groove(house,variation=rolling,seed=42)`, `filter((kick,bass),cutoff=45)`, `fx(all,drive=20,tremolo=15)`, `kick.cutoff(10-40,20s)` |
| Mixer | `mixer(club)`, `master(level=85)`, `send((kick,bass),level=20)`, `send_master(level=65,delay=90,feedback=30)`, `sidechain(source=kick,targets=(bass),send=0)` |
| Performance | `mute(kick)`, `fade((kick,bass),to=40,seconds=4)`, `fade_out(kick,seconds=2)`, `fade_in(kick,seconds=2)`, `return(kick,seconds=2)` |
| Drone and analysis | `analyze()`, `drone(key=detected,seed=42,mood=cosmic)`, `drone_mutate(amount=35)`, `drone_save(slot=0)`, `drone_load(slot=0)` |
| Hotkeys | `hotkey(fn+4,return(kick))`, `hotkey(fn+4,clear)` |

Press **Enter** at `>littleseed start`. **Up** and **Down** browse the last eight commands. `clear` clears feedback during playback. On Cardputer, use **Shift + 9**, **Shift + 0** and **Shift + 7** for `(`, `)` and `&`.

### Patterns and harmony

Use lowercase commands and values, commas between arguments, and parentheses for both calls and lists. Whitespace around separators is optional. `kick(techno,sub)`, `kick(sub,techno)` and `kick(pattern=techno,sound=sub)` are equivalent. Use named arguments if a value is ambiguous. The engine validates a whole `&&` chain before applying it. Commands start at beat 1. Pattern, kit and tempo edits during playback queue for the next bar. Enter `stop()` and `help()` on their own.

Manual patterns use one-based steps and a 16-step cycle by default. Use `cycle=1` through `cycle=64` to change the length. `steps=()` removes the layer and frees its channel. An explicit `sound=` overrides the kit. Bass, lead and pad accept `note=a1` or `notes=(a1,c2,e2)` with note names or MIDI values 0–127. `notes=()` restores pattern pitches.

`groove(house,variation=rolling,seed=42)` generates a shared arrangement for instruments set to `pattern=groove`. Families are `house`, `techno`, `garage`, `psytrance` and `subculture`. Variations are `straight`, `rolling` and `broken`. Manual layers can play alongside generated layers.

`key(f#,minor)` sets the tonic and a major or minor scale for generated bass, lead and pad. Explicit notes and the direct Subculture transcriptions keep their pitches under `key()`. Use `key(off)` to restore the original pattern pitches. `transpose()` sets an absolute offset of −24 to +24 semitones for pitched tracks, including explicit notes. Both apply at the next bar and persist across `stop()`. Drums retain their tuning.

### Effects and mixer

- Each instrument accepts `cutoff=`, `filter=`, `drive=` and `tremolo=`. Standalone `filter()` and `fx()` accept an instrument, a list or `all`. The filter supports `lowpass`, `highpass` and `off`. Cutoff, drive and tremolo range from 0 to 100. A sweep uses `from=`, `to=` and `seconds=` from 1 to 300. Standalone effects queue at the next beat. A chain with a bar-quantized edit queues at the next bar. The cutoff display follows the kick.
- The mixer assigns the lowest available channel from 1–8, or accepts an explicit `channel=`. `send` feeds the shared delay after the fader. `send_master` controls the wet return. Delay ranges from 1 to 150 ms and feedback from 0 to 85. `mixer(clean)` restores unity faders and zero sends. `mixer(club)` applies lower faders and a short echo.
- Sidechain uses the source envelope before its fader. In `sidechain()`, `send=0` makes a silent trigger and `send=100` keeps the full source signal. Attack ranges from 1 to 500 ms and release from 1 to 2000 ms. Use `amount=0` to clear the route.
- Mute and fade change performance gain separately from channel faders. `return` and `fade_in` restore the saved audible gain. Fades default to one second and accept 1–300 whole seconds. Existing delay tails and pre-fader sidechain keys can continue.

### Drones and pads

The drone session clears sequencer tracks and takes the common audio output. A scene can use `root=` in 28–220 Hz or a note from `a0` through `a3`, 1–6 voices, and `tuning=just`, `equal` or `drift`. Moods are `classic`, `dark`, `bright`, `sacred`, `cosmic`, `minimal`, `industrial` and `nature`. Scales are `open`, `suspended`, `minor`, `major`, `stack` and `dark`. The `air`, `drift`, `time`, `bloom`, `space`, `sub` and `volume` macros range from 0 to 100. The safe mode caps drone gain at 50%. `journey` spans 1–60 minutes and `evolve` runs from 0 to 600 seconds. Slots 0–9 last for the current session.

`analyze()` reads the internal bass, lead and pad before delay. `analyze(stop)` freezes the last result. `drone(key=detected)` starts analysis and waits for pitched material if drums are playing alone. A stable key starts a drone in the C2–B2 octave after fading the rhythm. A strong note without a stable scale uses open intervals. `stop()` cancels a pending transition. Detected drones default to equal temperament and mutate within the detected major or minor scale.

Up to 12 terminal pads last for the session. Use one alphanumeric key with modifiers, or two distinct alphanumeric keys. Supported labels are `fn`, `ctrl`, `Aa`, `alt` and `opt`. A chord pastes its command or chain for editing. **Ctrl + Fn** runs an assigned Fn pad immediately, with an explicit Ctrl + Fn assignment taking precedence. Desktop **Alt** acts as Fn in the simulator.

## Build and verify littleseed

Use C++17 and Make for the native test and WAV demos.

```sh
make test demo
```

For firmware, install Arduino CLI 1.4.1, Espressif Arduino core 3.3.10, M5GFX 0.2.21, M5Unified 0.2.11 and M5Cardputer 1.2.0.

```sh
make firmware
```

The application `build/little-seed-cardputer-adv.bin` and `build/flash-profile/` use a 4 MiB DIO layout on the 8 MiB Cardputer ADV. The release workflow packages the application for Launcher. The profile remains available in the firmware CI artifact for emulator testing. For custom library paths, use `./tools/build-arduino.sh --libraries /path/to/libraries`. [CI workflow](.github/workflows/ci.yml) · [Release workflow](.github/workflows/release.yml)

### Test with ADV-emu

Extract the ADV-emu v0.5.2 runner and patched QEMU for Debian 13 x86-64. Run from the extracted runner directory. [ADV-emu setup](https://github.com/mdmarinato/adv-emu/blob/v0.5.2/README.md)

```sh
python3 -m server.run --qemu ./qemu-cardputer-linux-x86-64/bin/qemu-system-xtensa \
  --cardputer --console usb-serial-jtag --profile /path/to/littleseed/build/flash-profile
```

Open **http://127.0.0.1:3003/** and load the application, or choose **Full flash** for a merged image. Press virtual **ok** at startup, send `kick(techno,130,sub) && kick.cutoff(10-40,2s)` under **Serial command**, then use **G0** to stop. For littleseed 0.0.3 beta or stock QEMU, launch without `--cardputer` and use `--console uart0`. [Archived 0.0.3 Windows walkthrough](https://github.com/mdmarinato/littleseed/blob/v0.0.3-beta/PROJECT.md#windows-setup-for-adv-emu)

From the littleseed checkout, run `python3 tools/check-adv-emu.py /path/to/adv-emu-0.5.2` to check startup, PCM and stop on both console paths.

### Build the standalone simulator

Use Node.js 22 and Zig 0.15.2. Set `CHROMIUM_PATH` for an installed Chromium. Cached dependencies allow offline rebuilds. [Local panel snapshot and licenses](simulator/vendor/adv-emu/) · [Pinned revision](simulator/adv-emu.rev)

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

## Reference data and calibration

Keep source screenshots and archives outside the repository. Record English source metadata, `studies`, `metric_plan`, variants and uncertainties in the JSON. Use zero-based steps within each visible bar, with `null` for unknowns. Casepeat uses zero-based steps across the full loop. Regenerate the C++ reference tables with `python3 tools/generate-references.py` and verify with `--check`. [Casepeat Subculture](data/references/casepeat_subculture_midi_database.json) · [Rhythm studies I](data/references/anexos_rhythm_studies.json) · [Rhythm studies II](data/references/anexos_1_rhythm_studies.json)

The `sub` kick falls toward 49 Hz and the `808` toward 54 Hz. Ordinary bass defaults to A1. Generated Subculture uses F♯2, while the direct preset preserves the transcribed F♯4 and D4 events and pickup overlap. The default lead and pad can clash on C and C♯. Session harmony aligns generated parts. Direct Subculture pads move from A major to E major, and `lead(subculture)` and `lead(subculture_alt)` preserve the two transcriptions.

Reference measurements use fresh 24-second mono renders at 22.05 kHz and FFmpeg `ebur128=peak=true`. The master uses gain and a sample clamp. Source loudness and balance measurements are research references.

| Reference scene | Integrated loudness | True peak |
| --- | --- | --- |
| House with 808 kick, clap and shifted 303 bass | −18.1 LUFS | −0.3 dBTP |
| Subculture with 808 kick, 303 bass, slide 3 lead and pad | −17.1 LUFS | −1.1 dBTP |
| Cosmic drone, seed 42, root 55 Hz and four voices | −33.9 LUFS | −20.5 dBTP |

## License and credits

Original littleseed code by mdmarinato is MIT. The standalone HTML embeds GPL-3.0-only ADV-emu controls and AGPL-3.0-or-later Cardputer artwork by David Montero Crespo. [MIT license](LICENSE) · [ADV-emu](https://github.com/mdmarinato/adv-emu) · [Velxio artwork](https://github.com/davidmonterocrespo24/velxio/blob/a7336ecd038c066bec0d33cba4edae4fb727796b/docs/img/boards/cardputer-adv.png)

Original synthesis draws on locally archived design references. [Aciduino](data/references/upstream/aciduino/) · [AcidBox](data/references/upstream/AcidBox/) · [BoomBaby](data/references/upstream/BoomBaby/) · [DaisySP](data/references/upstream/DaisySP/) · [acidflow](data/references/upstream/acidflow/) · [ESP32Synth](data/references/upstream/ESP32Synth/) · [linuxwave](data/references/upstream/linuxwave/)

The drone session also draws on the supplied DRONEGEN brief. [mdrone](https://github.com/gdamdam/mdrone) · [Mantice](https://github.com/bassimatte/mantice) · [Ambience](https://github.com/xow/ambience/tree/36901c2b776546ca40d679656f89fe9795aaecec)
