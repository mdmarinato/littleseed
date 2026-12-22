# Little Seed · 0.8.2-rc checkpoint

**Development candidate only. Do not promote yet.** Public stable remains [0.7.2](downloads/v0.7.2/README.md). This branch starts from `8658abb6b3213d8c9287ad33dac93568e2d2f007` on `main`. Changes belong on `work/littleseed-dot`, via a draft PR only. No merge, tag, release, flash or change to public binaries and checksums is authorized by this checkpoint.

## What to try

1. Start `preset acid`, then queue `tempo 140; chords am f c g`. While it waits, type `kick1 level down 5`, `bass1 send up 10` and `bass1 cutoff down 5`. Those controls change the current track; tempo and chords enter together at the bar.
2. Bind `bind fn 4 bass1 cutoff up 5` and `bind fn 5 bass1 cutoff down 5`. Fn+4/5 prepares the command; add Ctrl to execute it without Enter. Use `mix` to see the current channel and turn.
3. For the startup layout, let the sprout play once and interrupt it with Enter on the second start. The animation is still 960 ms, with **it's just a littleseed** followed by **by mdmarinato**.

## What changed and what stayed put

- A full arrangement queue no longer blocks single live controls of an existing numbered track. A step addressed to the next pattern is not silently applied or lost on the old cycle. Multi-action batches retain all-or-nothing admission; legacy timing and numeric syntax remain.
- Level, Send and Cutoff accept clamped relative moves and Tab completion. [Live timing map](docs/live-performance.md) separates instantaneous values, next triggers, steps, bars, deferred key detection and destructive replacements.
- Host and browser reject damaged sessions without interrupting the current groove; the host compares sample-for-sample through a pending chord change. Storage/NVS format, connection behavior, sample rate, audio buffers and preset PCM were not changed. Only the deliberate live edits alter how a performance responds.

## Evidence and limits

| Environment | Result |
| --- | --- |
| Host | `make setup`, `make test`, `make check`, 104 matched scene PCM hashes and frame counts. Six alternating command tests gave 0.659 → 0.265 CPU µs per fader command with six pending actions; this is not the speaker deadline. Overall offline rendering did not show a speedup. |
| WebAssembly and Chromium | Relative controls produced the same PCM as equivalent absolute settings. A damaged project was rejected while the existing pattern kept producing audio; the existing browser integration passed. |
| ESP32-S3 build | Arduino CLI 1.4.1 / Arduino ESP32 3.3.10, pinned board libraries. `build/littleseed.bin`, 952,416 bytes, SHA-256 `2ddebccc184641a1277dd06c2818f1b868f81e7d27f0056f46c456c2319d3ed9`. Link report: 952,263 bytes of flash and 163,892 bytes of static RAM. That leaves 163,788 bytes in the link budget, not measured free heap or a runtime safety margin. |
| ADV-emu 0.5.6 | The full USB Serial/JTAG and UART0 smoke suites passed on the final image, including the native LCD, Enter, Backspace, Fn+Space, PCM and NVS recall. The final splash was also captured from the emulated 240 × 135 display. These are not physical LCD, keyboard, flash or I2S measurements. |
| Startup fault | The pre-fix RC reproduced the second ROM boot. The UART0 trace identified a stack-canary trap in the FreeRTOS `ipc1` task during GPIO ISR registration. The emulated keyboard now polls its active-low virtual pin and keeps the same TCA8418 FIFO and key map; the physical keyboard driver and stack protections are unchanged. After the fix: 0/10 second boots without injected load and 0/10 under same-core load, all with one ROM boot and no guest assertion. Keep the one-boot assertion. See [boot notes](docs/qualification.md#cold-start-follow-up). |
| Physical Cardputer | Still pending. Use disposable slots, preserve backups, and record `audio reset`, worst service time, p99 bound, min free heap, rejected/empty/underrun counts, and actual dropouts on speaker and headphones. Start with the release unless the owner separately authorizes an RC flash. |

## Next-session prompt

> Work only in `mdmarinato/littleseed`. Read this file and the linked live timing and qualification notes. Check the branch, draft PR and current GitHub SHA before changing anything. Retest the corrected 0.8.2-rc on the same ADV-emu runner with the one-boot assertion intact. If a reset returns, record the hash, host load and second ROM banner, capture USB and UART0 together and symbolize any panic against the matching ELF before editing the startup path. Measure the dense Cardputer audio workload before tuning queues or memory. Preserve the sound, NVS format, connectivity and published assets. Record the evidence and the next action in focused commits. Reply in Brazilian Portuguese. No release, tag, merge or flash without separate approval.
