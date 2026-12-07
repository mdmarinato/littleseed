# Little Seed

Little Seed is a command-line drum machine for the **M5Stack Cardputer ADV**. It boots to a single screen with a prompt, the current beat, and the filter position. The browser simulator runs the same C++ audio engine through WebAssembly.

**[Download the standalone terminal simulator](docs/simulator.html)**

## Try it in a browser

1. On GitHub, use **Download raw file**, then open the downloaded HTML in Chrome or Chromium.
2. Enter this line and press **Enter**.

   ```text
   kick(techno,130,sub) && kick.cutoff(10-40,20s)
   ```

3. Listen for a kick on each beat at 130 BPM as the low-pass filter opens over 20 seconds. Press **Up** to recall and edit the line, or **Esc** to stop.

If your browser blocks local HTML files, serve the simulator over HTTP. [Simulator build and launch instructions](docs/build.md#standalone-simulator)

## Install on a Cardputer ADV

Build the ESP32-S3 application image with `make firmware`, or download the **cardputer-adv-firmware** artifact from a successful CI run. Install `little-seed-cardputer-adv.bin` using the Cardputer ADV version of Launcher. The image has been built and inspected, and a physical Launcher installation and speaker test are pending. [Build and install guide](docs/build.md#cardputer-adv-firmware) · [CI runs](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)

## Develop

Run `make test demo` to test the C++ engine and render a 21-second WAV of the example above. The engine and firmware entry point are in [firmware/src](firmware/src/), the ADV-emu integration is in [simulator](simulator/), and the native tests are in [tests](tests/).

[Commands and controls](docs/terminal.md) · [Build and test](docs/build.md) · [Contributing](.github/CONTRIBUTING.md) · [License](LICENSE) · [Third-party credits](docs/credits.md)
