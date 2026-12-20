# Contributing to littleseed

[Developer setup](../docs/development.md#development-loop) · [CI checks](workflows/ci.yml) · [Security reports](SECURITY.md) · [License](../LICENSE)

For documentation changes, stage new files and run `python3 .github/check-references.py` and `git diff --cached --check` from the repository root.

Start from `main`. Keep public text and code comments in English. For a bug report, include the version, browser or device, the shortest command sequence that triggers the problem and what you expected to hear or see. [Report a bug](https://github.com/mdmarinato/littleseed/issues/new?template=bug_report.md) · [Security and privacy](SECURITY.md)

## Changes

- Run `make setup` once, then `make check`. Include a regression test for a fix. [Development loop](../docs/development.md#development-loop)
- For firmware changes, build the application and [test both ADV-emu consoles](../docs/development.md#test-with-adv-emu). List physical device results separately.
- Update the [command guide](../docs/commands.md) for syntax changes. Summarize user-facing changes in the [changelog](../CHANGELOG.md). Include the checks you ran in the pull request.

## Releases

Keep download links and hosted checks on the published version during development.

1. Select a passing [CI run](workflows/ci.yml) for the exact tagged commit. Use the [packaging workflow](workflows/release.yml) with that run ID and the existing draft release tag.
2. Verify all [release assets](../docs/development.md#release-package). Keep the release notes and SHA-256 manifest together under `downloads/vX.Y.Z/`.
3. When publishing, update the README, [installation guide](../docs/install.md), changelog and [hardware status](../docs/roadmap.md). Sync the [hosted simulator](../docs/development.md#hosted-simulator) with the tested HTML and confirm the [public file check](workflows/live.yml) passes.
