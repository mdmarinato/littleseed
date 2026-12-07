# Build and test Little Seed

## Native tests and WAV demo

From the repository root, use Make and a C++17 compiler:

```sh
make test demo
```

The tests cover command validation, all-or-nothing command chains, beat timing, tempo changes, the filter ramp, and the rendered audio. The demo writes `build/little-seed.wav` with the full 20-second filter sweep.

## Standalone simulator

Use Git, Node.js 22, npm, and Python 3. Zig 0.15.2 compiles the C++ engine to WebAssembly.

```sh
python3 -m venv build/wasm
build/wasm/bin/python -m pip install 'ziglang==0.15.2'
npm --prefix simulator ci
SEED_PYTHON=build/wasm/bin/python npm --prefix simulator run build
SEED_PYTHON=build/wasm/bin/python npm --prefix simulator run check
SEED_PYTHON=build/wasm/bin/python npm --prefix simulator test
npm --prefix simulator run test:browser
python3 .github/check-references.py
```

The build embeds the pinned ADV-emu board, keyboard, AudioWorklet, and WebAssembly. `npm run check` compares the HTML with a fresh build. `npm test` exercises the compiled WebAssembly engine. [Standalone HTML](simulator.html)

The browser test serves the HTML on a temporary loopback port and checks audio output, cutoff movement, quantized tempo changes, command recall, and virtual keys. It uses installed Google Chrome by default. Set `CHROMIUM_PATH` to an absolute browser executable path if you use Chromium.

For manual testing, open the HTML or run `python3 -m http.server 3002 --bind 127.0.0.1 --directory docs` and go to `http://127.0.0.1:3002/simulator.html`.

## Cardputer ADV firmware

Use PlatformIO Core 6.1.19. The `adv` target uses Arduino, an ESP32-S3, and 8 MB of flash.

```sh
python3 -m venv build/pio
build/pio/bin/python -m pip install 'platformio==6.1.19'
PATH="$PWD/build/pio/bin:$PATH" make firmware
```

This produces `build/little-seed-cardputer-adv.bin`, an ESP32-S3 application image. Successful CI runs attach it and a SHA-256 checksum as **cardputer-adv-firmware**. Extract both files and run `sha256sum -c little-seed-cardputer-adv.sha256` before installing a downloaded image. [CI runs](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)

### Build with Arduino CLI

The same application can be built with Arduino CLI 1.4.1 and Espressif Arduino core 2.0.16. Install the M5GFX 0.2.21, M5Unified 0.2.11, and M5Cardputer 1.2.0 source releases in your Arduino libraries directory, then run:

```sh
./tools/build-arduino.sh
```

The script writes the same application image path. Set `ARDUINO_CLI` to use a specific CLI executable, or pass `--library /path/to/library` for a library outside your Arduino libraries directory.

### Install with Launcher

1. Set up the Cardputer ADV target using the official Launcher project. [Launcher installation guide](https://github.com/bmorcelli/Launcher#how-to-install)
2. Get `little-seed-cardputer-adv.bin` from `make firmware` or extract it from the **cardputer-adv-firmware** CI artifact. This file contains the ESP32-S3 application for Launcher to install. [CI builds](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
3. Copy the extracted `.bin` to a FAT32-formatted SD card and select it in Launcher's SD menu. For a wireless install, open **WUI** in Launcher and upload that same `.bin` through its Web UI. [Launcher usage guide](https://github.com/bmorcelli/Launcher#how-to-use)

### Verify on the device

1. Reboot through Launcher and confirm that Little Seed opens to its command prompt.
2. Enter `kick(techno,130,sub) && kick.cutoff(10-40,20s)`. Listen for one kick per beat and watch the cutoff reach 40.
3. Use **Fn + ;** to recall the line. Change the tempo and confirm that it updates on the next beat.
4. Press **G0** and check that the speaker goes quiet.

Physical verification is pending. Record the Launcher version and build revision when reporting the result. [Development plan](plan.md)
