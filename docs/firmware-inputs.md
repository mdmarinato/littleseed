# Cardputer ADV binary distribution review

## 0.9.0 stock OTA application

The [published set](https://github.com/mdmarinato/littleseed/releases/tag/v0.9.0) contains the application from `7b6b10264a31411de71e73aabe144162e543f8a6`, the manifest, [notices](../tools/ota-release/NOTICES.md) and [source and relink kit](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/LittleSeed-0.9.0-relink.zip). Retain these materials together. The kit includes corresponding library sources and the objects needed to relink with a modified Arduino core.

The [review record](../tools/ota-release/review.json), [runtime mapping](../tools/ota-release/runtime-sources.json) and [verification results](qualification.md) apply only to this application. No bootloader or partition table is distributed. A full image, experimental profile or changed binary requires a separate review.

## Historical build review

The following record describes an earlier build at `c49624703200902c3d246aa20b39c940103cce7c`. Its open questions refer to that build. Use the review above for the released OTA application.

## What entered the application

The stock image used Arduino CLI 1.4.1, ESP32 core 3.3.10 and the pinned
M5 library commits in the [build record tool](../tools/firmware-provenance.py).
M5Cardputer tag 1.2.0 reports 1.1.1 in library.properties. Keep both
identifiers and the commit. Preserve the [M5 notices](licenses.md) and
review included font, image and third-party source notices individually.

For the local image, scanning only the GNU map after “Linker script and
memory map” and before “Cross Reference Table” found 425 distinct archive
members in 52 archives with at least one nonempty input range fully inside
an allocated ELF PROGBITS section. This excludes the map's library search
list, debug-only records, discarded input and BSS. It does not count loose
objects or prove source equivalence. The local core supplied 23 members.
The stock build also retained SDK and toolchain code.

| Input | Members with a matching range | SHA-256 of archive |
| --- | ---: | --- |
| libgcc.a | 8 | `8fed9062c22963d7043be209ed77a2448b82179f93f31aa13b617ca666e62239` |
| libstdc++.a | 34 | `8f8e305fde36472e837cd5491e6eec7cc44202330ef1fb92a7b2a013c9e71b7a` |
| libc.a | 69 | `f597e99102903b97c022bb04b717370e0bfadf4333bbf97ecca8a50dc627d438` |
| libm.a | 11 | `49f8ba21dbfc20afc3f9af85edd82accdfdd7bb9d60022d38337cc9a03b7507b` |
| libxt_hal.a | 4 | `4823e6c657199a6726f3163f15e1222edb85a8a33eeaafd2aad0cc06150cc4ec` |
| libcoexist.a | 5 | `fc370f917302c0da9437063ba76113e9102bc8af4a6985aa9ba2d2c09231dfbd` |

- **Core.** The core archive came from
  [Arduino ESP32 3.3.10](https://github.com/espressif/arduino-esp32/tree/0d1440d1be38ab530d274fe87ee88565fe167392)
  (ZIP SHA-256 `05cbb2cac185265b8b64f1dfa6982e4ae6d57db67f690a291f119a0b2b6aaab2`).
  For the [LGPL 2.1](https://github.com/espressif/arduino-esp32/blob/0d1440d1be38ab530d274fe87ee88565fe167392/LICENSE.md)
  portions, check sections 4–6. Identify the library prominently and supply
  the license and notices. Allow own-use modifications and reverse
  engineering for debugging them. For static linking under section 6(a),
  provide matching library source with changes and machine-readable work
  in source or object form sufficient to relink. Include the build scripts,
  generated data and required inputs, then test a modified-core relink.
  A checksum record alone cannot meet those conditions.
- **Runtime.** The Linux Xtensa 2601 archive SHA-256 is
  `4e090a6cbf1ff7769684d9a248c9b8bdbe4c0ada098adda54b4c67a91449afa7`.
  The [toolchain configuration](https://github.com/espressif/crosstool-NG/blob/esp-14.2.0_20260121/samples/xtensa-esp-elf/crosstool.config)
  names [GCC 14.2.0](https://github.com/espressif/gcc/tree/31cc3830ae24a75e7da1628bdfb07e766fd3ebd1)
  and [Newlib 4.3.0](https://github.com/espressif/newlib-esp32/tree/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba).
  The installed Newlib header also reports 4.3.0. Review
  `share/licenses/gcc/COPYING.RUNTIME` against each included runtime file
  and the actual compilation process. The exception requires covered code,
  independent modules and eligible compilation. Map Newlib objects to
  `share/licenses/newlib/COPYING.NEWLIB` and preserve applicable notices.
  The presence of Picolibc in the same distribution does not identify libc.
- **SDK.** The ESP32-S3 libraries ZIP SHA-256 is
  `edee967acfbdba03e8baef75d28564e0b74ee10daa640639174b1ae935763302`.
  Its versions file points to
  [lib-builder](https://github.com/espressif/esp32-arduino-lib-builder/tree/43a8f6dfb71719621c530faf5401d920905c808d),
  [ESP-IDF v5.5.4](https://github.com/espressif/esp-idf/tree/735507283d5b2f9fb363a1901172dbd9e847945d)
  and [a distinct Arduino revision](https://github.com/espressif/arduino-esp32/tree/6cb835025b39c59a7ea244e04efd7b1dee465734).
  The exact ESP32-S3 coexistence library matched the IDF submodule bytes.
  Its [binary-specific notice](https://github.com/espressif/esp-coex-lib/blob/ee5cd79583c02f23e43e62931ffb55f5a4992d0f/README.md)
  explicitly covers the object form under Apache 2.0, copyright 2015–2023
  Espressif Systems. Retain the notice and license. The
  [Xtensa HAL](https://github.com/espressif/esp-idf/blob/735507283d5b2f9fb363a1901172dbd9e847945d/components/xtensa/esp32s3/libxt_hal.a)
  matched Git blob `c4554e93e872304ca5d9ac01e26533760791182c`. Its exact
  permission, source correspondence and applicable notices still need review.

## Bootloader and remaining work

The input was `bin/bootloader_dio_80m.elf` in the pinned S3 libraries,
SHA-256 `f45ce2ce1e11373f936508c6e50481cb2dfe1ba421ad580bf86fbdffa80ac5d4`.
Re-running esptool 5.3.0 offline reproduced the flash-profile bootloader
byte for byte, SHA-256 `3200b166f3d3cb2e30006db6f14ab21a7f42892ffbe4d77fc7aade9aa49f2002`.

```sh
esptool --chip esp32s3 elf2image --flash-mode dio --flash-freq 40m \
  --flash-size 4MB -o rebuilt-boot.bin "$S3_LIBS/bin/bootloader_dio_80m.elf"
cmp rebuilt-boot.bin build/flash-profile/bootloader.bin
```

The 32 IDF C source paths checked from the ELF debug information all had
Apache-2.0 identifiers at the pinned IDF revision. Conversion from a vendor
ELF does not establish a source rebuild. Collect the exact bootloader
configuration, changes, supporting objects, licenses and notices. Check
the remaining SDK components, third-party files and runtime member terms.
Verify the relink materials and review the final stock application and
flash profile separately before redistribution. Review the browser Studio
assets and their corresponding sources independently of the device package.
