# Contributing to Little Seed

## Report an issue

Include the revision, the exact command line you entered, and what you expected to hear or see. If the problem depends on playback, include the preceding commands and whether the transport was already running. Specify the browser and version, or the Cardputer ADV and its firmware installation method. [Report a bug](https://github.com/mdmarinato/littleseed/issues/new?template=bug_report.md)

Describe the command you would type or the physical controls you would use when proposing a feature. [Suggest a feature](https://github.com/mdmarinato/littleseed/issues/new?template=feature_request.md)

## Submit a change

1. Work in the existing checkout and keep the pull request focused on one change.
2. Run `make test demo` for changes to the command parser, clock, or audio engine.
3. Regenerate `docs/simulator.html` when its inputs change. Check the bundle and run the WebAssembly and Chromium tests. [Build and test](../docs/build.md#standalone-simulator)
4. Update the command reference if the terminal behavior changes. [Commands and controls](../docs/terminal.md)
5. Report the ESP32-S3 build and physical device checks in the pull request. Include the Launcher version when testing an installation. [Cardputer ADV firmware](../docs/build.md#cardputer-adv-firmware)
6. Preserve third-party notices for any reused material. [Third-party credits](../docs/credits.md)
