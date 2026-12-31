CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
PYTHON ?= python3
export SEED_PYTHON ?= $(CURDIR)/build/wasm/bin/python
CHROMIUM_PATH ?= $(shell command -v google-chrome || command -v chromium || command -v chromium-browser)
export npm_config_cache ?= $(CURDIR)/build/npm-cache
ENGINE = firmware/src/studio.cpp firmware/src/session.cpp firmware/src/terminal.cpp firmware/src/drone.cpp firmware/src/key_analysis.cpp
CORE = firmware/src/take_storage.h firmware/src/ble_midi.h firmware/src/command_help.h firmware/src/sound.h firmware/src/sampler.h firmware/src/studio.h firmware/src/session.h $(ENGINE) firmware/src/terminal.h firmware/src/drone.h firmware/src/key_analysis.h firmware/src/pitch.h firmware/src/reference_notes.h firmware/src/numbered_patterns.h

.PHONY: test demo firmware setup simulator check check-sources check-wasm check-simulator
test: build/usb-midi-owner-test build/usb-midi-test build/terminal-test build/library-test build/audio-test build/capture-wav build/render build/take-mailbox-test build/take-controller-test build/take-slots-test build/take-shell build/take-preview build/preview-stats-test build/take-chops build/native-fifo-test build/read-only-take-test build/queued-take-test build/sample-anchor-matrix-test build/sample-anchor-snap-test build/take-diag-test build/take-save-plan-test build/ble-midi-test build/midi-trace build/session-budget
	./build/ble-midi-test
	./build/usb-midi-test
	./build/usb-midi-owner-test
	$(PYTHON) tests/midi-trace.py
	$(PYTHON) tests/midi-trace-usb.py
	./build/terminal-test
	./build/library-test
	./build/session-budget
	./build/audio-test
	./build/take-mailbox-test
	./build/take-controller-test
	./build/take-slots-test
	./build/native-fifo-test
	./build/read-only-take-test
	./build/queued-take-test
	./build/sample-anchor-matrix-test
	./build/sample-anchor-snap-test
	./build/take-diag-test
	./build/take-save-plan-test
	./build/preview-stats-test
	$(PYTHON) tests/capture-wav.py
	$(PYTHON) tests/take-store.py
	$(PYTHON) tests/take-edit.py
	$(PYTHON) tests/render-take.py
	$(PYTHON) tests/take-shell.py
	$(PYTHON) tests/take-preview.py
	$(PYTHON) tests/take-chops.py
	$(PYTHON) tools/sampler-rehearsal.py --blocks 16 --rounds 2

setup:
	$(PYTHON) -m venv build/wasm
	build/wasm/bin/python -m pip install 'ziglang==0.15.2'
	npm --prefix simulator ci

check-sources:
	$(PYTHON) -B tests/package-release.py
	$(PYTHON) -B tests/firmware-provenance.py
	$(PYTHON) -B tests/qualify-profiles.py
	$(PYTHON) tests/adv-emu-cli.py
	$(PYTHON) .github/check-references.py
	$(PYTHON) tools/generate-references.py --check
	$(PYTHON) tools/generate-patterns.py --check

simulator:
	@command -v "$(SEED_PYTHON)" >/dev/null || { echo "Run make setup or set SEED_PYTHON to the Python executable with Zig 0.15.2."; exit 1; }
	npm --prefix simulator run build

check-wasm: simulator
	node simulator/demo.mjs
	npm --prefix simulator test

check-simulator: check-wasm
	@if [ -n "$(CHROMIUM_PATH)" ]; then "$(CHROMIUM_PATH)" --version || { echo "CHROMIUM_PATH must select a working browser; WASM tests alone do not qualify browser playback."; exit 1; }; fi
	CHROMIUM_PATH="$(CHROMIUM_PATH)" npm --prefix simulator run test:browser

check: check-sources test demo check-simulator
	node tests/library.mjs

demo: build/render
	./build/render build/littleseed.wav 24 'preset acid'
	./build/render build/littleseed-drone.wav 24 'drone1 additive cosmic1'

build/terminal-test: tests/terminal.cpp firmware/src/audio_stats.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/terminal.cpp $(ENGINE) $(LDFLAGS) -o $@

build/audio-test: tests/audio.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DSEED_TEST_TABLE tests/audio.cpp firmware/src/drone.cpp firmware/src/studio.cpp $(LDFLAGS) -o $@

build/render: tools/render.cpp tools/take-transfer.h tools/take-store.h firmware/src/take_mailbox.h firmware/src/take_controller.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/render.cpp $(ENGINE) $(LDFLAGS) -o $@

build/take-mailbox-test: tests/take-mailbox.cpp firmware/src/take_mailbox.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread -UNDEBUG tests/take-mailbox.cpp $(ENGINE) $(LDFLAGS) -o $@

build/take-controller-test: tests/take-controller.cpp firmware/src/take_controller.h firmware/src/take_mailbox.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread -UNDEBUG tests/take-controller.cpp $(ENGINE) $(LDFLAGS) -o $@

build/take-slots-test: tests/take-slots.cpp firmware/src/take_slots.h firmware/src/take_controller.h firmware/src/take_mailbox.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tests/take-slots.cpp $(ENGINE) $(LDFLAGS) -o $@

build/take-diag-test: tests/take-diag.cpp firmware/src/take_diag.h firmware/src/queued_take.h firmware/src/native_fifo.h firmware/src/take_storage.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tests/take-diag.cpp $(ENGINE) $(LDFLAGS) -o $@

build/queued-take-test: tests/queued-take.cpp firmware/src/sample_anchor_audition.h firmware/src/sample_route_view.h firmware/src/native_take_feedback.h firmware/src/ram_cut_selection.h firmware/src/live_take_view.h firmware/src/take_diag.h firmware/src/queued_take.h firmware/src/take_browser.h firmware/src/native_fifo.h firmware/src/take_storage.h firmware/src/library.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild -pthread -UNDEBUG tests/queued-take.cpp $(ENGINE) $(LDFLAGS) -o $@

build/sample-anchor-matrix-test: tests/sample-anchor-matrix.cpp firmware/src/sample_anchor_audition.h firmware/src/sample_route_view.h firmware/src/queued_take.h firmware/src/take_browser.h firmware/src/native_fifo.h firmware/src/library.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild -UNDEBUG tests/sample-anchor-matrix.cpp $(ENGINE) $(LDFLAGS) -o $@

build/sample-anchor-snap-test: tests/sample-anchor-snap.cpp firmware/src/sample_anchor_snap.h firmware/src/sample_anchor_audition.h firmware/src/live_take_view.h firmware/src/sample_route_view.h firmware/src/native_fifo.h firmware/src/library.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild -UNDEBUG tests/sample-anchor-snap.cpp $(ENGINE) $(LDFLAGS) -o $@

build/read-only-take-test: tests/read-only-take.cpp firmware/src/read_only_take.h firmware/src/take_browser.h firmware/src/queued_take.h firmware/src/native_fifo.h firmware/src/take_slots.h firmware/src/take_controller.h firmware/src/take_mailbox.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tests/read-only-take.cpp $(ENGINE) $(LDFLAGS) -o $@

build/native-fifo-test: tests/native-fifo.cpp firmware/src/native_fifo.h firmware/src/take_slots.h firmware/src/take_controller.h firmware/src/take_mailbox.h firmware/src/library.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild -pthread -UNDEBUG tests/native-fifo.cpp $(ENGINE) $(LDFLAGS) -o $@

build/take-shell: tools/take-shell.cpp tools/mix-file.h tools/host-file.h tools/set-recipe.h tools/sha256.h tools/set-rehearsal.h tools/set-midi.h tools/set-cues.h tools/set-timing.h tools/smf.h tools/take-audition.h firmware/src/native_fifo.h tools/take-inspect.h tools/take-transfer.h tools/take-store.h firmware/src/take_slots.h firmware/src/take_controller.h firmware/src/take_mailbox.h firmware/src/library.h firmware/src/audio_stats.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild tools/take-shell.cpp $(ENGINE) $(LDFLAGS) -o $@

build/preview-stats-test: tests/preview-stats.cpp tools/preview-stats.h tools/take-inspect.h firmware/src/sampler.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tests/preview-stats.cpp $(LDFLAGS) -o $@

build/take-chops: tools/take-chops.cpp tools/take-audition.h firmware/src/library.h build/factory_data.h tools/chop-map.h tools/take-transfer.h tools/take-store.h tools/take-inspect.h firmware/src/take_mailbox.h firmware/src/take_controller.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild tools/take-chops.cpp $(ENGINE) $(LDFLAGS) -o $@

build/take-preview: tools/take-preview.cpp firmware/src/sample_route_view.h firmware/src/queued_take.h firmware/src/take_browser.h firmware/src/native_fifo.h tools/take-audition.h tools/preview-stats.h tools/take-inspect.h tools/take-edits.h tools/take-transfer.h tools/take-store.h firmware/src/take_mailbox.h firmware/src/take_controller.h firmware/src/library.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild tools/take-preview.cpp $(ENGINE) $(LDFLAGS) -o $@

build/capture-wav: tools/capture-wav.cpp tools/take-edits.h tools/take-inspect.h tools/wav-import.h tools/take-store.h tools/take-transfer.h firmware/src/take_mailbox.h firmware/src/take_controller.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/capture-wav.cpp $(ENGINE) $(LDFLAGS) -o $@

firmware:
	./tools/build-arduino.sh

build/factory: tools/factory.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/factory.cpp $(ENGINE) $(LDFLAGS) -o $@

build/factory_data.h: build/factory
	./build/factory $@.tmp
	mv $@.tmp $@

build/library-test: Makefile tests/library.cpp tools/sha256.h tools/set-rehearsal.h tools/smf.h firmware/src/native_fifo.h firmware/src/mixer_rows.h firmware/src/library.h firmware/src/visuals.h firmware/src/splash.h firmware/src/console_guide.h build/factory_data.h $(CORE)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DSEED_TEST_TABLE -Ibuild tests/library.cpp $(ENGINE) $(LDFLAGS) -o $@

.PHONY: soak
soak: build/soak
	./build/soak

build/soak: tests/soak.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tests/soak.cpp $(ENGINE) $(LDFLAGS) -o $@

.PHONY: benchmark
benchmark: build/benchmark
	./build/benchmark

build/benchmark: Makefile tools/benchmark.cpp firmware/src/library.h build/factory_data.h $(CORE)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DSEED_TEST_TABLE -Ibuild tools/benchmark.cpp $(ENGINE) $(LDFLAGS) -o $@


.PHONY: benchmark-live
benchmark-live: build/benchmark-live
	./build/benchmark-live

build/benchmark-live: tools/benchmark-live-command.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tools/benchmark-live-command.cpp $(ENGINE) $(LDFLAGS) -o $@

.PHONY: sampler-rehearsal
sampler-rehearsal: build/take-shell
	$(PYTHON) tools/sampler-rehearsal.py

build/take-save-plan-test: tests/take-save-plan.cpp firmware/src/take_save_plan.h firmware/src/read_only_take.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tests/take-save-plan.cpp $(ENGINE) $(LDFLAGS) -o $@

# Host BLE-MIDI codec, scoped key ownership and exact real Player render clock.
build/ble-midi-test: tests/ble-midi.cpp firmware/src/ble_midi.h firmware/src/library.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild -UNDEBUG tests/ble-midi.cpp $(ENGINE) $(LDFLAGS) -o $@

.PHONY: usb-midi-test
usb-midi-test: build/usb-midi-test build/usb-midi-owner-test
	./build/usb-midi-test
	./build/usb-midi-owner-test

build/usb-midi-test: tests/usb-midi.cpp firmware/src/usb_midi_transport.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG tests/usb-midi.cpp $(LDFLAGS) -o $@

build/usb-midi-owner-test: tests/usb-midi-owner.cpp tests/usb-midi-fake/freertos/queue.h tests/usb-midi-fake/freertos/FreeRTOS.h firmware/src/usb_midi_owner.h firmware/src/usb_midi_controller.h firmware/src/usb_midi_sent.h firmware/src/usb_midi_transport.h firmware/src/ble_midi.h firmware/src/library.h build/factory_data.h $(CORE)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DSEED_USB_MIDI_PROBE -Itests/usb-midi-fake -Ibuild -UNDEBUG tests/usb-midi-owner.cpp $(ENGINE) $(LDFLAGS) -o $@

# Host-only explicitly bounded MIDI fixture trace (no audio or radio output).
build/midi-trace: tools/midi-trace.cpp tools/smf.h firmware/src/usb_midi_transport.h firmware/src/ble_midi.h firmware/src/library.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild tools/midi-trace.cpp $(ENGINE) $(LDFLAGS) -o $@

build/session-budget: tools/session-budget.cpp tools/set-rehearsal.h firmware/src/library.h firmware/src/session.h firmware/src/native_fifo.h build/factory_data.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Ibuild tools/session-budget.cpp $(ENGINE) $(LDFLAGS) -o $@
