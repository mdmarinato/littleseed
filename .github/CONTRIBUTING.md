# Contributing to littleseed

Branch from main and include the shortest command sequence that reproduces the issue. Identify the browser, emulator or board and the firmware version.

Run `make test demo` and `python3 .github/check-references.py`. Follow [Build and test](../docs/development.md) for browser and hardware changes. Update the command guide for changes to syntax and list the checks performed in the pull request.

For releases, package a passing CI run at the tagged revision using the [release workflow](workflows/release.yml). Verify all assets, record the manifest and notes under downloads, update the changelog and confirm the hosted simulator matches the release.
