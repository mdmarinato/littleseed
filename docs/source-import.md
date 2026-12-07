# Import the Little Seed sources

The original source archive is `Little Seed.zip`. Inspect its contents to identify the build system, dependency versions and board configuration before moving files.

## Prepare the archive

Retain these items when present:

- Firmware source, headers, board configuration and partition tables.
- Build manifests, dependency lockfiles, toolchain version pins and scripts.
- Assets read by the build or firmware, including fonts, icons, sprites, audio and test fixtures.
- Existing documentation, license texts, attribution and third-party notices.

Generated binaries, dependency caches and editor settings can be left out when the build can reproduce them. Keep any prebuilt library or binary asset that the firmware actually needs. Leave the archive's Git metadata out of the import so the Little-Seed checkout retains its own remote and history.

## Import and verify

1. Inspect the ZIP listing before extracting. Check for absolute paths, parent-directory traversal and symlinks. Extract into a temporary directory.
2. Identify the project root and build entry point. Keep their relative paths together under `firmware/` where the build permits it. Keep project-level documentation in `docs/`.
3. Build for the Cardputer ADV using the imported toolchain configuration. Record the command and its result in the build guide. Record any checks on a physical device separately.
4. Review `git status` for the source files, required assets and generated outputs before committing the import.
