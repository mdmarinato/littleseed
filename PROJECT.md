# littleseed

Project status and build guide. [Command guide](docs/commands.md)

## Current status

- **Published downloads** include the application binary for the native OTA WebUI in [M5Launcher 3.0.0 by bmorcelli (Pirata)](https://github.com/bmorcelli/Launcher/tree/3.0.0), the offline simulator and SHA-256 checksums. [Latest release](https://github.com/mdmarinato/littleseed/releases/latest)
- **littleseed** supports the native ST7789 LCD and TCA8418 keypad in ADV-emu v0.5.2. USB Serial/JTAG carries commands and 22.05 kHz mono PCM. UART0 remains available for stock QEMU and littleseed 0.0.3 beta. [Integration](https://github.com/mdmarinato/littleseed/pull/4) · [ADV-emu release](https://github.com/mdmarinato/adv-emu/releases/tag/v0.5.2)
- **Verified on Debian 13 x86-64 and Chromium** with both application and full-flash images. Virtual Enter opened the terminal, a 130 BPM kick played with a cutoff sweep, G0 stopped playback and reset restored the startup prompt. The UART0 fallback, native engine, standalone WebAssembly and CI firmware build also passed. [CI run](https://github.com/mdmarinato/littleseed/actions/runs/47948178274)

## Open work

| Priority | Pending | Completion check |
| --- | --- | --- |
| Next | Verify physical Cardputer ADV through Launcher | The previous application booted and played on a physical ADV. Verify fixed prompt placement, help navigation, and sequencer and drone playback together on the new build. Then check G0, reset and one-hour playback. |
| Next | Verify direct USB flashing and Launcher recovery | Test the merged image on hardware and record how to restore Launcher. The application binary is the Launcher input. |
| After hardware validation | Submit to LauncherHub | Use the verified release and application filename `littleseed.bin`. Keep the catalog name `littleseed`, author `mdmarinato`, MIT and Cardputer ADV support. [LauncherHub precedent](https://github.com/bmorcelli/Launcher/issues/485) |
| Compatibility | Verify Windows and hosted Pages connections | Boot and play via stock QEMU and UART0 on Windows. Test Pages-to-local upload and playback with `--allow-pages`. Follow native emulator platform support upstream. [ADV-emu guide](https://github.com/mdmarinato/adv-emu/blob/v0.5.2/README.md) · [ADV-emu plan](https://github.com/mdmarinato/adv-emu/blob/v0.5.2/PROJECT.md) |
| Audio | Measure headroom, timing and voice limits on hardware | Capture loudness, peak and underrun results for drums, bass, lead, pad and drone on speaker and headphones. Use the results to scope stereo output and adaptive voice limits. |
| Sequencing | Test track names and named options on hardware | Start tracks by name and change one option at a time with `sound=` or `pattern=`. Keep built-in patterns deterministic. Evaluate the generated groove workflow separately before adding more pattern names. |
| Sequencing | Extend pitched and rhythmic variation | Add chord progressions across bars, seeded pitched variations and per-step velocity and timing. Preserve manual patterns and seed reproducibility. Prototype byte-driven scale-degree selection for lead and pad on the existing step grid. [linuxwave reference](data/references/upstream/linuxwave/SOURCE.txt) |
| Sessions | Persist pads and drone banks | Save, restart and restore terminal hotkeys and drone scenes on device. |
| References | Complete unresolved transcriptions | Record swing offsets, velocities and three obscured lead events when source evidence is available. Keep unknown values as `null`. |

## Build and verify littleseed

Use C++17 and Make for the native test and WAV demos.

```sh
make test demo
```

For firmware, install Arduino CLI 1.4.1, Espressif Arduino core 3.3.10, M5GFX 0.2.21, M5Unified 0.2.11 and M5Cardputer 1.2.0.

```sh
make firmware
```

The application `build/littleseed.bin` and `build/flash-profile/` use a 4 MiB DIO layout on the 8 MiB Cardputer ADV. The release workflow packages the application for Launcher. The profile remains available in the firmware CI artifact for emulator testing. For custom library paths, use `./tools/build-arduino.sh --libraries /path/to/libraries`. [CI workflow](.github/workflows/ci.yml) · [Release workflow](.github/workflows/release.yml)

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
