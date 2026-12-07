#include "emulator.h"
#include "terminal.h"
#include "pitch.h"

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
                text[length_] = '\0';
                tooLong = overflow_;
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
    bool tooLong = false;

private:
    unsigned length_ = 0;
    bool overflow_ = false;
};

void screen(const Terminal& terminal, Reply reply) {
    const auto state = terminal.status();
    const auto drone = terminal.droneStatus();
    Serial0.print("ADVEMU LCD ");
    if (drone.active) {
        Serial0.printf("DRONE %u Hz  %s  %s", drone.root, droneMoodName(drone.mood), dronePhaseName(drone.phase));
        Serial0.printf("|SEED %u  %u VOICES|", drone.seed, drone.voices);
        Serial0.println(message(reply));
        return;
    }
    if (state.running) {
        Serial0.printf("%u BPM   %u.%u", state.bpm, state.bar, state.beat);
        const auto mixer = terminal.mixerStatus();
        for (unsigned i = 0; i < mixerChannels; ++i) {
            if (mixer.channels[i].instrument) Serial0.printf(" %u:%c", i + 1, *instrumentName(mixer.channels[i].instrument));
        }
    }
    else Serial0.print(">");
    const auto key = terminal.keyStatus();
    if (key.listening && !state.ramping) {
        if (key.mode) Serial0.printf("|KEY %s %s", pitchName(key.tonic), key.mode == KeyMajor ? "major" : "minor");
        else if (key.note < 128) Serial0.printf("|NOTE %s%u", pitchName(key.note % 12), key.note / 12 - 1);
        else Serial0.print("|LISTENING FOR KEY");
    } else if (state.ramping) Serial0.printf("|CUTOFF %u > %u", state.cutoff, state.target);
    else Serial0.print('|');
    if (state.queued) Serial0.print("   [QUEUED]");
    Serial0.print('|');
    Serial0.println(reply == Reply::SessionReady || reply == Reply::Stopped ? "" : message(reply));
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

void runEmulator(Terminal& terminal) {
    SerialLine line;
    StartupPrompt startup;
    Reply reply = Reply::Empty;
    uint32_t nextBlock = micros();
    unsigned blocks = 0;
    Serial0.printf("ADVEMU LCD > %s||\n", startCommand);
    for (;;) {
        if (line.read()) {
            if (!startup.ready()) {
                reply = line.tooLong ? Reply::StartRequired : startup.submit(line.text);
                if (startup.ready()) screen(terminal, reply);
                else Serial0.printf("ADVEMU LCD > %s||%s\n", startCommand, message(reply));
                continue;
            }
            const bool stopped = !terminal.status().running;
            reply = line.tooLong ? Reply::LineTooLong : terminal.submit(line.text);
            if (stopped) nextBlock = micros();
            screen(terminal, reply);
        }
        const uint32_t now = micros();
        if (terminal.status().running && static_cast<int32_t>(now - nextBlock) >= 0) {
            if (now - nextBlock > blockMicros * 4) nextBlock = now;
            const bool waiting = terminal.droneWaiting();
            audio(terminal);
            if (waiting && terminal.droneStatus().active) reply = Reply::DroneStarted;
            nextBlock += blockMicros;
            if (++blocks % 8 == 0 || !terminal.status().running) screen(terminal, reply);
        }
        delay(1);
    }
}

} // namespace seed
