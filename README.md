# Little Seed

A modular command-line rack-machine for the **M5Stack Cardputer ADV**. Maintained by **mdmarinato**.

**[Download Little Seed 0.0.1 Beta](https://github.com/mdmarinato/littleseed/releases/tag/v0.0.1-beta)** · **[Standalone browser simulator](docs/simulator.html)**

```text
kick(techno,130,sub) && kick.cutoff(10-40,20s)
```

Enter the line to play one sub kick per beat at 130 BPM while the filter opens over 20 seconds. Use `help()` to see examples and `stop()` to stop playback.

## Run the beta

- **Quick browser test.** Download the standalone HTML and open it in Chrome or Chromium. It embeds the same C++ audio engine as WebAssembly. Use **Up** to recall the last command and **Esc** to stop.
- **ADV-emu.** Download the firmware application binary and flash profile from this release. Start the local ADV-emu service with the extracted profile, load the application binary and enter the command in the serial input. The guest firmware sends LCD status and PCM audio to ADV-emu over UART. [ADV-emu 0.0.2 Beta](https://github.com/mdmarinato/adv-emu/releases/tag/v0.0.2-beta)
- **Physical Cardputer ADV.** Install official Launcher for the ADV, then install `little-seed-cardputer-adv.bin` with its SD menu or Web UI. Use **Enter** to run a command, **Fn + ;** to recall it, and **G0** to stop. [Official Launcher](https://github.com/bmorcelli/Launcher)

## Command reference

| Command | Effect |
| --- | --- |
| `kick(techno,130,sub)` | One kick per beat in 4/4 at 40–240 BPM. The beta has one pattern and one timbre. |
| `kick.cutoff(10-40,20s)` | Sweep the low-pass filter on a 0–100 scale over 1–300 whole seconds. The `s` is optional. |
| `stop()` | Stop immediately and cancel queued changes and active automation. |
| `help()` | Show commands and examples. |

The first kick starts on beat one. Musical changes entered while playing take effect at the next beat. Join musical commands with `&&` to validate and queue them together. A filter sweep needs an active kick or a kick command on the same line. Type `(`, `)`, and `&` on the physical keyboard with **Shift + 9**, **Shift + 0**, and **Shift + 7**.

## Build and verify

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

The browser test uses installed Chrome, or Chromium specified with `CHROMIUM_PATH`. For manual browser testing over HTTP, run `python3 -m http.server 3002 --bind 127.0.0.1 --directory docs`.

## Current work and next steps

The firmware and WebAssembly simulator use the shared engine in [firmware/src](firmware/src/). The physical board adapter drives its display, keyboard and speaker. The firmware also accepts an ADV-emu UART handshake during startup and can send its LCD state and PCM through that connection. [Simulator](simulator/) · [Native tests](tests/)

1. Install the beta on a physical Cardputer ADV through Launcher. Verify command entry, recall, fixed beat timing, the full cutoff sweep, and G0. Record the device and Launcher versions.
2. Fix problems found in the firmware or the ADV-emu bridge. Keep the parser and audio engine shared and add regression tests for reproducible issues.
3. Add the next musical behavior as a small, tested change. Document its command syntax, beat timing, and behavior in a command chain here.

## License and credits

Little Seed's original code is MIT. The bundled standalone browser work includes GPL-3.0-only board controls from **ADV-emu by mdmarinato** and AGPL-3.0-or-later Cardputer ADV art from **Velxio by David Montero Crespo**. The HTML embeds the license texts. [Little Seed license](LICENSE) · [ADV-emu](https://github.com/mdmarinato/adv-emu) · [Original Velxio asset](https://github.com/davidmonterocrespo24/velxio/blob/a7336ecd038c066bec0d33cba4edae4fb727796b/docs/img/boards/cardputer-adv.png)
