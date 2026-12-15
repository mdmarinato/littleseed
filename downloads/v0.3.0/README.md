**[Download littleseed 0.3.0](https://github.com/mdmarinato/littleseed/releases/download/v0.3.0/littleseed.bin)** · [Install and verify](https://github.com/mdmarinato/littleseed/blob/main/docs/install.md) · [Controls](https://github.com/mdmarinato/littleseed/blob/main/docs/commands.md) · [Build and test](https://github.com/mdmarinato/littleseed/blob/main/docs/development.md)

1. [Play online](https://mdmarinato.github.io/adv-emu/littleseed/) or save [simulator.html](https://github.com/mdmarinato/littleseed/releases/download/v0.3.0/simulator.html) and open it in Chrome or Chromium.
2. Verify the downloads with [SHA256SUMS.txt](https://github.com/mdmarinato/littleseed/releases/download/v0.3.0/SHA256SUMS.txt). Use `littleseed.bin` for M5Launcher OTA.
3. For [ADV-emu application mode](https://github.com/mdmarinato/littleseed/blob/main/docs/development.md#test-with-adv-emu), use the matching [flash profile](https://github.com/mdmarinato/littleseed/releases/download/v0.3.0/flash-profile.zip).

```text
groove1 set house rolling seed 42
groove2 set techno broken seed 19
kick1 808 groove1; bass1 303 groove1
closed_hat1 808 groove2
pad1 triangle house2
grooves
```

Use `grooves` to inspect the recipes and `mix` to see each track's pattern. Edits update linked tracks together at the next bar. Deleting a recipe leaves its tracks playing the last generated part. Slot 1 also serves the legacy groove syntax.

Four numbered groove recipes drive linked tracks. Both drones support scene controls. Lead and pad add sine, triangle and pulse. USB diagnostics report audio timing, queue underruns and heap use. The full-load test on a physical Cardputer ADV remains pending.

[Changelog](https://github.com/mdmarinato/littleseed/blob/main/CHANGELOG.md) · [All downloads](https://github.com/mdmarinato/littleseed/releases/tag/v0.3.0)
