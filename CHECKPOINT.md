# LittleSeed 0.9.0 · official OTA release

[Release](https://github.com/mdmarinato/littleseed/releases/tag/v0.9.0) · [Files and checksums](downloads/README.md) · [Install and recover](docs/install.md) · [Software checks](docs/qualification.md)

Application revision `7b6b10264a31411de71e73aabe144162e543f8a6`. No physical validation is claimed. Earlier checkpoints below describe their own builds and release status.

## Historical record · LittleSeed — checkpoint 103/100 (consolidation correction)

Exact100 hosted Build and tests run52920929240: native terminal and real browser/WASM job163840561257 SUCCESS; Cardputer firmware actual compile974311/164404 and diagnostic version0.8.8 PASS, then stock provenance step failed generic missing build data. CodeQL52920929239 all SUCCESS. Actual pinned Arduino CLI1.4.1 fresh temporary HOME default config dump returned empty config (missing data/downloads/user), while earlier qualified local explicit config had them. CI now initializes one fresh ignored explicit config and passes same absolute dirs to core install, stock compile and provenance collector; safe stage-labeled diagnostics identify missing/invalid data without raw private paths; identity/actual artifact checks remain strict. Default-only and explicit config on actual CLI, synthetic refusal and prior full exact local stock provenance passed. Narrow docs hygiene removes internal path and marks obsolete pre-reservation NVS approach historical; history preserved.
- Root composed full make test check-sources EXIT0 with both USB backlog and follower cadence corrections, CI/provenance/profile/package regressions and 43 actual host CLI. Isolated USB correction full host/104 PCM and ASan/UBSan pass; exact separate USB1056523/199572 bin1056672 SHAf053f87c2b07883fe0715037867161d5684a971d147d04c24c7af4b434aac181, stock974375/164404 bin974528 SHAd8f765adc80086ab6fea792fbdc9e4f5cfdb4ab8854bd67a0e3dfdc07f242415. Isolated follower stock and BLE links pass BLE1292287/172460 bin1292432 SHAef4bf1b6123fc0163a98b755e4001469a47e314667633939c84b956769c962f7; combined composed sanitizer and exact candidate rerun pending. Prior exact100 all5 compile-only runner source proof passed. New exact hosted CI required; physical/SDK distribution gates remain unresolved. No release, flash, deploy or main integration.

---

# LittleSeed — checkpoint 102/100 (consolidation correction)

Actual LS100 Terminal/Player→Leader→Follower native BLE sender timestamps and USB arrival path: omitted one original 140 BPM F8, 430 source/429 accepted pulses, 24 incorrect BPM observations and no unknown. Shared Follower now qualifies relative continuous cadence as well as plausible absolute gaps, clears measured BPM on discontinuity/invalid and reacquires after clean quarter, while accepted pulse phase/ticks unchanged and no synthesized clocks. UI diagnostics show `-- BPM` until measured, valid-only tempo callback prevents zero entering engine scheduling. Actual queued140→40 transition and clean40/240 native codecs/phase pass.
- Root composed real BLE and USB-owner tests EXIT0 with both freshness and cadence changes: drop430/429 accepted/no false estimate, phase, remeasure, clean lower/upper, USB UI unknown/125 BPM; prior actual saturated-backlog test still passes. Isolated exact host BLE/USB owner pass; stock compile-only974375/164404 and 974528B, only observed app hash/build-time/checksum region changes vs exact100 stock, partition/bootloader identical. Separate BLE/USB target links ongoing, no physical timing claim. Exact historical100 draft host/WASM/Chrome/CodeQL pass, firmware CI provenance failed (local config correction pending); all five candidate100 compile-only profiles pass separately. No remote move until tested consolidation corrections, no merge or official release.

---

# LittleSeed — checkpoint 101/100 (consolidation correction)

Actual exact100 USB fake/owner reproduced stale single24-F8 backlog split into three saturated 12ms-separated polls falsely triggering competing-clock fault at536ms (local sequencer PCM retained). Controller now treats F8 cadence provisionally and commits evidence only when endpoint was drained before and remains fully drained after poll; any saturated or final short backlog drain clears candidate. Immediate valid FA/FB and FC behavior, overflow/fault priority, clean genuinely spread F8 collision, accepted source ownership and no invented clock remain unchanged.
- Root actual composed USB owner suite EXIT0; tests24-F8 saturated,9-F8 + short final drain, three fresh arrivals still conflict, immediate FA during saturation, receiver overflow reason and exact local PCM. Isolated full43 host/104 factory PCM and library/factory SHA EXIT0. Final isolated sanitizer and actual stock/USB compile-only verification in progress, no new physical assurance; keep candidate held until evidence closes. Current PR53 exact100 CodeQL/native/browser PASS, firmware provenance accessory step FAIL (separate environment-config correction underway); this is a genuine consolidation defect correction, no merge or release.

---

# LittleSeed — checkpoint 100/100

Actionable host set recovery: previously multi-source recipe import emitted only generic source missing/stale with no entry identity, and mix file display only 32-bit diagnostic hash. Now strict validated generic ref and 1-based failing entry, actual existing admission reason (missing, sample PCM unavailable, no clock, unknown), expected/current complete raw Session length and SHA-256 on identity mismatch; malformed rows expose only index, no unvalidated text/path/raw record. Mix file import/export adds exact SHA for matching source; retains old failure prefix, no mutation/replacement command. Recovery uses explicitly import matching .lsm into empty slot/fresh shell or matching factory build/replan; absent sample PCM not reconstructed.
- Root composed actual take-shell43/check-sources EXIT0; isolated full fresh-clone43 incl exact 104 factory PCM/library/factory bytes and seven focused ASan/UBSan CLI PASS. Actual second-entry/duplicate/factory/v1-v2/missing source/admission failure outputs correct, prior plan/live state and successful WAV/MIDI/cues exact. Host-only no firmware changes.
- 100 substantive checkpoints reached; start exact candidate consolidation, audit branch/main, run full host/WASM/required real browser CI and separate target/physical/licensing gates. No release or main integration until mandatory checks qualified.

---

# LittleSeed — checkpoint 99/100

Explicit local compile-only profile runner: existing builder isolates USB only and other experimental flags can overwrite local stock. New runner archives exact committed source SHA into separate NEW contexts per fixed profile (stock, BLE-only, USB-only, SD+RTOS, standalone slot-info), sanitizes inherited SEED/build flags, requires pinned CLI/core/clean library source, checks actual staged/compiled source, FQBN/options and exact compiler defines, program/static globals and partition capacity, expected NUL diagnostic markers and every foreign marker absent. Distinct app/boot/partitions names+SHA and log retained; failure report and no reuse/promotion/flash. Reuses stock provenance sketch checks, no CI/deploy mutation.
- Root actual make check-sources EXIT0, isolated fake invocations/source archive and wrong marker/flags/size tests pass; actual historical LS96 stock+USB full inspect, BLE+SD exact source/opts/log/compiled artifact checks as in98. Root actual new runner slot-info exact LS96 76466f5 fresh compile-only-pass in isolated profile-runner evidence LS96-slot-info: program976623/1310720, globals164476/327680, app976768 SHA1ffc7762951248ea07862c3ab7511dfd2d3959f498fcb1b6cefe842d927df8f1, boot3200b166... partitions148b959c..., expected slot markers present all BLE/USB/SD foreign absent. Report physical_qualified=false, no device. This completes separate compile-only evidence for historical exact LS96 native source; later host/tool sources do not change firmware, future tagged candidate must still be qualified as exact commit. No release/flash/push outside checkpoint.

---

# LittleSeed — checkpoint 98/100

Host-only immutable set recipe `set export-recipe NEW.lsset` / `set import-recipe EXISTING.lsset` stores strict bounded ASCII v1 ordered generic references/bars/raw source byte length+SHA-256 (1–8 entries, max719B), no paths/audio/auto mix load or missing material reconstruction. Resolves current local RAM/factory records through independent actual admission, compares exact immutable candidate source hashes, replaces plan only after every source passes; keeps previous plan/slots/live PCM on failure. Shared bounded nofollow host reader and existing no-replace writer. SHA host implementation cross-checked independent hashlib vectors and actual records.
- Actual two processes with repeated mix1:1 studyA7:1 mix2:2 mix1:1, exact v2 551B/v1 319B/factory755B raw and hashes, recipe314B, 200411 frames PCM40156861; WAV400866B MIDI422B/80events/4tempos/19200ticks JSON1547B all byte-identical plus recipe roundtrip. Mismatch same byte length, stale factory/v1-v2/slot missing, wrong size/grammar/oversize/symlink/FIFO, duplicate digest tamper, 8 max, race and shortwrite32 all guarded; repeated refs preserve order. Root composed library/check-sources+42 shell EXIT0, isolated full42/104 exact PCM/factory/library and six focused ASan/UBSan PASS. Host-only no firmware/flash/device claims; original project/synthetic fixtures.
- Separate actual exact LS96 pinned profile links (root, after interrupted session resumed, no flash): BLE program1292067/1310720 (18653 free), globals172460, bin1292208 SHA0103c29d3d8a37db1f7ed42cdd3a8a48886d89d6e37357e39ad028189ade5bf9; USB1056251/199572 bin1056400 SHA064a93a157831827f6b9da2a8fd1d3272b2d1c1ef29988fc335f48379a7c6223; SD+RTOS1050647/182028 bin1050800 SHA919c83096ceed6b9c69442a4d798cf97953edeb89e7fdee3ff07dbf91a3f24f0. Stock independently preserved as in97. Exact source LS96, later changes host-only; no combined profile/physical qualification.

---

# LittleSeed — checkpoint 97/100

CI stock firmware provenance, verified against actual clean committed source and selected compiler output, captured in existing (non-public) firmware CI artifact; release checks report against exact tagged checkout and three artifact digests before packaging. Exact source/copy/Arduino #line-normalized compiled sketch and generated factory hashes; exact stock FQBN/40-40-80MHz/-Os/board config; Arduino CLI1.4.1 commit e39419312, core3.3.10, esp-x32 2601/gcc-g++14.2.0, esp32s3-libs3.3.10, observed tool/archive hashes, explicit unknown unavailable caches. Clean local tag-at-HEAD pins M5Cardputer1.2.0 2d4fa664 (actual metadata1.1.1), M5GFX0.2.21 5268353c, M5Unified0.2.11 28c6a1f0. No private paths; no bulky toolchain/images added to public output, five download assets unchanged.
- Actual fresh exact published LS96 76466f5 stock build in detached clean clone: program974375/164404 globals bin974528 SHA835420732e58e4e2460a3b72e32aa474ec4b89fa0166914f398ed993b218e771, bootloader3200b166f3d3cb2e30006db6f14ab21a7f42892ffbe4d77fc7aade9aa49f2002, partitions148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1. Actual independent CLI emit/release-style verify with copied artifacts and 52 native sources + factory, 9566B report SHA d589b4a20524865dc8367b765b1516772e4e6d0faae350a806b8ba3c34cdd7f2; all 3 installed package caches match metadata, CLI archive observed-only. Exact source mismatch historical build correctly refused.
- Root make check-sources EXIT0: provenance synthetic fixtures (stale/missing/identity/profile/archive/private-path/artifact), existing 13-member release and refs tests. Root clean LS95 baseline→95 preflight exact104 PCM and factory/library PASS. Future tagged source must regenerate provenance from its real CI build; no reuse of LS96 evidence or claim independent reproduction/physical. No release, workflow dispatch, flash or new public binaries.

---

# LittleSeed — checkpoint 96/100

Host-only stopped `take-shell --ram` editable mix transfer: explicit `mix export N NEW.lsm` and `mix import N EXISTING.lsm` empty RAM slot preserve exact existing v1/v2 Session bytes and full structural/checksum validation, source hash and sample reference metadata; no implicit load/migration/hotkey/apply/plan mutation. Opened regular file handle bounded before read, final symlink/reparse/FIFO/trunc/extra/oversize/checksum refusal, exact EOF/close; race-safe existing no-replace writer; ancestor paths are user-selected resolution, not sandbox guarantee. No native firmware changes or physical file transfer claim.
- Actual separate real CLI processes v2 551B source43d20005, WAV/MIDI/cue/exported Session bytes equal, 38628 frames PCM117d552d, WAV77300B MIDI73B/8 notes/3840ticks JSON525B. v1 fixture raw retained/no migration, WAV/MIDI equal. Sample-ref preserved and set admission refuses when source unsupported; competing distinct writers one winner, child64B cap failed write leaves final absent. Root composed targeted take-shell39/check-sources EXIT0; isolated full39 host/104 exact PCM/factory/library and focused ASan/UBSan pass. Windows final-handle reparse/disk checks source-only, no actual Windows runtime. Existing protected music not fetched; original synthetic/project fixtures only.

---

# LittleSeed — checkpoint 95/100

Release tag/source/application version binding. Exact checked-out native diagnostics literal supplies one numeric source version, actual regular non-symlink bounded application must contain matching set of NUL-terminated diagnostic labels (no fixed offset, absence/mixed/wrong/unterminated labels rejected). Firmware CI checks actual compiled label before artifact checksums; release checks exact vX.Y.Z tag against source and image. Prevents old stock binary packaged under a new version even if all digests valid; not independent code/runtime or physical provenance.
- Root actual make check-sources EXIT0, existing final isolated stock 0.8.8 binary verified by real entry, same binary tagged v0.8.9 refused as expected. Synthetic source/target version negatives and 13-member artifact/CI-ref regression pass. Existing stable pins/source version unchanged, no firmware build mutation, no tag/release/remote workflow dispatch. Arduino/library pinned versions still need resolved toolchain/SDK artifact provenance and physical profile qualification.

---

# LittleSeed — checkpoint 94/100

Actual GitHub Actions REST example documents workflow path `.github/workflows/build.yml@main` (https://docs.github.com/en/rest/actions/workflow-runs#get-a-workflow-run); initial bare-path-only checker would refuse real successful runs. Release packager validates exactly five fields, exact ci.yml filename and optional nonempty valid ref via git check-ref-format, still exact workflow name, push/dispatch, success and tagged SHA; PR merge-ref, wrong prefix/path, empty/traversal/option/whitespace/extra fields/wrong SHA rejected.
- Root actual make check-sources EXIT0; 13-input integrity/ZIP regression still passes with documented bare/@main/@refs/heads/feature/next/@refs/tags positive and malformed negative fixtures. Actual disposable packaging rehearsal using existing local stock image/flash-profile and exact LS91 project demo/WASM artifacts generated all four product hashes and 19MiB staged package and verified then removed. This is local packaging proof, not CI provenance or a new release; no remote workflow dispatch/tag/deploy/physical actions. Stable pins unchanged.

---

# LittleSeed — checkpoint 93/100

Standalone saved-slot probe now reserves genuinely stopped owner before UI slot NVS read. Two-phase existing FIFO/boolean ACK+one-flight Session loan (no new session buffer/render/queue): owner checks actual stopped before grant, continues silence while gated, rejects unexpected owner events; UI read only after grant, closes Inspect or Cancel after NVS end, retries close on full FIFO, no timeout/optimistic release. Cancel before grant skips read, failure closes; owner may refuse if queued Play already started. Explicit plain Stop (case-sensitive, trimmed spaces/tabs) defers through close/refusal and queues before later Play; shows Stop queued only after actual FIFO acceptance and if foreground still owns status, no newer busy overwrite. No destructive legacy stop() conversion. UI NVS synchronous; no physical responsiveness/DMA/flash timing claim; unrelated recipe NVS not same slot.
- Root composed full test check-sources EXIT0 and final focused library/take-shell36/check-sources EXIT0. Actual NativeQueue+Player grant/refusal, no pregrant read, silence render256, full retry, cancel/read failure, deferred Stop/Play, stale feedback tests. Independent source review found no remaining core unsafe state, isolated final full36 shell/104 exact PCM/factory/library and ASan/UBSan EXIT0.
- Final separate actual probe program976623/1,310,720 globals164476 (+72 vs stock), bin976768 SHA5ee27a28cc84bd53f977da83dd739e655462babee10c1532bccb9f2c83ff6445; stock974375/164404 bin974528 SHA602614b139a6f0eff2ff78e0bc31af84e93749f2b23cb1166624ff59b3a13bc2 restored, reserve strings absent stock. No combined profile, physical NVS/flash or release.

---

# LittleSeed — checkpoint 92/100

Official-release preparation: existing manual draft upload now requires exact named successful CI workflow path at tagged SHA, only push/workflow_dispatch (PR head SHA may be a tested merge ref). CI writes exact two flash-profile and nine demo checksums alongside firmware and simulator. New offline packager verifies all13 explicit regular-file digest/name/order inputs before new output, copied firmware/simulator and exact ZIP entries/uncompressed hashes, then four-product SHA256SUMS.txt. Draft rechecked immediately before explicit five-asset upload; previous manual publication and stable pins unchanged.
- Root actual make check-sources EXIT0 including offline synthetic package regression: 13 individual corrupt artifacts, ZIP member/content checks, stale/missing/path/extra manifest, existing output, wrong CI name/path/SHA/event/status refused; Python/YAML/local links checks pass in isolated branch. No CI dispatch/tag/release/push outside checkpoint, no device. Actual LS91 clean isolated WebAssembly10/10, native/WASM 60+24+12 records byte exact, real Chromium still unavailable and required; no qualified new release yet.

---

# LittleSeed — checkpoint 91/100

Standalone experimental SEED_SESSION_INSPECT_PROBE: stopped-only `slot info 1–4` reads NVS slot using existing one-flight Session buffer, owner revalidates actual stopped state, full v1/v2 structural+checksum validation without apply, reports bytes/version/BPM/enabled tracks/sample-reference/hash metadata. Host take-shell actual FIFO/ACK path shares parser, 551B/137BPM and dense7150B source exact; sample patch/lock references flagged, corrupt/truncated/invalid BPM refused, 8192 live PCM samples and session/hotkeys unchanged. Layout-ok is not set admission; asynchronous UI stopped screen/empty FIFO is NOT reserved stopped state; real Play may start before UI NVS read, owner recheck refuses rather than apply.
- Independent review caught stale inspect foreground ACK overriding newer command/busy. Fixed explicit UI intent admit/dismiss on new deliberate key/UART/Stop; always finish one-flight loan but stale/unexpected ACK cannot change foreground feedback. Actual NativeQueue+Player scenario stale screen→Play/RequireStop, full FIFO Stop/late ACK, fresh retry. Root composed initial full test check-sources + final focused library/check-sources EXIT0 incl104 scenes; isolated final full host35 shell, 104 exact PCM/factory bytes and ASan/UBSan EXIT0.
- Actual separate probe975335/1,310,720 program (+960 vs stock), globals164468 (+64), bin975488 SHA2e272bb9b987cf6c75be7975c054f424f04443feecb2006ee2ff2b75dbc487d5; stock974375/164404 bin974528 SHA05b4407551c23f7ee5127dee85a254a90bc55cc7c8e3b719405bc0cae70873b0 restored. Probe mutually exclusive BLE/USB/SD/RTOS, no added session/render/queue allocation or physical flash/NVS timing claims.

---

# LittleSeed — checkpoint 90/100

Reproducible local WebAssembly qualification without weakening required browser gate. Fresh isolated LS88 setup initially failed because npm default home cache unavailable; actual fixed repo-ignored cache default (overridable) made pinned Zig0.15.2 + exact npm lock install pass. New check-wasm builds actual offline simulator, exports Night Garden and runs ten real WebAssembly engine tests independently. check-simulator still runs those plus actual browser test, explicitly fails on unusable configured Chromium binary; full make check unchanged gate.
- Actual isolated make setup PASS, make check-wasm PASS10/10, 1.5MiB bundle SHA f85adb0ff3287403dda62c858544d386bba6159112eee1cc199dff815189a114 at prior exact base; independent real native compiler and WASM match60 genres/24 studies/12 crossovers byte for byte, 104 native scenes. Actual check-simulator fail-closed after 10/10 because /usr/bin/chromium wrapper lacks binary; normal pinned Playwright browser download explicitly inaccessible, no real browser result. Root composed source checks verified. Native runtime/firmware unchanged, no flash/deploy.

---

# LittleSeed — checkpoint 89/100

Reproduced native SAMPLE POS lifecycle defect: deliberate physical/emulated button or UART Stop could leave asynchronous snap intent active, and a stale/hidden ACK could modify a retained local draft or clear unrelated queue-busy. Shared stop logic dismisses snap immediately; accepted real owner Stop alone cancels preview (no extra FIFO event). Full FIFO retains editor/draft/busy and does not claim Stop/cancel; non-Stop UART input follows targeted cancellation guard. ACK applies only visible active matching editor/source/revision/intent; stale/dismissed/hidden ACKs drain without clearing unrelated busy.
- Root composed full make test check-sources EXIT0, exact lifecycle full Stop/accepted Stop/UART/hidden stale ACK and exhaustive3838 snap+6060 audition, full104 scenes and source/PCM regressions. Isolated focused ASan/UBSan/float-cast-overflow PASS.
- Actual isolated SD+RTOS target: program1,050,647/1,310,720 (+344), globals182,028, bin1,050,800 SHA8a06944045f9d8762d0f8048ebcbb30a8d62b199dffeee61c751124b7ccb7208; separately stock974375/164404 bin974528 SHAcd31e2d4a292ec42598b97243d758031c2cc9f0248bc2902d85aaf7b1c1f2afb, stock restored. No flash/physical RTOS/DMA claim.

---

# LittleSeed — checkpoint 88/100

Actual native Session record budget and bounded immutable two-snapshot host feasibility: factory 104 min633/median858/p95 923/max953B, empty515 and acid663/house735/dusk648. Dense 8 tracks/512 steps/128 locks3875B, +20 drones4337B, +12 long bindings7150B. Two large records11487 exceed fixed8192 arena; packed object8220B incl28 metadata, heavy+factory953=8103 with89 spare. Explicit admission/refusal, clear before replanning, stale/partial/corrupt/sample-source/patch/lock guards and old slot replacement cannot change snapshots. Exact independent PCM76976 frames b00cfdca. Native storage raw20KiB not four maximum-size records; separate profile static RAM/task stack/FIFO budgets cannot prove concurrent heap or deadline headroom.
- Root actual composed session-budget and source checks EXIT0; isolated full104 scenes and final ASan/UBSan passed. This is host-only feasibility evidence, not a native playback implementation or physical RAM/timing qualification.
- Checkpoint history through79 archived verbatim at docs/checkpoints/history-through-79.md, retained 80–87 below; byte-exact archive verification and source links checked. No firmware/hardware/deployment changes.

---

# LittleSeed — checkpoint 87/100

Host-only snap reliability matrix on actual read-only owner metadata and independent decoded PCM reference:19 synthetic source/plan cases×101 requested widths×2 exact osc grids=3838 queries;1515 found (1006 exact zero,26 edge),2323 valid none,912 owner/locked refusals,545 stale/dismissed/corrupt ACK checks. Grain first audible and Slice exact integer anchors, ±4 representable candidate ranking, strict512 threshold, off-grid/constant/silent/extreme/odd crop-loop and boundaries. Actual sampler initial output exact retained value, staged map/source/Studio/transport unchanged per request, 2048 resumed PCM per scenario identical control. No policy or target changes.
- Root composed full make test check-sources EXIT0 including actual snap and 6060 audition matrix, all trace/SMF/set/WAV/cue,104 library and dense PCM. Isolated normal + ASan/UBSan/float-cast-overflow same counts, no reproduced OOB/NaN bug. Additional root fresh composed LS86 SD+RTOS target exact footprint1,050,303/182,028 bin1,050,448 SHA02108b33f8323764626b8b62cad22ca6f41d9073b67538bab8ec83181caa5b53; separate stock974375/164404 bin974528 SHAeeb7f8be3596b98502cf59e144afbb059b8c44c684c065e62e03448f96658d3f, artifacts separate/stock restored. No physical or flash. Next independent stop/late-ACK UI ownership review and safe set feasibility.

---

# LittleSeed — checkpoint 86/100

Host-only set export-cues NEW.json from immutable admitted set, shared exact timeline derivation with set MIDI, versioned bounded8,192B/at most eight segments/<=60s. Exact half-open render frame ranges, duration, BPM/tempo_us, 960PPQN ticks and independently rounded milliseconds, generic source references/byte and PCM diagnostics checksums, no paths/notes/raw audio/private data. Same full isolated rehearsal hash before verified non-replace writer, silent set cues valid even if empty-note MIDI refuses. No physical clock alignment claims; local frame timebase/manual alignment. Corrected old docs only explicit WAV/MIDI/cue exports write files.
- Root composed actual34 take-shell and source checks EXIT0; isolated full104,8 MIDI+4USB and ASan/UBSan tests pass. Three exports same set234989 frames/10657ms/23040ticks PCM67452337; JSON1217B, MIDI671B, WAV470022B, exact per-segment PCM/source and independent WAV/SMF decode. Silent max60s/eight segments1323000 frames38400ticks JSON2946B PCM1175de25; no overwrite, stage conflict and child-only 64B short-write leaves final absent. Firmware unchanged, no target/physical/flash/protected audio. Next standalone native set feasibility, no speculative render allocation.

---

# LittleSeed — checkpoint 85/100

Native experimental SAMPLE POS explicit z near-zero snap, actual owner read-only cutpoint queries at exact representable integer anchor, candidates current width ±4, Slice anchor or Grain first audible head anchor+640 (not whole grain zero claim), true crossing and |after|<=512 only. Rank actual level then nearer width/lower tie. Refuse unavailable/unrepresentable/too loud/blocked/stale; matching source/revision/selection ACK updates only current local draft width, stage map/Tab/A/B/owner confirmation unchanged. Fixed length-one 24B snap ACK, no PCM buffer/render I/O or saved source mutation.
- Root composed actual snap matrix + queued owner/source checks EXIT0, exact representable Slice/Grain vectors, threshold/ties/0–100/locked/no-crossing/wrong-head/stale/corrupt ACK, resumed PCM and source parity. Isolated full104 exact/factory/dense and ASan/UBSan/float-cast-overflow pass.
- Actual SD+RTOS isolated gated target1,050,303/1,310,720, globals182,028, image1,050,448 SHA d22779875c837048e3dd4b112e0c87d85a9d86ef300863b640e3c1a31a42e630. Stock974375/164404 bin974528 SHA cd1b4e03d3ae957ed6af4da0e817e82d8de438e9cabe2da26036fd37ff6701da metadata-only variation, snap strings absent stock.
- Additional root fresh exact composed LS82 78aa4cc independent target links: BLE1,292,067/1,310,720 (18,653 free), globals172,460, bin1,292,208 SHA29ee9fddd192ee5116c428190a988a0a1be6ee1bcf6d27f1f2ce353a4d007457; USB1,056,251/199,572 bin1,056,400 SHAf54ae1507472f5d8408baa3f80c738c18a5cea376dfa459232639061592a1a16; stock974375/164404 bin974528 SHAdcd149fa7b3cfc5ef7eabbeeee33d626fd8f47cbf9fecda7f5119742c3e49c51. Separate artifact names, expected probe monitor/diagnostic strings and absent stock. No combined flags/partition/physical/flash or acoustic claim.

---

# LittleSeed — checkpoint 84/100

Host-only set export-midi NEW.mid from already-admitted immutable snapshots, shared SMF0/960 PPQN encoder, explicit non-replacing writer and actual native LocalNotes events after each generated sample. Previous notes genuinely release before next tempo meta/new segment attack, final actual Stop closes ledger; silent segment retains tempo/duration but entirely note-empty set refused. At most8 tempos/32768 messages/229485B, tempo actual loaded snapshot integer microseconds/quarter, each relative frame nearest tick independently, cumulative rounded segment edges (<=6.25ms conservative max). Reports frame/tick cue ranges, per-segment tempo/note counts and same PCM hashes as rehearsal/WAV. No realtime/FX/glide/sample PCM or guessed notes in MIDI, literal MDMA channel mapping, no physical/DAW proof.
- Root actual composed31 take-shell,8 native/BLE/SMF,4 USB CLI tests and source checks EXIT0; isolated full104/state and ASan/UBSan pass. Three-segment137/140/124 BPM yields140 actual messages/671B/23040 ticks PCM67452337; max60s80 messages447B38400 ticks PCM021953d8; independent native trace/order and repeated-boundary release verified, empty/mixed silent/short-write/no-replace controls pass. Fixed single SMF output byte-identical before/after shared encoder. No firmware/target/flash/physical/external protected audio. Next useful set workflow or validation.

---

# LittleSeed — checkpoint 83/100

Reproducible clean committed-tree host preflight: tools/consolidation-preflight.sh BASELINE_COMMIT CANDIDATE_COMMIT, requires ancestor; disposable local clones with push disabled, fresh reference benchmark/library and candidate native/source/benchmark, exact generated factory header/library bytes and all104 scene frame/PCM fingerprints, no stale active artifacts, no fetch, device or deployment.
- Actual root run EXIT0 with exact baseline original main71d942e and candidate78aa4cc (all current runtime source), reference library and full candidate test/check-sources passed, exact factory data/library and104 matching scenes in one comparison round. Median host CPU2.0676→1.9597s subject to scheduling, not physical performance. Final root dense sampler all six sections no late/overgoal, exact PCM. Target profile links and real Chrome/CI/physical still separate. No firmware/flash changes.

---

# LittleSeed — checkpoint 82/100

Pre-consolidation macro review of actual local host build graph found missing transitive dependencies: shared ble_midi.h for native engine/take-shell and take_browser.h for sample-anchor matrix. Compiler -MM and actual isolated make dry-run before fix wrongly skipped changed headers. Fixed Makefile prerequisites only; clean CI unaffected, prevents stale local evidence after edits.
- Root integrated make -n -W both headers now schedules rebuild, actual rebuilt take-shell28 CLI and exact6060-vector/12,410,880 PCM-frame anchor matrix plus source checks EXIT0. Independent audit stable release/download/hosted pin/license/screens/assets unchanged, no tracked new audio/MIDI/image/protected-song fetch; CI make check→make test includes host traces, SMF/USB, set and audition matrix. No target code or hardware. Next committed-tree offline preflight.

---

# LittleSeed — checkpoint 81/100

Host-only explicit set export NEW.wav writes previously admitted immutable set through same isolated rehearsal render sink and generalized existing non-replacing host WAV writer; max60s mono signed16/22050, bounded preallocation2,646,044 bytes, verify stage before hard-link publication, no automatic overwrite/live mix/source/NVS mutation or target code. Exact same segment/timing/hash report as rehearsal, no extra implicit media.
- Root composed actual28 take-shell (4 new set export),17 preview,104 library source/check tests pass. Isolated two independent synthetic mixes120BPM kick2s +80BPM bass3s produce110250 frames/220544B WAV, PCM242c06b7 exact concatenated independent renders. Snapshot overwrite/live state preserved, symlink/stage conflict and concurrent race exactly one winner, RLIMIT_FSIZE partial stage leaves final absent and retry preserves stage. Max60s1323000 frames/2646044B SHA-like PCM021953d8, rehearsal/export parity and ASan/UBSan pass. No firmware/target delta/physical/flash/protected external audio. Next optional bounded set MIDI/cue export.

---

# LittleSeed — checkpoint 80/100

Host-only exhaustive actual native stopped audition reliability target in normal make test; 30 synthetic real owner source scenarios (canonical fixed take validation/raw malformed short/odd/oversize reject, logical short/odd/boundary crops/loops, fades/normalization/silence/extreme PCM), all101 widths x Grain/Slice, independent bounded finite interpolation/reference and variable block sizes 1/63/127/255/256/257/511. Actual source/Studio/status/transport exact and2048 resumed PCM frames per scenario vs control, stale/cancel/source replacement guarded.
- Root composed actual matrix/source checks EXIT0: 6060 vectors/12,410,880 exact PCM frames/1,913,400 blocks/2088 silent vectors/peak8191 of32768. Isolated ASan/UBSan/float-cast-overflow pass, no OOB/NaN/overflow or reproduced issue. Test/docs only, no target/stock changes needed or physical speaker/SD claims. Next useful source-safe editing work and set export.

---

Earlier checkpoints (79 and below), preserved verbatim: [historical checkpoint log](docs/checkpoints/history-through-79.md).
