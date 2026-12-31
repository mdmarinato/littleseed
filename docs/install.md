# Install LittleSeed on M5Stack Cardputer ADV

**[0.9.0 stock application · OTA only](https://github.com/mdmarinato/littleseed/releases/tag/v0.9.0)** · [Files and notices](../downloads/README.md) · [Software checks](qualification.md)

## Verify the files

Download [littleseed.bin](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/littleseed.bin) and [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/SHA256SUMS.txt). Compare the manifest with the [repository copy](../downloads/v0.9.0/SHA256SUMS.txt). The application must be 974,240 bytes with this SHA-256 digest.

```text
ea73e7ce2221beeaf9760a6614427f3dbe018a2233c86e4b37f06687aad1dd3f  littleseed.bin
```

Use `sha256sum littleseed.bin` on Linux, `shasum -a 256 littleseed.bin` on macOS or `Get-FileHash littleseed.bin -Algorithm SHA256` in PowerShell. Stop on any mismatch. To verify all three payloads together on Linux, download the notices and relink kit alongside the application and run `sha256sum -c SHA256SUMS.txt`.

## Cardputer ADV

1. Confirm the board revision, installed version, USB data connection and a working recovery path. Keep an independent backup of projects, sessions and SD files. Export volatile takes separately. Preserve a known-good application and its matching manifest, such as [0.8.8](https://github.com/mdmarinato/littleseed/releases/tag/v0.8.8).
2. Use a compatible installed [M5Launcher](https://github.com/bmorcelli/Launcher/tree/3.0.0) with a suitable OTA slot. Stop if the board, layout or available space is uncertain. This application contains no bootloader or partition table.
3. Open **WUI** in Launcher and visit the device address on your trusted network. Choose **Menu → OTA**, select the verified `littleseed.bin` and choose **Start Update**. Keep power connected throughout.
4. After restart, check for 0.9.0 in diagnostics. Check playback at low volume before saving anything. For rollback, repeat the same compatible OTA process with the verified previous application. Restore only compatible data.

These steps document the Launcher workflow. Physical installation and rollback have not been tested for this release.

## M5Launcher USB command line

Use the OTA workflow above. Never write this application at offset zero or substitute it for a full flash image. Close conflicting USB tools before checking the device connection.

## M5Burner and Launcher catalog

Use the verified GitHub release. This release does not update external catalog listings.

### Full image via USB (advanced recovery)

A full image replaces layout and may erase Launcher and projects. Obtain the approved
model-specific recovery instructions and verify an original full backup and digest first.
Use the official [Cardputer ADV download-mode guidance](https://docs.m5stack.com/en/guide/cardputer_adv/restore_factory)
only with separate physical authorization. Never substitute an app BIN for a full image.

## Session compatibility

The v1/v2 mix schema and pattern/scene identifiers are unchanged. Existing saved sets remain
readable but legacy reference patterns intentionally sound different in the original-material bank.
Captures remain volatile and are not in normal mix records. An immutable LSSET1 recipe binds source bytes by SHA-256. When a factory or mix record changes, import rejects the stale reference without replacing the admitted draft. Rebuild that recipe from the intended original sources. Preserve your previous projects.

## Optional downloads

The [source and relink kit](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/LittleSeed-0.9.0-relink.zip) and [notices](https://github.com/mdmarinato/littleseed/releases/download/v0.9.0/NOTICES.md) accompany the application. Keep these together when redistributing. Only the application goes into the OTA slot.

## Browser

Build the [local simulator](development.md#offline-simulator) with `make setup` and `make simulator`. Open `build/simulator.html` in Chromium. No hosted Studio update or HTML download accompanies 0.9.0.

## Demo pack

The local generator uses original synthesis and editable exercises. This release contains no demo pack.
