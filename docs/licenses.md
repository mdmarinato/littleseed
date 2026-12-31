# Licenses and notices

[Original littleseed code](../LICENSE) uses the MIT license. Keep the copyright and permission notice with copies or substantial portions.

## Cardputer ADV firmware

For the **0.9.0 stock OTA application**, keep the [notices](../tools/ota-release/NOTICES.md) and [matching source and relink kit](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/LittleSeed-0.9.0-relink.zip) with the binary. The [distribution review](firmware-inputs.md) excludes bootloaders, full images and experimental profiles.

The [firmware build](../.github/workflows/ci.yml) pins these upstream components. Retain their notices when redistributing a build and check the license of each file you modify.

| Component | Version and source | License information |
| --- | --- | --- |
| Arduino core for ESP32 | [Espressif 3.3.10](https://github.com/espressif/arduino-esp32/tree/3.3.10) | [LGPL 2.1](https://github.com/espressif/arduino-esp32/blob/3.3.10/LICENSE.md) |
| M5GFX | [M5Stack 0.2.21](https://github.com/m5stack/M5GFX/tree/0.2.21) | [MIT](https://github.com/m5stack/M5GFX/blob/0.2.21/LICENSE) |
| M5Unified | [M5Stack 0.2.11](https://github.com/m5stack/M5Unified/tree/0.2.11) | [MIT](https://github.com/m5stack/M5Unified/blob/0.2.11/LICENSE) |
| M5Cardputer | [M5Stack 1.2.0](https://github.com/m5stack/M5Cardputer/tree/1.2.0) | MIT in the [device header](https://github.com/m5stack/M5Cardputer/blob/1.2.0/src/M5Cardputer.h) and [implementation](https://github.com/m5stack/M5Cardputer/blob/1.2.0/src/M5Cardputer.cpp) |

## Studio

The standalone simulator includes [ADV-emu controls](../simulator/vendor/adv-emu/LICENSE) under GPL-3.0-only and [Cardputer artwork](../simulator/vendor/adv-emu/assets/velxio/LICENSE) by David Montero Crespo under AGPL-3.0-or-later. See [sources and credits](references.md).

## Additional library notices

These credits cover libraries used across project versions. Check the dependencies in the build you distribute.

- ESP-ADF: Apache License 2.0 (Copyright Espressif Systems)
- ArduinoJson: MIT License (Copyright Benoit Blanchon)
- ESP8266Audio: LGPL v2.1 (Copyright Earlevel Engineering)
- ArduinoMIDI: MIT License (Copyright Francois Best)
- ESPAsyncWebServer: GPL v3 (Copyright me-no-dev)

See individual library licenses for details.
