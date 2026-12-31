#include "emulator.h"
#include "terminal.h"
#include "pitch.h"
#include "library.h"

#include <Arduino.h>
#ifdef SEED_USB_MIDI_PROBE
#include <USBCDC.h>
#include "usb_midi_device.h"
#else
#include <HWCDC.h>
#endif
#include <cstring>

namespace seed {
namespace {

constexpr unsigned sampleRate = 22050;
constexpr unsigned blockSize = emulatorBlockSize;
constexpr unsigned blockMicros = blockSize * 1000000 / sampleRate;
constexpr char pcmHeader[] = "ADVEMU PCM ";

class SerialLine {
public:
    bool read(Stream& port) {
        while (port.available()) {
            const int character = port.read();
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
    Serial0.print("ADVEMU LCD >|");
    if (state.running) {
        Serial0.printf("%u BPM   %u.%u", state.bpm, state.bar, state.beat);
        const auto mixer = terminal.mixerStatus();
        for (unsigned i = 0; i < mixerChannels; ++i) {
            if (mixer.channels[i].instrument) Serial0.printf(" %u:%c", i + 1, *instrumentName(mixer.channels[i].instrument));
        }
    }
    const auto key = terminal.keyStatus();
    if (state.queued) Serial0.print("   [QUEUED]");
    Serial0.print('|');
    if (drone.active && !state.stopped) {
        Serial0.printf("DRONE %u Hz  %s  %u VOICES\n", drone.root, droneMoodName(drone.mood), drone.voices);
    } else if (state.ramping) Serial0.printf("CUTOFF %u > %u\n", state.cutoff, state.target);
    else if (key.listening) {
        if (key.mode) Serial0.printf("KEY %s %s\n", pitchName(key.tonic), key.mode == KeyMajor ? "major" : "minor");
        else Serial0.println("LISTENING FOR KEY");
    } else Serial0.println(reply == Reply::SessionReady || reply == Reply::Stopped ? "" : message(reply));
}

SerialLine usbLine;
#ifdef SEED_USB_MIDI_PROBE
// Same physical PHY: replace hardware CDC with one native TinyUSB CDC
// interface in this opt-in build. Do not initialize HWCDC simultaneously.
USBCDC usbConsole;
#else
HWCDC usbConsole;
#endif

void audio(Print& port, const int16_t (&samples)[blockSize]) {
    constexpr char digits[] = "0123456789abcdef";
    constexpr unsigned headerSize = sizeof(pcmHeader) - 1;
    char text[headerSize + blockSize * 2 + 1];
    std::memcpy(text, pcmHeader, headerSize);
    for (unsigned i = 0; i < blockSize; ++i) {
        const auto byte = static_cast<unsigned>(128 + samples[i] * 127 / 32767);
        text[headerSize + i * 2] = digits[byte >> 4];
        text[headerSize + i * 2 + 1] = digits[byte & 15];
    }
    text[sizeof(text) - 1] = '\n';
    port.write(reinterpret_cast<const uint8_t*>(text), sizeof(text));
}

} // namespace

Emulator connectEmulator() {
    constexpr char ready[] = "ADVEMU READY 1";
    constexpr char start[] = "ADVEMU START 1";
    Serial0.begin(921600);
    Serial0.setRxFIFOFull(1);
#ifdef SEED_USB_MIDI_PROBE
    usbConsole.begin();
    usbConsole.enableReboot(false);
    usb_midi::beginDevice();
#else
    usbConsole.setTxBufferSize(2048);
    usbConsole.begin();
#endif
    usbConsole.setTxTimeoutMs(2);
    Serial0.println(ready);
    usbConsole.println(ready);
    const unsigned started = millis();
    SerialLine uartLine;
    while (millis() - started < 700) {
        if (usbLine.read(usbConsole) && !usbLine.tooLong && std::strcmp(usbLine.text, start) == 0) {
            Serial0.end();
            return Emulator::Cardputer;
        }
        if (uartLine.read(Serial0) && !uartLine.tooLong && std::strcmp(uartLine.text, start) == 0) {
            return Emulator::Uart;
        }
        delay(1);
    }
    Serial0.end();
    return Emulator::None;
}

const char* readEmulatorCommand(bool& tooLong) {
    if (!usbLine.read(usbConsole)) return nullptr;
    tooLong = usbLine.tooLong;
    return usbLine.text;
}

void writeEmulatorAudio(const int16_t (&samples)[emulatorBlockSize]) {
    audio(usbConsole, samples);
}

void writeHardwareReport(const char* text, unsigned length) {
    if (usbConsole && usbConsole.availableForWrite() >= static_cast<int>(length)) {
        usbConsole.write(text, length);
    }
}

void runEmulator(Terminal& terminal) {
    SerialLine line;
    Player player;
    StartupPrompt startup;
    Reply reply = Reply::Empty;
    uint32_t nextBlock = micros();
    unsigned blocks = 0;
    Serial0.printf("ADVEMU LCD > %s||\n", startCommand);
    for (;;) {
        if (line.read(Serial0)) {
            if (!startup.ready()) {
                reply = line.tooLong ? Reply::StartRequired : startup.submit(line.text);
                if (startup.ready()) screen(terminal, reply);
                else Serial0.printf("ADVEMU LCD > %s||%s\n", startCommand, message(reply));
                continue;
            }
            const bool stopped = !terminal.status().running;
            reply = line.tooLong ? Reply::LineTooLong : player.submit(terminal, line.text);
            if (reply == Reply::Grooves) {
                const auto recipes = terminal.grooveList();
                for (const auto& row : recipes.rows) Serial0.println(row);
            }
            if (stopped) nextBlock = micros();
            screen(terminal, reply);
        }
        const uint32_t now = micros();
        if (terminal.status().running && static_cast<int32_t>(now - nextBlock) >= 0) {
            if (now - nextBlock > blockMicros * 4) nextBlock = now;
            const bool waiting = terminal.droneWaiting();
            int16_t samples[blockSize];
            player.prepare(terminal);
            player.render(terminal, samples);
            audio(Serial0, samples);
            if (waiting && !terminal.droneWaiting()) reply = Reply::DroneStarted;
            nextBlock += blockMicros;
            if (++blocks % 8 == 0 || !terminal.status().running) screen(terminal, reply);
        }
        delay(1);
    }
}

} // namespace seed
