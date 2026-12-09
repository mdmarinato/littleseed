CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
ENGINE = firmware/src/terminal.cpp firmware/src/drone.cpp firmware/src/key_analysis.cpp
CORE = $(ENGINE) firmware/src/terminal.h firmware/src/drone.h firmware/src/key_analysis.h firmware/src/pitch.h firmware/src/reference_notes.h firmware/src/numbered_patterns.h

.PHONY: test demo firmware
test: build/terminal-test
	./build/terminal-test

demo: build/render
	./build/render build/little-seed.wav 24 'tempo(140) && groove(house,variation=rolling,seed=42) && kit(808) && kick(groove) && clap(house) && closed_hat(house) && bass(groove,303,send=20) && sidechain(source=kick,targets=(bass),amount=68,send=100)'
	./build/render build/little-seed-drone.wav 24 'drone(seed=42,mood=cosmic,root=a2,voices=4,space=45,air=48,journey=1)'

build/terminal-test: tests/terminal.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/terminal.cpp $(ENGINE) $(LDFLAGS) -o $@

build/render: tools/render.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/render.cpp $(ENGINE) $(LDFLAGS) -o $@

firmware:
	./tools/build-arduino.sh
