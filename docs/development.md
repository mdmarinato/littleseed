# Build and test

Run the commands from the repository root unless specified otherwise.

## Native engine

Use C++17 and Make. The demo target writes a sequenced mix and an additive drone to `build/littleseed.wav` and `build/littleseed-drone.wav`.

```sh
make test demo
```

Edit the rhythm data under `data/references/` and regenerate its tables with `python3 tools/generate-references.py`. Regenerate the numbered pattern and drone banks with `python3 tools/generate-patterns.py`. Both scripts support `--check`. Run `python3 .github/check-references.py` to verify local Markdown links. [Reference notes](references.md)

## Cardputer ADV firmware

Use Arduino CLI 1.4.1, Espressif Arduino core 3.3.10, M5GFX 0.2.21, M5Unified 0.2.11 and M5Cardputer 1.2.0. Use `./tools/build-arduino.sh --libraries /path/to/libraries` if the libraries are outside the Arduino sketchbook. [Installation commands](../.github/workflows/ci.yml)

```sh
make firmware
```

The application is `build/littleseed.bin`. Use it for Launcher OTA. The matching bootloader and partition table are in `build/flash-profile/` and describe a 4 MiB DIO layout on the 8 MiB Cardputer ADV. CI includes both outputs in `cardputer-adv-firmware`. Downloads from the release include the profile in `flash-profile.zip`.

### Test with ADV-emu

Extract the ADV-emu runner and patched QEMU for Debian 13 x86-64. Run from the extracted runner directory. [ADV-emu v0.5.3](https://github.com/mdmarinato/adv-emu/releases/tag/v0.5.3)

```sh
python3 -m server.run --qemu ./qemu-cardputer-linux-x86-64/bin/qemu-system-xtensa \
  --cardputer --console usb-serial-jtag --profile /path/to/littleseed/build/flash-profile
```

For a release download, extract `flash-profile.zip` and pass the extracted `flash-profile/` directory to `--profile`. Open the runner at `http://127.0.0.1:3003/` and load `littleseed.bin` as **Application**. Press **Enter** using the virtual **ok** key, then submit `kick1 808 techno4; kick2 sub techno4` under **Serial command**. Try `kick2 pause` and `kick2 play`, then press **G0** to stop. USB Serial/JTAG carries commands and 22.05 kHz mono PCM. For stock QEMU, launch without `--cardputer` and use `--console uart0`. [Archived Windows walkthrough](https://github.com/mdmarinato/littleseed/blob/v0.0.3-beta/PROJECT.md#windows-setup-for-adv-emu)

From the littleseed checkout, run `python3 tools/check-adv-emu.py /path/to/adv-emu-0.5.3` to verify startup, PCM and stop on both console paths.

To use the public ADV-emu interface, add `--allow-pages` to the local runner command above. In the hosted interface, select **ESP32-S3 binary**, click **Connect to local ADV-emu**, and allow local network access if the browser asks. [Hosted ADV-emu](https://mdmarinato.github.io/adv-emu/)

### Verify audio under full load on Cardputer ADV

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

Use `mix` to confirm eight active pads across both pages. Use `clear` to return to the mixer and confirm both drones are playing. Keep the full mix running for one hour and check the speaker and headphones for dropouts or stutter. Record the firmware revision, output used, and any audible interruptions. The hardware pass requires uninterrupted audio with all eight channels and both drones running.

During the run, page through `mix` and return with `clear`. Submit `drone1 mutate 35` and `drone2 mutate 35`. Run `analyze` while the pads and both drones play, then start a replacement scene with `drone2 additive cosmic2 voices 6 space 100 bloom 100 journey 1 key detected`. Confirm the existing scene continues while detection is pending. Run `analyze` again after the new scene starts to exercise ongoing analysis. Record when these actions occur alongside any audio interruption.

Open the Cardputer USB Serial/JTAG port to capture the `littleseed audio` summaries. The firmware reports active block count, mean and maximum service time in microseconds, whether the speaker queue reached two blocks, queue underruns after it was primed, rejected submissions, and minimum free internal heap in bytes. Service time includes command processing, PCM rendering, speaker submission and publishing the UI snapshot. Reports run outside the audio task. The counters cover the current boot.

A 256-sample block at 22,050 Hz lasts about 11.61 ms. Target a worst service time below **8.707 ms**, about 75% of the interval. Record the mean and minimum heap with the test result. The software underrun counter measures the producer queue running empty after priming. Keep the one-hour check for uninterrupted audio at the actual output and require zero queue underruns and rejected submissions. The heap baseline and hardware result are pending.

## Offline simulator

Use Node.js 22 and Zig 0.15.2. Set `CHROMIUM_PATH` to the Chromium executable if the browser test cannot find it.

```sh
python3 -m venv build/wasm
build/wasm/bin/python -m pip install 'ziglang==0.15.2'
export SEED_PYTHON="$PWD/build/wasm/bin/python"
npm --prefix simulator ci
npm --prefix simulator run build
npm --prefix simulator test
npm --prefix simulator run test:browser
```

Open `build/simulator.html` locally in Chrome or Chromium. Run `npm --prefix simulator run check` to compare it against a fresh build. CI uploads the tested HTML and its checksum as `littleseed-simulator`. [Panel snapshot and licenses](../simulator/vendor/adv-emu/) · [Pinned revision](../simulator/adv-emu.rev)

## Hosted simulator

Download `littleseed-simulator` from a passing CI run and verify it with `sha256sum -c simulator.sha256`. Use that HTML as `littleseed/index.html` in the ADV-emu repository. Its existing GitHub Pages site serves that file after the update lands. The online and offline downloads use the same tested bundle. [Live simulator](https://mdmarinato.github.io/adv-emu/littleseed/) · [ADV-emu repository](https://github.com/mdmarinato/adv-emu)

## Release package

The release workflow takes an existing draft tag and a passing CI run for the tagged commit. It verifies the firmware and simulator checksums from that run and uploads `littleseed.bin`, `simulator.html`, `flash-profile.zip` and `SHA256SUMS.txt` to the draft. [Release workflow](../.github/workflows/release.yml)
