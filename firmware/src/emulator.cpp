#include "emulator.h"
#include "terminal.h"

#include <Arduino.h>
#include <cstring>

namespace seed {
namespace {

constexpr unsigned sampleRate = 22050;
constexpr unsigned blockSize = 256;
constexpr unsigned blockMicros = blockSize * 1000000 / sampleRate;

class SerialLine {
public:
    bool read() {
        while (Serial0.available()) {
            const int character = Serial0.read();
            if (character == '\r') continue;
            if (character == '\n') {
                text[overflow_ ? 0 : length_] = '\0';
                length_ = 0;
                overflow_ = false;
                return true;
            }
            if (length_ + 1 < sizeof(text)) {
                text[length_++] = static_cast<char>(character);
                text[length_] = '\0';
            } else {
                overflow_ = true;
            }
        }
        return false;
    }

    char text[lineCapacity]{};

private:
    unsigned length_ = 0;
    bool overflow_ = false;
};

void screen(const Terminal& terminal, Reply reply) {
    const auto state = terminal.status();
    Serial0.print("ADVEMU LCD ");
    if (state.running) Serial0.printf("%u BPM   %u.%u   KICK SUB", state.bpm, state.bar, state.beat);
    else Serial0.print("STOPPED");
    Serial0.printf("|CUTOFF %u", state.cutoff);
    if (state.ramping) Serial0.printf(" > %u", state.target);
    if (state.queued) Serial0.print("   [QUEUED]");
    Serial0.print('|');
    Serial0.println(message(reply));
}

void audio(Terminal& terminal) {
    constexpr char digits[] = "0123456789abcdef";
    char text[blockSize * 2];
    for (unsigned i = 0; i < blockSize; ++i) {
        const auto byte = static_cast<unsigned>(128 + terminal.sample() * 127);
        text[i * 2] = digits[byte >> 4];
        text[i * 2 + 1] = digits[byte & 15];
    }
    Serial0.print("ADVEMU PCM ");
    Serial0.write(reinterpret_cast<const uint8_t*>(text), sizeof(text));
    Serial0.print('\n');
}

} // namespace

bool connectEmulator() {
    Serial0.begin(921600);
    Serial0.setRxFIFOFull(1);
    Serial0.println("ADVEMU READY 1");
    const unsigned started = millis();
    SerialLine line;
    while (millis() - started < 700) {
        if (line.read() && std::strcmp(line.text, "ADVEMU START 1") == 0) return true;
        delay(1);
    }
    Serial0.end();
    return false;
}

void runEmulator() {
    Terminal terminal(sampleRate);
    SerialLine line;
    Reply reply = Reply::Empty;
    uint32_t nextBlock = micros();
    unsigned blocks = 0;
    screen(terminal, reply);
    for (;;) {
        if (line.read()) {
            const bool stopped = !terminal.status().running;
            reply = terminal.submit(line.text);
            if (stopped) nextBlock = micros();
            screen(terminal, reply);
        }
        const uint32_t now = micros();
        if (terminal.status().running && static_cast<int32_t>(now - nextBlock) >= 0) {
            if (now - nextBlock > blockMicros * 4) nextBlock = now;
            audio(terminal);
            nextBlock += blockMicros;
            if (++blocks % 8 == 0) screen(terminal, reply);
        }
        delay(1);
    }
}

} // namespace seed
