CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
ENGINE = firmware/src/terminal.cpp firmware/src/drone.cpp firmware/src/key_analysis.cpp
CORE = $(ENGINE) firmware/src/terminal.h firmware/src/drone.h firmware/src/key_analysis.h firmware/src/pitch.h firmware/src/reference_notes.h firmware/src/numbered_patterns.h

.PHONY: test demo firmware
test: build/terminal-test
	./build/terminal-test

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
