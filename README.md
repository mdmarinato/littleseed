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

Download **cardputer-adv-firmware** from a successful CI run, or build it with `make firmware`. Extract `little-seed-cardputer-adv.bin` and install it from an SD card or through the Web UI in **bmorcelli/Launcher**. [CI builds](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml) · [Install with Launcher](docs/build.md#install-with-launcher) · [Official Launcher project](https://github.com/bmorcelli/Launcher)

## Develop

Run `make test demo` to test the C++ engine and render a 21-second WAV of the example above. The development plan describes the repository layout and the next hardware checks.

[Development plan](docs/plan.md) · [Commands and controls](docs/terminal.md) · [Build and test](docs/build.md) · [Contributing](.github/CONTRIBUTING.md) · [License](LICENSE) · [Third-party credits](docs/credits.md)
