# Experimental USB-MIDI device

LittleSeed's Cardputer ADV can expose a USB MIDI device to a computer or a
standalone multi-device USB MIDI host/router. MDMA's FM-1 is also a USB MIDI device.
Use an actual host between them, not a passive USB-C to USB-C cable. The
[Cardputer ADV hardware documentation](https://docs.m5stack.com/en/core/Cardputer-Adv)
links its Stamp-S3A schematic, which shows fixed CC pull-down resistors rather
than a dynamically configured USB host connector. The [M-VAVE product page](https://www.m-vave.com/product?id=fm-1)
identifies the other 3.5mm MIDI port as input only, separate from audio output.

## Isolated build and host test

The production/default build stays in hardware CDC/JTAG mode. The new probe is
an explicit alternate build profile, not a release:

```sh
make usb-midi-test
SEED_USB_MIDI_PROBE=1 make firmware
```

Use the pinned Arduino CLI 1.4.1 and Espressif core 3.3.10 described in
[Development](development.md#cardputer-adv-firmware). The opt-in profile writes
`build/littleseed-usb-midi-probe.bin` and a separate flash-profile directory.
Do not substitute it for a stable firmware binary. No firmware upload is part
of either command.

The ESP32-S3's hardware CDC/JTAG and TinyUSB device share the native USB PHY.
The probe uses TinyUSB mode (`USBMode=default`, `CDCOnBoot=default`), one
explicit CDC console and one explicitly registered MIDI interface; do not combine
this profile with the hardware CDC console or an auto-started CDC interface.
The emulator UART path remains available; the alternative CDC console is
compiled but has not been tested over USB on a physical Cardputer. The probe
does not rely on a USB host driver, external VBUS or added descriptors from a
second library.

## Transport boundary

The device uses Espressif's pinned USBMIDI MIDI 1.0 packet API, not USB audio.
It accepts cable zero, channel voice messages and Clock/Start/Continue/Stop
(F8/FA/FB/FC), checks CIN and data bytes, and discards malformed, SysEx or other
system traffic. No running status is reconstructed across USB packets.
A single UI/control-task owner may poll at most eight packets per call. Events
include source = USB, connection epoch, and message bytes. The RX callback
does not send anything; a caller must intentionally call `sendLocal` and hold
the current armed epoch. Writes return the backend success/failure without
retry. Clock role is explicitly none, local leader or remote leader; local
clock cannot echo received clock. BLE and USB must have a single shared clock
owner, never two independent leaders. The USB and BLE profiles now share the
same Leader/Follower and RemoteNotes model, but remain separate mutually
exclusive firmware builds.

On link change or explicit disarm the epoch advances and the transport will not
rearm itself. The owner must drain pending packets and explicitly arm again.
A bounded drain is not proof that no newly arriving packet exists. Polling
observes USB mount and suspend state; a complete unplug/replug between polls
may not be detectable, and the USB stack's runtime behavior needs physical
qualification. No MIDI note or control changes are synthesized by disarming; the
audio owner clears its source-local RX key ledger and monitor voices on an
epoch change. A follower also stops the externally timed sequencer and
requires explicit local play after disconnect. It never forwards RX as local TX. Do not connect a DAW feedback/Thru route.

Received CC7 controls [remote monitor volume per channel](development.md#experimental-reciprocal-ble-follower-and-optional-note-monitor).
It leaves local tracks and the saved mix untouched.

## Explicit local roles

Mount on a USB MIDI host that exposes separate input and output and route
LittleSeed's output to MDMA's input for leader mode, or route MDMA output to
LittleSeed input for follower mode. Disable MIDI Thru/feedback and other
clock leaders. On the Cardputer, enter one command at a time:

| Command | Effect |
| --- | --- |
| `usb status` | Reports mount/off/fault or role, held RX keys, monitor voices, dropped notes and follower BPM/phase. |
| `usb diag` | Sampled TX queue depth (Q current/max), due lateness (L latest/max ms), distinct due groups (G), accepted USB event packets (P), accepted events (E). |
| `usb diag fault` | Due waits (W), stale timing (S), bunched realtime (B), reversed timeline (R), write faults (T), link faults (F). |
| `usb diag release` | Cleanup note-off attempts (A), accepted releases (R), failed release attempts (F), unresolved notes (U), unconfirmed Stop (S). |
| `usb diag rx` | Observed valid USB event packets/messages (P/M), sampled aggregate RX queue depth (Q current/max), UI-to-owner dequeue age (A latest/max ms). |
| `usb diag rx clock` | Observed F8 count, accepted/ignored clocks (A/I), and FA/FB/FC transport counts. |
| `usb diag rx jitter` | USB has no sender wire timestamps. Displays observed UI arrival spacing A min–max ms and sample count N only. |
| `usb diag rx notes` | Source-local Note On, Note Off, CC123, and monitor capacity/Nyquist drops. |
| `usb diag rx fault` | Invalid/unsupported packet rejects, musical RX overflow (Ov), stale owner input (Old), arrival gaps (GapA), other observed link faults (F), diagnostics-only drops (Dx). |
| `usb diag rx state` | Follower timeouts (Tout), link endings/losses (Loss), local follower stops (Loc), source-local panics (P) and cleared keys/voices (K/V). |
| `usb diag rx conflict` | Last detected competing-peer reason (FA/FB/F8) and conflicts acknowledged by the audio owner (C). |
| `usb diag rx monitor` | Actual monitor changes (M) and independent voices cleared on mute (V), not source panic counts. |
| `usb notes on` / `usb notes off` | Select opt-in local audible RX monitor before arming. Default is off. |
| `usb monitor` / `usb monitor on` / `usb monitor off` | Query or request live monitoring on the current armed epoch. Await an audio-owner ACK before treating the change as applied. |
| `usb tx notes on` / `usb tx notes off` | Select opt-in outgoing local sequencer notes before arming. TX notes default off and require the leader role. |
| `usb tx lanes` / `usb tx lanes 14` | Query or choose the shared MDMA lane allowlist. Default 1245; set only while off, using unique digits 1/2/4/5. |
| `usb help lanes` | Display one-based destination roles: 1 drums, 2 bass, 4 lead, 5 pad. |
| `usb arm monitor` | Receive note events without any MIDI clock or transport output. |
| `usb arm leader` | LittleSeed is the single local MIDI clock leader. Stop and play from a fresh local start if already running. |
| `usb arm follower` | Stop LittleSeed's free-running clock and wait for remote FA (Start) + first F8. Do not start a second leader. |
| `usb off` | Immediately disarms the audio owner and drops stale output. Attempts targeted note-offs for accepted outgoing notes and a Stop only after accepted Start/Continue. Reports pending or unconfirmed peer release if needed. |

Enumeration alone never arms a role or sends a MIDI message. Audio rendering
uses the existing real Player/Terminal observation API and shared BLE leader
logic to produce FA + first F8, 24 PPQN F8, FC pause/stop and FB resume.
The producer stages up to 96 events per block and inserts them in a fixed
96-entry transmit queue after the speaker accepts the block. The UI attempts
at most eight outgoing packets per service pass. No USB I/O or
blocking queue operation happens in the audio task. UI polls up to eight
incoming packets per pass into a 16-entry musical RX queue; the audio owner
consumes at most 16, each tagged to the connection epoch and observed UI
poll time. Valid clock/transport filtered by an exclusive local/monitor role
uses a separate eight-entry diagnostic-only queue. Those events cannot mutate
the engine or crowd out musical RX. If the telemetry queue fills, Dx counts
missing observations, which never disarm the musical route. Note-on,
note-off (including velocity-zero) and CC123 update only a source-local key
ledger and, if explicitly enabled, up to eight independent sine monitor voices.
The monitor is mixed after regular Player rendering, never steals sequencer
voices, and rejects excess or above-Nyquist notes. This is a listening monitor,
not external control of LittleSeed's track synths. CC mapping, MIDI song
position and packet echo remain unsupported.

### Live source-local monitor

The initial `usb notes on/off` setting is immutable in a link snapshot.
While any leader, follower or monitor role is armed, use the separate
`usb monitor on/off` commands to request a change. They enqueue at most
one by-value epoch/ticket request from the UI. `usb monitor` reports pending
until the audio owner processes and acknowledges that exact ticket, then
reports actual ON/OFF with held keys (K) and monitor voices (V).
A second request while one is pending is rejected; a stale old-epoch
request cannot alter a new link. `usb status` includes RXon/RXoff/RXwait
for the actual/pending state.

Muting instantly clears only the isolated remote monitor voice slots.
The source-local held-key ledger and drop counter remain. Re-enabling
does not revoice already held notes (including duplicate Note On):
a normal Note Off followed by a new Note On is required. The independent
local PCM, TX note tracker/accepted ledger, due timeline, clock leader or
follower phase and BLE/USB link are unchanged. No automatic Stop, panic,
role change, reconnect or MIDI response is sent by this request. This
live setting applies to the current epoch only; it does not change the
initial setting for the next arm. Explicit off/loss still clears the
source-owned remote notes as before.

### Native sequencer note output to MDMA

Before arming, optionally select `usb tx lanes 14` (or another non-empty
subset of 1245), enter `usb tx notes on`, then `usb arm leader`. If the
sequencer was already active, TX reports `wait`; use explicit Stop and Play.
The setting must be off before arming a follower or monitor. The same bounded
LocalNotes tracker used by the BLE profile captures actual native trigger
pitches and velocity/gate events, holds chords by reference and reconciles
mute/revoice/pause/stop. It does not inspect or retransmit received MIDI.

The mapping is MDMA-specific, not General MIDI: one-based channel 1 drums
(Kick=36, Clap=39, Snare=45, ClosedHat=37, OpenHat=38, Shaker=41,
Percussion=40), channel 2 bass, channel 4 lead, channel 5 pad. Native velocity
and gate duration follow the actual sequencer. The shared LocalNotes tracker
filters actual outgoing triggers by this allowlist before note ownership; it
does not mute or change local synthesis. The selected mask and role are immutable for
the active epoch. A same-epoch mutation at the audio owner also faults the
link instead of silently replacing held tracker references. Stop sending, allow scoped cleanup to finish, change lanes
while off and explicitly re-arm. The USB endpoint also refuses any queued
musical message outside the armed leader's enabled lanes before writing it
(not a filter on incoming notes, clock or the local mix). Clock/transport precedes note
events at the same rendered frame. The host router must use the correct
MDMA input, with no MIDI echo and no other clock leader.

The USB UI keeps a separate bounded ledger of note keys whose endpoint write
was accepted; this differs from the engine's intention if a queue/write fails.
Off or a fault disables the owner immediately, then attempts only targeted
note-off messages for those keys, with at most eight attempts per pass and a
100 ms cleanup deadline. It never sends broad CC123 to an arbitrary host.
The USB transport stays armed during this bounded cleanup only; no queued
music escapes. If unplugged or blocked, the peer release may be unconfirmed.
Use the receiver's local panic before reconnecting when this is reported.
An accepted USB endpoint write is not proof that a remote instrument played
or released the note.

### Competing-clock safety

While explicitly armed as a local leader, the USB profile examines valid
role-filtered realtime input before either RX queue and before scheduled
outgoing writes. A peer Start (FA) or Continue (FB) is immediate conflict
evidence; three corroborated F8 pulses with distinct observed intervals
of 8–70 ms indicate another clock (or a feedback loop). A Stop (FC)
resets an unfinished candidate; duplicate/batched timestamps and isolated
or implausibly spaced pulses do not add confidence. USB uses only the
shared arrival-time path, with no fabricated wire timestamp. A malformed
or unsupported cable packet is not evidence.

A detected conflict disarms the transport epoch, discards queued output
and attempts scoped note release and a Stop only if this link previously
accepted a local Start/Continue. The local sequencer is not stopped,
retimed or switched to follower automatically. Query `usb status` or
`usb diag rx conflict`, eliminate the other clock/Thru route and explicitly
re-arm. The conflict detector runs even if the diagnostics-only queue is
full, and valid conflict evidence takes priority over a same-poll musical
RX overflow. It never runs in monitor or follower role. The UI retains
the reason even if the audio owner did not yet acknowledge that epoch
(C may be zero in that case). The offending packet may be absent from
dequeued-watch counters because cleanup intentionally drops pending RX.

This only detects competing realtime that reaches the selected MIDI route;
it cannot prove an external setup has no second leader if that clock is not
routed to LittleSeed. Physical host scheduling/arrival jitter still needs
measurement.

The shared follower interprets FA followed by first F8 as first downbeat;
subsequent six F8 advance one sixteenth. It holds on FC, resumes on FB + F8,
and resets to idle after 500 ms of missing clock. F8 by itself cannot restart
after stop/loss. Local transport/scene reset stops the follower until fresh
remote Start, and chain commands are unavailable while following. The regular
internal tempo never advances phase while externally timed. For USB, the
follower estimates BPM from the directly observed 32-bit UI arrival times
(wrap-safe), rather than synthesizing sender timestamps. The shared receive
diagnostics explicitly disable wire interval/deviation/gap counters for USB.
It rejects F8 arrivals closer than 8 ms, more than two F8 queued per audio
block, or transport arriving more than 50 ms late (other RX >100 ms). This
fails closed rather than replaying a timing backlog. USB and BLE probe
profiles remain mutually exclusive.

In leader mode, USB clock packets carry no timestamp. Both transport profiles
share the same rational RenderTimeline and DuePolicy: due time is anchored
to the render sample timeline with a 24 ms estimated lead, advances only
after a speaker-accepted block, and is invalid if block-start skew exceeds
±100 ms. The UI sends only when a due time arrives, checks actual wall time
before and after each USB write, and rejects stale events (more than 20 ms
late), reversed due times, distinct overdue realtime groups in one service
pass, or F8 sends closer than 8 ms. Ordinary note packets may have distinct
due times within the bounded service budget, preserving due order. Even
if a successful endpoint write finishes late, its note is included in the
accepted-key ledger before any epoch fault is processed. The initial render-to-speaker offset, host USB buffering, display/UI
blocking, and wall time versus actual sample clock drift are unqualified.
If a write, queue, speaker acceptance or timing fault is detected, the whole
epoch disarms; a new local arm is required. The due and release counters
remain visible after disarm and reset on a new arm. They count observed
host/driver acceptance and sampled queue state, not receiver delivery,
acoustic playback latency or actual hardware timing quality.

The receive snapshot is produced by the audio owner and transferred to the
UI through a one-entry report queue, not read concurrently from engine state.
Q includes the musical and diagnostic-only RX queue depths. A is time from
the observed UI poll to the owner's dequeue, not sender-to-instrument
latency. Multiple USB packets may be queued by an external host before one
poll; equal observed arrival times indicate batching, not zero wire jitter.
No wire interval, deviation or sender jitter can be recovered from those
USB MIDI 1.0 packets. Reject counts noncanonical/unsupported packets
discarded before the owner; it is not a count of malformed packets that
caused link loss. Fault reason is the first observed cause in an epoch on
a best-effort basis across UI/audio tasks. Reports remain visible after
disarm and reset for a new epoch. Measure actual MIDI clock jitter,
audio synchronization and sustained render headroom on the involved hardware
before using this profile for live performance.

The host test exercises the same transport template with a fake packet device:
validation across 256 status bytes, cable/CIN and data errors, bounded stale
drain, explicit arm/epoch, no echo or auto-send, write failure, unplug/reconnect,
and directional clock. The owner test uses the actual controller commands and
service boundary with fake FreeRTOS queues and fake USB endpoint, and the actual
Player rendering with an unobserved PCM comparison. It verified 190 real
sequencer clock boundaries at 136 BPM across 76,800 byte-identical PCM frames,
pause/resume/stop, stale epoch and monitor isolation, queue overflow, rejected
speaker block, due-time staleness and unplug/reconnect without auto-rearm.
The reciprocal owner also verified 120 actual externally timed clock
positions at 125 BPM without free-run during extra renders, pause/continue,
500 ms timeout, stale/batched input rejection and no echo. Explicit audible
monitor mixing changed only the post-render buffer and disconnect restored
byte-identical local PCM. The outbound owner exercise verified 44 balanced
real note-on/off pairs and 190 clocks in 76,800 byte-identical PCM frames,
initial kick velocity and gate timing, no RX echo, and targeted cleanup
after simulated write backpressure or an unconfirmed-release deadline. A
separate fake endpoint test injected 12 queued notes over two due times and
verified the eight-packet service/cleanup budget and exact scoped releases.
Explicit lane tests compare actual D1 lane 1 only (9 balanced pairs) and lane
4 only (7 balanced pairs), each with 32,768 local PCM frames identical to the
unfiltered renderer. A fake endpoint test checks canonical selection,
rejection of active mutation, refusal of a forbidden queued lane, and
targeted release of a previously accepted allowed note.
A separate actual-engine 240 BPM exercise rendered 65,536 byte-identical
PCM frames across a wrapping millisecond clock and drove the real USB
controller using a modeled 2 ms UI poll: 286 exact generated clock events,
347 accepted MIDI events, maximum sampled queue depth 6/96 and at most 1 ms
modeled due lateness. Reversed due times, late/bunched realtime, a simulated
slow accepted write and its targeted cleanup were each checked. This is
deterministic modeled scheduling, not physical jitter measurement. Neither test establishes actual USB enumeration, descriptors on the wire,
FreeRTOS interleaving, latency, CDC console usability, heap use or real audio
stability. Receiver tests additionally check sender-timestamp absence and
32-bit arrival wrap, accepted versus ignored clock, owner dequeue ages,
invalid packet rejects, real RX overflow, diagnostic-only flood isolation,
and source-local note drop/panic counts without MIDI echo. Live-monitor
tests verify pending/exact ACK, stale request across epochs, held-key mute
without duplicate revoice, new attack, independent local PCM parity and
unchanged leader TX/clock and follower tick advancement. Competing-clock
tests inject FA before any accepted Start, FB after accepted lane-4 notes
and a pending due note, and corroborated arrival-only F8 under diagnostic
and musical queue saturation. They verify scoped release, no pending note
write, no automatic role change, unchanged independent local PCM, and
ordinary follower/monitor behavior.

## Transport-only qualification on ESP32-S3 toolchain

A source checkout at b83ac3a was compiled with the pinned toolchain and
compared with the probe-disabled and probe-enabled builds. All use the
standard 1,310,720-byte application partition:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Baseline | 974,375 | 164,404 | 974,528 |
| Stock, USB probe disabled | 974,375 | 164,404 | 974,528 |
| USB MIDI probe | 1,039,075 | 196,740 | 1,039,216 |

The stock ELF defines no USB MIDI transport or USBMIDI symbols; its text,
data and BSS totals match the baseline. The stock binary differences were
only application metadata (ELF digest, build time) and image checksum/hash.
The earlier transport-only probe's linked ELF includes the MIDI packet reader and explicit CDC interface;
the write path is compiled in its translation unit and exercised by the fake
transport, but is not retained in the probe ELF because no owner uses it.
The full native host suite and source checks passed. Address/undefined
sanitizers passed the focused test (leak detection unavailable under the
sandbox). This is cross-compilation evidence, not an instrument test.
The compiler's static RAM estimate is not measured runtime heap headroom.

## Sequencer-owner qualification

The owner integration was compiled on the composed BLE/USB transport base
using the same ESP32-S3 toolchain, without enabling both probes:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB MIDI with sequencer owner | 1,043,311 | 197,348 | 1,043,456 |

The linked owner probe includes both USBMIDI packet read and write. The stock
image remains unchanged apart from build metadata and digest/checksum. The
focused transport and owner tests, source checks and owner ASan/UBSan run
(leak detection unavailable) passed. No physical host was connected, no
firmware was flashed, and no runtime timing/heap qualification is implied.

## Reciprocal follower and audible-monitor qualification

After composing the shared BLE follower/monitor engine, the separately linked
USB profile was compiled using the same pinned toolchain:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB leader/follower + optional monitor | 1,046,615 | 197,548 | 1,046,768 |

The stock image differs from the preceding stock build only in the 32-byte
embedded ELF digest and trailing image checksum/hash; all other bytes match.
The probe links the shared follower engine and RemoteNotes monitor, not a
second separate clock or note implementation. The host tests exercise
controller commands, fake USB input/output, actual sequencer rendering and
bounded queue/fault handling. No USB host or instrument was connected during
qualification, and no firmware was flashed.

## Outgoing native-note qualification

After composing the shared LocalNotes tracker from the BLE-note checkpoint,
the separately built USB profile linked it and the USB-specific sent-key
ledger under the pinned toolchain:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB reciprocal + local-note TX | 1,050,483 | 199,204 | 1,050,624 |

The stock footprint matches the preceding stock build; binary differences are
limited to embedded ELF digest, build time and image checksum/hash. The
compiled stock ELF contains no USB MIDI or LocalNotes tracker symbols.
The focused actual-engine/fake-endpoint tests, source checks and focused
ASan/UBSan run passed. Queue allocation consumes additional runtime RAM beyond
the compiler's static estimate. No physical USB MIDI host, FM-1, audio timing,
hardware heap margin or receiver note-release delivery has been qualified.

## Shared due scheduler qualification

Both transport profiles now use the shared timing primitives, but the USB
profile remains separately compiled with its own packet and release budget:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB reciprocal + notes + shared due policy | 1,051,359 | 199,308 | 1,051,504 |

The stock image is byte-identical to the preceding stock build. The USB
focused test qualifies the shared scheduler, exact actual-engine timing in a
modeled poll, scoped cleanup after an accepted-but-late write, telemetry
and PCM parity. Target cross-compilation succeeded with the pinned SDK.
The fixed queues and compiler memory estimates are not a measurement of
physical Cardputer heap or scheduling headroom; no firmware upload or
physical MIDI test occurred.

## Receive diagnostics qualification

The USB-only profile adds the shared receive observation model in explicit
no-sender-timestamp mode. The pinned toolchain linked these application
images with separate build flags:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB with receive diagnostics | 1,053,863 | 199,508 | 1,054,016 |

The stock image is byte for byte identical to the previous stock build and
contains no USB MIDI/RxDiagnostics symbols. Focused tests verified the
32-bit USB observation-time wrap and tempo estimate without fabricated wire
metrics, role-filtered clock observation without musical mutation,
owner dequeue ages, raw rejects, actual queue overflow, isolated diagnostic
queue flood, source-local notes and panic statistics, and all preceding
clock/note/PCM tests. The native host suite and source checks passed.
Neither USB enumeration nor actual packet jitter, memory headroom or
physical note release has been measured; this checkpoint does not flash
either instrument.

## Explicit destination-lane qualification

The USB profile now consumes the same MDMA destination-lane parser, formatter,
allowlist and native LocalNotes gate as the BLE profile. Cross-compilation
with the pinned toolchain used separate USB and stock build flags:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB with explicit TX lanes | 1,054,515 | 199,516 | 1,054,656 |

The stock application differs from the previous stock build solely by its
embedded ELF digest and trailing image checksum/hash, with identical flash
and RAM footprint and no USB or LocalNotes tracker symbols. Focused tests
verified the actual selected channel notes and unchanged PCM, command
selection, forbidden-queue rejection, and accepted-key cleanup. This is
source/host/cross-compilation evidence, not a measurement of hardware timing
or actual delivery.

A follow-up corruption test injected a changed lane mask into the actual
control queue without changing the epoch after lane-4 note writes. The owner
faulted and the USB endpoint released exactly its previously accepted
lane-4 keys, followed by Stop. The additional guard was target-linked at
1,054,611 flash bytes, 199,516 global RAM bytes, 1,054,752 application bytes
(USB-only). No hardware was contacted.

## Competing-leader qualification

The USB profile consumes the shared peer-clock collision classifier through
the explicit arrival-only path. It remains a separate build from the BLE
profile:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB with competing-leader guard | 1,055,159 | 199,540 | 1,055,312 |

The stock application is byte-identical to the previous stock build. The
focused actual-owner tests verified competing FA before local transmission,
competing FB after accepted local notes, corroborated arrival-only F8, candidate
reset/noise/duplicate handling, queue saturation, scoped accepted-key cleanup,
dropped pending music and unchanged independent local PCM. Full native host
and pinned target compile checks passed. Physical link behavior, actual
clock jitter, delivery of panic notes, and hardware memory/audio deadlines
remain unqualified.

A follow-up exact-source host audit reproduced a false F8 conflict from a
single already queued 24-packet burst: three saturated eight-packet UI polls
12 ms apart appeared to be three independent arrivals, even though the
endpoint never established a drain. The USB-only controller now evaluates
F8 cadence provisionally and commits it only if the endpoint was already
drained before the poll and is confirmed drained after it. A saturated
poll resets F8 evidence; the next short/empty drain of the remaining backlog
cannot seed evidence either. This deliberately loses ambiguous evidence
rather than inventing a sender timestamp. Valid FA/FB still fault
immediately even in a saturated/overflowing poll; FC clears the candidate
and genuine musical RX overflow remains fatal. Role filtering, diagnostics,
accepted-key cleanup, local sequencer, generated notes/clocks and follower
behavior are unchanged. The actual controller/device fake test drains the
24-F8 backlog and a nine-packet backlog with a short final drain, then
requires three subsequent clean 12 ms arrivals for F8 conflict, verifies
explicit FA in a saturated poll, real RX overflow, and unchanged local PCM.
This qualifies known software backlog evidence only: no actual USB sender
timestamps, hardware latency, acoustic phase, or guarantees against an
indistinguishable under-budget host batch.

## Live source-local monitor qualification

The USB profile uses the same portable MonitorOwner/RemoteNotes request and
ACK semantics as BLE, separately linked under the existing USB flag:

| Build | Program flash (bytes) | Reported global RAM (bytes) | Application image (bytes) |
| --- | ---: | ---: | ---: |
| Stock, both MIDI probes disabled | 974,375 | 164,404 | 974,528 |
| USB with live remote monitor | 1,056,251 | 199,572 | 1,056,400 |

The stock image has the same flash/RAM footprint and differs from the previous
stock application only in its embedded ELF digest and trailing checksum/hash.
Focused controller tests show exact local PCM during live mute, retained held
keys, no revoice on enable or duplicate Note On, fresh attack behavior,
acknowledged requests, stale request rejection, unchanged leader TX/clock and
unchanged follower phase. The pinned target compile and source checks passed.
This is not physical monitor audio, MIDI enumeration, timing, heap margin or
hardware deadline evidence; neither instrument was flashed.
