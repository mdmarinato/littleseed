# Install littleseed on M5Stack Cardputer ADV

**0.9.0 original-material source candidate — no flashable files or official release assets are provided.**
Do not install an experimental link or older image as this candidate. See the open
[distribution review](firmware-inputs.md) and [device checks](roadmap.md#device-validation).

## Verify the files

For a future explicitly authorized release, obtain its exact package and SHA-256 manifest
from the same approved tag. Compare the SHA-256 of every member before any installation.
Stop if the file, version, target board or hash differs.

## Cardputer ADV

Back up projects and record the device revision, existing firmware, USB data enumeration
and verified recovery choice before any physical test. Keep volume low. No installation is
authorized by a compile-only result.

## M5Launcher USB command line

A future approved application-only image requires a verified matching Launcher procedure;
do not write an OTA application at a raw full-flash offset. Close conflicting USB tools,
verify the actual serial port and stop rather than retry repeated failed writes.

## M5Burner and Launcher catalog

No candidate catalog submission or binary is represented by this source tree.

### Full image via USB (advanced recovery)

A full image replaces layout and may erase Launcher and projects. Obtain the approved
model-specific recovery instructions and verify an original full backup and digest first.
Use the official [Cardputer ADV download-mode guidance](https://docs.m5stack.com/en/guide/cardputer_adv/restore_factory)
only with separate physical authorization. Never substitute an app BIN for a full image.

## Session compatibility

The v1/v2 mix schema and pattern/scene identifiers are unchanged. Existing saved sets remain
readable but legacy reference patterns intentionally sound different in the original-material bank.
Captures remain volatile and are not in normal mix records. An immutable LSSET1 recipe binds source bytes by SHA-256; when a factory or mix record changes, import rejects the stale reference without replacing the admitted draft. Rebuild that recipe from the intended original sources, rather than bypassing the guard. Preserve your previous projects.

## Optional downloads

No current candidate assets; [status](../downloads/README.md).

## Browser

Build a local browser-only preview with `make setup` and `make simulator` from the
candidate sources. Open the resulting HTML locally. It is not a firmware image. Browser,
license, hardware and release qualifications are separate gates.

## Demo pack

The candidate demo generator uses original synthesis and editable local exercises.
No historical demo outputs are bundled. A future package must be generated from the exact
approved source and independently verified before distribution.
