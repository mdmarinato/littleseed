CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
CORE = firmware/src/terminal.cpp firmware/src/terminal.h

.PHONY: test demo firmware
test: build/terminal-test
	./build/terminal-test

demo: build/render
	./build/render build/little-seed.wav 21 'kick(techno,130,sub) && kick.cutoff(10-40,20s)'

build/terminal-test: tests/terminal.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/terminal.cpp firmware/src/terminal.cpp $(LDFLAGS) -o $@

build/render: tools/render.cpp $(CORE)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/render.cpp firmware/src/terminal.cpp $(LDFLAGS) -o $@

firmware:
	pio run --project-dir firmware --environment adv
	mkdir -p build
	cp firmware/.pio/build/adv/firmware.bin build/little-seed-cardputer-adv.bin
