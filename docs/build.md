# Build and test Little Seed

## Standalone simulator

Use Git, Node.js 22 and npm. Run these commands from the repository root:

```sh
npm --prefix simulator ci
npm --prefix simulator run build
npm --prefix simulator run check
npm --prefix simulator test
```

The build fetches the ADV-emu commit in [`simulator/adv-emu.rev`](../simulator/adv-emu.rev), then embeds its Cardputer ADV panel, artwork and input handling alongside Little Seed’s browser code in [`docs/simulator.html`](simulator.html). The check compares the regenerated HTML byte for byte with the checked-in copy. Commit the regenerated HTML when a browser source or the upstream revision changes.

Open the HTML to check note playback, the FM controls and the sequencer. For a local HTTP session, run the command below and open `http://127.0.0.1:3002/simulator.html`.

```sh
python3 -m http.server 3002 --bind 127.0.0.1 --directory docs
```

Run the documentation check from the repository root:

```sh
python3 .github/check-references.py
```

## Cardputer ADV firmware

Use Python 3 and PlatformIO Core 6.1.19. The `adv` environment selects Espressif32 6.7.0, the Arduino framework and the 8 MB flash layout.

```sh
python3 -m venv /tmp/little-seed-pio
/tmp/little-seed-pio/bin/python -m pip install 'platformio==6.1.19'
/tmp/little-seed-pio/bin/pio run --project-dir firmware --environment adv
```

On a successful build, the packaging script copies the app image to `firmware/dist/mdma-adv-launcher.bin`. This is the historical artifact name.

### Current build status

The last PlatformIO check installed the declared dependencies and stopped on these source errors:

- The audio output uses the ESP-IDF 5 I2S channel API. The selected Arduino core uses ESP-IDF 4.4.
- The alternate FM engine defines `FM_Engine::algorithms_` outside the class without declaring it as a class member.
- A host check found that the shared MIDI parser uses `EventType` where the event header defines `EvType`.

The repository defines a PlatformIO `native` environment for future Unity tests. The 16 MB ESP-IDF configuration describes an [alternate design](design/esp-idf.md).
