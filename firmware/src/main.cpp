#include <Arduino.h>
#include <M5Cardputer.h>
#include <freertos/queue.h>
#include <cstring>
#include "terminal.h"
#include "emulator.h"
#include "pitch.h"

namespace {

constexpr unsigned sampleRate = 22050;
constexpr unsigned blockSize = 256;
constexpr unsigned speakerChannel = 0;
constexpr unsigned columns = 37;

struct Command { char line[seed::lineCapacity]; };
struct ScreenState {
    seed::Status status;
    seed::Reply reply;
    unsigned revision;
    seed::MixerStatus mixer;
    seed::DroneStatus drone;
    seed::KeyStatus key;
};

seed::Terminal terminal(sampleRate);
seed::Hotkeys hotkeys;
QueueHandle_t commands;
QueueHandle_t screenStates;
M5Canvas canvas(&M5Cardputer.Display);
char line[seed::lineCapacity]{};
char previousLine[seed::lineCapacity]{};
unsigned length = 0;
unsigned cursor = 0;

void play(void*) {
    // M5Unified can retain two blocks per channel while its speaker task plays them.
    static int16_t buffers[3][blockSize];
    unsigned slot = 0;
    unsigned revision = 0;
    auto reply = seed::Reply::Empty;

    for (;;) {
        if (M5Cardputer.Speaker.isPlaying(speakerChannel) >= 2) {
            vTaskDelay(1);
            continue;
        }
        Command command;
        while (xQueueReceive(commands, &command, 0) == pdTRUE) {
            reply = terminal.submit(command.line);
            ++revision;
        }
        auto& block = buffers[slot];
        const bool waiting = terminal.droneWaiting();
        for (auto& value : block) value = static_cast<int16_t>(terminal.sample() * 32767);
        if (waiting && terminal.droneStatus().active) {
            reply = seed::Reply::DroneStarted;
            ++revision;
        }
        if (M5Cardputer.Speaker.playRaw(block, blockSize, sampleRate, false, 1, speakerChannel)) {
            slot = (slot + 1) % 3;
        } else {
            vTaskDelay(1);
        }
        ScreenState state{terminal.status(), reply, revision, terminal.mixerStatus(), terminal.droneStatus(), terminal.keyStatus()};
        xQueueOverwrite(screenStates, &state);
    }
}

bool queue(const char* text) {
    Command command{};
    std::strcpy(command.line, text);
    return xQueueSendToBack(commands, &command, 0) == pdTRUE;
}

void put(char character) {
    if (length + 1 == seed::lineCapacity) return;
    std::memmove(line + cursor + 1, line + cursor, length - cursor + 1);
    line[cursor++] = character;
    ++length;
}

void erase() {
    if (!cursor) return;
    std::memmove(line + cursor - 1, line + cursor, length - cursor + 1);
    --cursor;
    --length;
}

void draw(const ScreenState& state, bool busy, const char* padFeedback) {
    canvas.fillScreen(0x0861);
    canvas.setTextSize(1);
    canvas.setTextColor(0xbfed);
    canvas.setCursor(8, 8);
    canvas.print(state.drone.active ? "LITTLE SEED / DRONE" : "LITTLE SEED");
    canvas.setTextColor(0xdedb);
    canvas.setCursor(8, 27);
    const auto& status = state.status;
    if (state.drone.active) {
        canvas.printf("%u Hz   %s   %s", state.drone.root, seed::droneMoodName(state.drone.mood), seed::dronePhaseName(state.drone.phase));
    } else if (status.running) {
        canvas.printf("%u BPM   %02u.%u   PLAYING", status.bpm, status.bar, status.beat);
    } else {
        canvas.print("STOPPED");
    }
    canvas.setCursor(8, 41);
    if (state.drone.active) canvas.printf("SEED %u   %u VOICES", state.drone.seed, state.drone.voices);
    else if (status.ramping) canvas.printf("CUTOFF %u > %u", status.cutoff, status.target);
    else if (state.key.listening) {
        if (state.key.mode) canvas.printf("KEY %s %s", seed::pitchName(state.key.tonic), state.key.mode == seed::KeyMajor ? "major" : "minor");
        else if (state.key.note < 128) canvas.printf("NOTE %s%u   SCALE UNCLEAR", seed::pitchName(state.key.note % 12), state.key.note / 12 - 1);
        else canvas.print("LISTENING FOR KEY");
    }
    else if (status.running) {
        for (unsigned i = 0; i < seed::mixerChannels; ++i) {
            if (state.mixer.channels[i].instrument) {
                canvas.printf("%u:%c ", i + 1, *seed::instrumentName(state.mixer.channels[i].instrument));
            }
        }
    } else canvas.printf("CUTOFF %u", status.cutoff);
    if (status.queued) canvas.print("   [QUEUED]");
    canvas.drawFastHLine(8, 55, 224, 0x3a66);

    canvas.setTextColor(0xbfed);
    canvas.setCursor(8, 63);
    canvas.print(">");
    canvas.setTextColor(0xffff);
    const unsigned cursorRow = cursor / columns;
    const unsigned firstRow = cursorRow > 2 ? cursorRow - 2 : 0;
    const unsigned first = firstRow * columns;
    for (unsigned i = first; i < length && i < first + 3 * columns; ++i) {
        canvas.setCursor(20 + 6 * (i % columns), 63 + 11 * (i / columns - firstRow));
        canvas.write(line[i]);
    }
    canvas.drawFastHLine(20 + 6 * (cursor % columns), 72 + 11 * (cursorRow - firstRow), 5, 0xbfed);

    canvas.setTextColor(0xad75);
    canvas.setCursor(8, 104);
    if (busy) canvas.print("Audio queue busy. Try again.");
    else if (padFeedback) canvas.print(padFeedback);
    else if (state.reply == seed::Reply::Help) canvas.print("kit(808)  kick(techno,808)");
    else if (state.revision) canvas.print(seed::message(state.reply));
    else canvas.print("Type help() or kick(techno,130,sub)");
    canvas.setCursor(8, 118);
    canvas.print(state.reply == seed::Reply::Help ? "bass(303)  clap()  stop()" : "ENTER run   FN+; recall   G0 stop");
    canvas.pushSprite(0, 0);
}

} // namespace

void setup() {
    if (seed::connectEmulator()) seed::runEmulator(terminal);
    auto config = M5.config();
    config.internal_mic = false;
    M5Cardputer.begin(config, true);
    canvas.createSprite(240, 135);
    M5Cardputer.Speaker.setVolume(100);
    commands = xQueueCreate(8, sizeof(Command));
    screenStates = xQueueCreate(1, sizeof(ScreenState));
    if (!commands || !screenStates || !M5Cardputer.Speaker.begin() ||
        xTaskCreatePinnedToCore(play, "Audio", 6144, nullptr, 3, nullptr, 1) != pdPASS) {
        M5Cardputer.Display.println("Audio initialization failed");
        while (true) delay(1000);
    }
}

void loop() {
    static char previousWord[seed::lineCapacity]{};
    static bool previousEnter = false, previousBackspace = false;
    static bool previousUp = false, previousLeft = false, previousRight = false;
    static bool queueBusy = false;
    static bool padHeld = false;
    static const char* padFeedback = nullptr;
    static ScreenState screen{{130, 1, 1, 40, 40, false, false, false, 0}, seed::Reply::Empty, 0, {}, {}, {}};

    M5Cardputer.update();
    if (M5Cardputer.BtnA.wasPressed()) queueBusy = !queue("stop()");
    const auto& keys = M5Cardputer.Keyboard.keysState();
    if (M5Cardputer.Keyboard.isChange()) {
        unsigned modifiers = (keys.fn ? seed::Hotkeys::Function : 0) | (keys.ctrl ? seed::Hotkeys::Control : 0)
            | (keys.shift ? seed::Hotkeys::Shift : 0) | (keys.alt ? seed::Hotkeys::Alternate : 0)
            | (keys.opt ? seed::Hotkeys::Option : 0);
        char chord[2]{};
        unsigned keyCount = 0;
        for (const auto& position : M5Cardputer.Keyboard.keyList()) {
            const char raw = M5Cardputer.Keyboard.getKeyValue(position).value_first;
            if ((raw >= 'a' && raw <= 'z') || (raw >= '0' && raw <= '9')) {
                if (keyCount < 2) chord[keyCount] = raw;
                ++keyCount;
            }
        }
        const auto match = keyCount <= 2 ? hotkeys.match(modifiers, chord[0], chord[1]) : seed::Hotkeys::Match{nullptr, false};
        const bool triggerPad = match.command && !padHeld;
        if (triggerPad) {
            std::strcpy(line, match.command);
            length = cursor = std::strlen(line);
            padFeedback = "Hotkey loaded";
            padHeld = true;
        } else if (!padHeld) {
            for (char character : keys.word) {
                if (character >= 32 && character <= 126 && !std::strchr(previousWord, character)) put(character);
            }
        }
        if (!keyCount) padHeld = false;
        const unsigned count = keys.word.size();
        for (unsigned i = 0; i < count; ++i) previousWord[i] = keys.word[i];
        previousWord[count] = '\0';

        if (keys.backspace && !previousBackspace) erase();
        if (keys.up && !previousUp) {
            std::strcpy(line, previousLine);
            length = cursor = std::strlen(line);
        }
        if (keys.left && !previousLeft && cursor) --cursor;
        if (keys.right && !previousRight && cursor < length) ++cursor;
        if (((keys.enter && !previousEnter) || (triggerPad && match.execute)) && length) {
            padFeedback = hotkeys.configure(line);
            queueBusy = !padFeedback && !queue(line);
            if (!queueBusy) {
                std::strcpy(previousLine, line);
                length = cursor = 0;
                line[0] = '\0';
            }
        }
        previousEnter = keys.enter;
        previousBackspace = keys.backspace;
        previousUp = keys.up;
        previousLeft = keys.left;
        previousRight = keys.right;
    }

    xQueuePeek(screenStates, &screen, 0);
    static unsigned lastDraw = 0;
    if (millis() - lastDraw >= 33) {
        lastDraw = millis();
        draw(screen, queueBusy, padFeedback);
    }
    delay(2);
}
