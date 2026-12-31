# LittleSeed 0.9.0 for Cardputer ADV · notices and relinking

This application uses **Arduino core for ESP32 3.3.10**, including components under GNU LGPL version 2.1 or later. You may modify the work for your own use and reverse-engineer it to debug such modifications. The original LittleSeed code is MIT licensed. The respective components retain their own terms, copyrights and warranty disclaimers. Keep this notice and the matching [source and relink kit](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/LittleSeed-0.9.0-relink.zip) with the application. The kit includes the LGPL, application source, Arduino core and Preferences source, generated factory data, compiled work, build scripts and separate notices.

The owner-authorized release scope for [7b6b102](https://github.com/mdmarinato/littleseed/tree/7b6b10264a31411de71e73aabe144162e543f8a6) is the original-material stock OTA application, this notice, the matching kit and SHA-256 manifest only. The source candidate guard continues to exclude full images, bootloaders, partition tables, demos, Studio and experimental profiles. The provenance document identifies locally generated flash components only for comparison.

## Relink without a device

On Linux x86-64 install Arduino CLI 1.4.1 and the official ESP32 3.3.10 board package. The original source archive contains the installation commands in .github/workflows/ci.yml. Set ESP32 to the absolute path to packages/esp32 in the Arduino data directory. From the extracted relink directory, use Python 3.10 or newer and Bash, with fresh output directories.

```sh
python3 relink.py "$ESP32/tools" ../original
bash test-core.sh "$ESP32" ../changed
python3 relink.py "$ESP32/tools" ../custom --core /path/to/your/core.a
```

The first command reproduces the stock ELF and application with the installed esp-x32 2601, esp32s3-libs 3.3.10 and esptool_py 5.3.0. The second recompiles Print.cpp with an extra instruction, replaces that archive member, checks that the linker retained the new implementation and checks for a changed image. The third command accepts your own core archive. For ABI or header changes also rebuild the application. Extract littleseed-0.9.0-source.tar.gz, install the M5 libraries at the commits listed in firmware-provenance.json and run ./tools/build-arduino.sh from the project root with the paths to your CLI configuration and library directory. Use no experimental defines. Do not flash relink tests.

The linker retained ranges from 425 members across 52 archives. See stock-inputs.json and link-order.json. Of 131 loose inputs the kit omits 31 unused font objects. In the supplementary M5GFX lgfx_fonts.cpp.o only, unused read-only font data is cleared. The stock image and ELF must remain byte-identical after relinking. The retained bitmap is Adafruit GLCD Font0. The original source is available at the recorded M5GFX revision.

## Arduino and device libraries

- [ESP32 core 3.3.10](https://github.com/espressif/arduino-esp32/tree/0d1440d1be38ab530d274fe87ee88565fe167392) supplied 23 retained archive members and a separately compiled Preferences unit. The matching installed core, S3 variant, Preferences, platform metadata, licenses and build flags are included. See LGPL 2.1 sections 4–6, the user modification and debugging terms and the tested replacement procedure above.
- M5Cardputer tag 1.2.0 reports 1.1.1 in library.properties. See its MIT identifiers and copyright 2025 M5Stack Technology CO LTD in notices/M5Cardputer and the matching M5 MIT text. The Adafruit TCA8418 driver references its [BSD notice](https://github.com/adafruit/Adafruit_TCA8418/blob/df1319acbe1f250b74d155c3535c177a20854030/license.txt) by Limor Fried, Adafruit Industries, 2019.
- M5GFX 0.2.21 and M5Unified 0.2.11 supply their own MIT texts. The map identifies GLCD Font0 and its 1,280-byte bitmap. Preserve Adafruit Industries' 2012 BSD notice in notices/M5GFX/GLCD.txt. Pixelcopy also points to [LovyanGFX notices](https://github.com/lovyan03/LovyanGFX/blob/a22ee9ff4afc77bc2622d3681c8de44e137ffde9/license.txt). Keep embedded file notices with the individual sources. All three M5 revisions and metadata hashes are in firmware-provenance.json.

## Xtensa and SDK

- ESP32-S3 board libraries 3.3.10 record [lib-builder](https://github.com/espressif/esp32-arduino-lib-builder/tree/43a8f6dfb71719621c530faf5401d920905c808d), [ESP-IDF](https://github.com/espressif/esp-idf/tree/735507283d5b2f9fb363a1901172dbd9e847945d) and [the SDK's Arduino revision](https://github.com/espressif/arduino-esp32/tree/6cb835025b39c59a7ea244e04efd7b1dee465734). See SDK/versions.txt. The latter is distinct from the locally compiled core.
- The [IDF commit introducing this HAL blob](https://github.com/espressif/esp-idf/commit/3ce1fa70aa952afd78c0b7790fc50a2f9b55e5aa) records the exact [Xtensa HAL source](https://github.com/foss-xtensa/xtensa-hal/tree/b014610edd0096a0fbba4adbbbe124aa0d4a9158) and GCC 8.4.0 esp-2021r1. The full stripped HAL archive and four retained objects matched their SHA-256 values after a source rebuild. See notices/xtensa-hal/build-record.txt. Keep LICENSE plus the Tensilica notices in interrupts.c, state_asm.S and windowspill_asm.S and the configuration header notices. The source includes the split object generator. The local build used a portable AWK character class in the generated Makefile.
- The retained coexistence archive matches [Espressif's binary-specific Apache 2.0 grant](https://github.com/espressif/esp-coex-lib/blob/ee5cd79583c02f23e43e62931ffb55f5a4992d0f/README.md). Preserve notices/coexist, copyright 2015–2023 Espressif Systems.
- Included ESP-IDF units retain their file-level notices, including MIT, Apache 2.0, Cadence and Linaro's BSD terms in ubsan.c. [TLSF](https://github.com/espressif/tlsf/tree/2867f6883a12920b1969ff9624c0ab0e4185c2ce) identifies BSD-3-Clause, Matthew Conte 2006–2016. [esp_diagnostics 1.2.1](https://github.com/espressif/esp-insights/tree/bbe13d1897b8272dc7bc350bd805e8852722e48d/components/esp_diagnostics) has its own license and sources.

## Toolchain and remaining boundaries

The ELF paths resolve all 122 retained runtime members. runtime-sources.json records files and hashes for [GCC 14.2.0](https://github.com/espressif/gcc/tree/31cc3830ae24a75e7da1628bdfb07e766fd3ebd1) and [Newlib 4.3.0](https://github.com/espressif/newlib-esp32/tree/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba). All 8 libgcc and 34 libstdc++ member mappings lead to source units explicitly naming the GCC Runtime Library Exception. The stock compilation used the Espressif GCC tools. No custom compiler plugin was selected by the stock recipe. Keep COPYING.RUNTIME and COPYING3 and retain the exception conditions for changed builds. Preserve COPYING.NEWLIB and the file-specific notices for 69 libc and 11 libm members, including Sun and AT&T. The source paths resolve to Newlib.


The stock work is independent of GCC and built by the official Espressif GCC tools without a third-party compiler plugin. GCC runtime use is under the Runtime Library Exception 3.1. The supplied toolchain texts include the full exception and Newlib file notices. The HAL and coex matches are separate from the ROM license summary.

The [IDF software grant](https://github.com/espressif/esp-idf/blob/735507283d5b2f9fb363a1901172dbd9e847945d/docs/en/COPYRIGHT.rst) explicitly covers original Espressif sources and defers to individual file notices. The original NVS lookup code and Xtensa panic handler have Espressif histories including aca9ec28, 0e118c60, c1bed366 and 2b100789, 420aef1f, d1db2df3, 3336b057 respectively. Preserve the FreeRTOS, Tensilica, Cadence and third-party exceptions in notices/ESP-IDF. See the specific [M5GFX](https://github.com/m5stack/M5GFX/tree/5268353cffabd2925b87ed9bcc05ded4e22cc3d1), [M5Unified](https://github.com/m5stack/M5Unified/tree/28c6a1f03d05f3ff3216adc89b09c9328448ad53) and [M5Cardputer](https://github.com/m5stack/M5Cardputer/tree/2d4fa6646e4e5b47e0af96214b003aa7b15b8d81) sources.
