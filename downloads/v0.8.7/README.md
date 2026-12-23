# littleseed 0.8.7 for M5Stack Cardputer ADV

For this exact build, use the [GitHub release page](https://github.com/mdmarinato/littleseed/releases/tag/v0.8.7). Download the application and manifest from the same release. [Install and verify](../../docs/install.md).

Back up your projects first. Verify the digest of `littleseed.bin`, then choose only that application file in **M5Launcher WUI → Menu → OTA**. Start at low volume. The separate `flash-profile.zip` is for ADV-emu; it is not an OTA file or a full flash image.

## What changed

- The ADV audio diagnostics display **0.8.7**. Audio processing, controls, saved mix formats and flash layout are unchanged.
- The ADV-emu smoke tool rejects LCD capture and the native Tab walkthrough in UART0-only mode. Use both consoles or USB Serial/JTAG for those tests.
- Host regression tests now measure PCM error energy in double precision.

## Verification and limits

The GitHub release manifest covers `littleseed.bin`, `simulator.html`, `flash-profile.zip` and `demos.zip`. Download these files beside `SHA256SUMS.txt` and run `sha256sum -c SHA256SUMS.txt`; expect four OK results.

This note does not announce a new M5Burner entry or hosted Studio build. The documented M5Burner entry is for **0.8.6**. Consult the [device checklist](../../docs/roadmap.md#device-validation) for physical speaker timing, internal flash persistence and physical controller testing in Studio. On-device sample capture stays in RAM, not on SD.
