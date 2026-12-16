# littleseed

[![Build and tests](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/ci.yml)
[![Hosted simulator](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml/badge.svg?branch=main)](https://github.com/mdmarinato/littleseed/actions/workflows/live.yml)

Build a beat with numbered tracks, sequence bass and pads, and mix two drones on the M5Stack Cardputer ADV or in your browser.

**[Play littleseed](https://mdmarinato.github.io/adv-emu/littleseed/)** · **[Download littleseed 0.3.0](https://github.com/mdmarinato/littleseed/releases/download/v0.3.0/littleseed.bin)**

[Install and verify](docs/install.md) · [Controls](docs/commands.md) · [Build and test](docs/development.md) · [Release notes](https://github.com/mdmarinato/littleseed/releases/tag/v0.3.0)

## Quick start

1. Open the [browser simulator](https://mdmarinato.github.io/adv-emu/littleseed/) and press **Enter** at `> littleseed start`.
2. Enter one line at a time to layer two kicks and a drone.

```text
kick1 808 techno4
kick2 sub techno4
kick2 level 35
drone1 additive cosmic1
```

3. Type `mix` to inspect the tracks. Try `pause`, `play` and `stop`. Use `help` or press **Tab** to complete a unique prefix.

[Offline simulator](https://github.com/mdmarinato/littleseed/releases/download/v0.3.0/simulator.html) · [Test firmware in ADV-emu](docs/development.md#test-with-adv-emu)

## Verify and contribute

Run `make setup` once and `make check` after changes. [Development setup and focused tests](docs/development.md#development-loop)

[Changelog](CHANGELOG.md) · [Roadmap](PROJECT.md#roadmap) · [Contributing](.github/CONTRIBUTING.md)

[Release files](downloads/v0.3.0/README.md) · [Checksums](downloads/v0.3.0/SHA256SUMS.txt)

## Support

[Report a bug](https://github.com/mdmarinato/littleseed/issues/new) · [Security and privacy](.github/SECURITY.md) · [Documentation](docs/README.md)

## Attribution and use

littleseed by [mdmarinato](https://github.com/mdmarinato) uses the [MIT license](LICENSE). [References and credits](docs/references.md) · [Simulator panel and notices](simulator/vendor/adv-emu/)
