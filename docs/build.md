# Build and test Little Seed

## PlatformIO

Use Python 3 and PlatformIO Core 6.1.19. The `adv` environment selects Espressif32 6.7.0, the Arduino framework and the 8 MB flash layout. Run these commands from the repository root:

```sh
python3 -m venv /tmp/little-seed-pio
/tmp/little-seed-pio/bin/python -m pip install 'platformio==6.1.19'
/tmp/little-seed-pio/bin/pio run --project-dir firmware --environment adv
```

On a successful build, the packaging script copies the app image to `firmware/dist/mdma-adv-launcher.bin`. This is the build's historical output name.

The archive defines a `native` configuration but contains no Unity test sources. The alternate ESP-IDF files and 16 MB partition map describe a [design draft](design/esp-idf.md).

### Import validation

PlatformIO installed the compiler, Arduino framework and declared libraries. The imported firmware stopped at compilation:

- `src/audio/audio_output.cpp` and its header use the ESP-IDF 5 I2S channel API. The Arduino core selected by this PlatformIO target uses ESP-IDF 4.4.
- `src/engine/fm_engine.cpp` defines `FM_Engine::algorithms_`, but its class declaration omits that member.
- A Linux host check also found that `lib/mdma_core/src/sync/MidiParser.h` uses `EventType` while the bundled event header declares `EvType`.

The browser checks passed independently. A hardware build and Launcher installation are pending.

## Browser simulator

Open [the simulator](simulator.html), check that a note sounds and releases, change the FM algorithm, then toggle a sequencer step and start and stop playback. These checks exercise the browser implementation.

For a local HTTP session, serve the `docs/` directory from the repository root and open `http://127.0.0.1:3002/simulator.html`.

```sh
python3 -m http.server 3002 --bind 127.0.0.1 --directory docs
```

Run the documentation link check from the repository root:

```sh
python3 .github/check-references.py
```
