CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
PYTHON ?= python3
export SEED_PYTHON ?= $(CURDIR)/build/wasm/bin/python
CHROMIUM_PATH ?= $(shell command -v google-chrome || command -v chromium || command -v chromium-browser)
ENGINE = firmware/src/terminal.cpp firmware/src/drone.cpp firmware/src/key_analysis.cpp
CORE = $(ENGINE) firmware/src/terminal.h firmware/src/drone.h firmware/src/key_analysis.h firmware/src/pitch.h firmware/src/reference_notes.h firmware/src/numbered_patterns.h

.PHONY: test demo firmware setup simulator check check-sources check-simulator
test: build/terminal-test
	./build/terminal-test

setup:
	$(PYTHON) -m venv build/wasm
	build/wasm/bin/python -m pip install 'ziglang==0.15.2'
	npm --prefix simulator ci

check-sources:
	$(PYTHON) .github/check-references.py
	$(PYTHON) tools/generate-references.py --check
	$(PYTHON) tools/generate-patterns.py --check

simulator:
	@command -v "$(SEED_PYTHON)" >/dev/null || { echo "Run make setup or set SEED_PYTHON to the Python executable with Zig 0.15.2."; exit 1; }
	npm --prefix simulator run build

check-simulator: simulator
	npm --prefix simulator test
	CHROMIUM_PATH="$(CHROMIUM_PATH)" npm --prefix simulator run test:browser

check: check-sources test demo check-simulator

demo: build/render
	./build/render build/littleseed.wav 24 'tempo 140; kick1 808 house2; kick2 sub house2; kick2 level 35; clap1 808 house2; closed_hat1 808 house2; bass1 303 house2; clip soft'
	./build/render build/littleseed-drone.wav 24 'drone1 additive cosmic1'

build/terminal-test: tests/terminal.cpp firmware/src/audio_stats.h $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/terminal.cpp $(ENGINE) $(LDFLAGS) -o $@

build/render: tools/render.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/render.cpp $(ENGINE) $(LDFLAGS) -o $@

firmware:
	./tools/build-arduino.sh
