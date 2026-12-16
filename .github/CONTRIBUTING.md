# Contributing to littleseed

Branch from main and include the shortest command sequence that reproduces the issue. Identify the browser, emulator or board and the firmware version.

Run `make setup` once, then `make check` before submitting changes. See the [development loop](../docs/development.md#development-loop) for focused checks. For firmware changes, build the application and [test both ADV-emu consoles](../docs/development.md#test-with-adv-emu). Update the command guide for changes to syntax and list the checks performed in the pull request.

For releases, package a passing CI run at the tagged revision using the [release workflow](workflows/release.yml). Verify all assets, record the manifest and notes under downloads, update the changelog and confirm the hosted simulator matches the release.
