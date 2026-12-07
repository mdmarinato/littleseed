#include <Arduino.h>
#include <M5Cardputer.h>
#include <freertos/queue.h>
#include <cstring>
#include "terminal.h"
#include "emulator.h"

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
};

QueueHandle_t commands;
QueueHandle_t screenStates;
M5Canvas canvas(&M5Cardputer.Display);
char line[seed::lineCapacity]{};
char previousLine[seed::lineCapacity]{};
unsigned length = 0;
unsigned cursor = 0;

void play(void*) {
    seed::Terminal terminal(sampleRate);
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
        for (auto& value : block) value = static_cast<int16_t>(terminal.sample() * 32767);
        if (M5Cardputer.Speaker.playRaw(block, blockSize, sampleRate, false, 1, speakerChannel)) {
            slot = (slot + 1) % 3;
        } else {
            vTaskDelay(1);
        }
        ScreenState state{terminal.status(), reply, revision};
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

void draw(const ScreenState& state, bool busy) {
    canvas.fillScreen(0x0861);
    canvas.setTextSize(1);
    canvas.setTextColor(0xbfed);
    canvas.setCursor(8, 8);
    canvas.print("LITTLE SEED");
    canvas.setTextColor(0xdedb);
    canvas.setCursor(8, 27);
    const auto& status = state.status;
    if (status.running) {
        canvas.printf("%u BPM   %02u.%u   KICK  SUB", status.bpm, status.bar, status.beat);
    } else {
        canvas.print("STOPPED");
    }
    canvas.setCursor(8, 41);
    if (status.ramping) canvas.printf("CUTOFF %u > %u", status.cutoff, status.target);
    else canvas.printf("CUTOFF %u", status.cutoff);
    if (status.queued) canvas.print("   [QUEUED]");
    canvas.drawFastHLine(8, 55, 224, 0x3a66);

    canvas.setTextColor(0xbfed);
    canvas.setCursor(8, 63);
    canvas.print(">");
    canvas.setTextColor(0xffff);
    for (unsigned i = 0; i < length; ++i) {
        canvas.setCursor(20 + 6 * (i % columns), 63 + 11 * (i / columns));
        canvas.write(line[i]);
    }
    canvas.drawFastHLine(20 + 6 * (cursor % columns), 72 + 11 * (cursor / columns), 5, 0xbfed);

    canvas.setTextColor(0xad75);
    canvas.setCursor(8, 104);
    if (busy) canvas.print("Audio queue busy. Try again.");
    else if (state.reply == seed::Reply::Help) canvas.print("kick(techno,130,sub)   stop()");
    else if (state.revision) canvas.print(seed::message(state.reply));
    else canvas.print("Type help() or kick(techno,130,sub)");
    canvas.setCursor(8, 118);
    canvas.print(state.reply == seed::Reply::Help ? "kick.cutoff(10-40,20s)   &&" : "ENTER run   FN+; recall   G0 stop");
    canvas.pushSprite(0, 0);
}

} // namespace

void setup() {
    if (seed::connectEmulator()) seed::runEmulator();
    auto config = M5.config();
    config.internal_mic = false;
    M5Cardputer.begin(config, true);
    canvas.createSprite(240, 135);
    M5Cardputer.Speaker.setVolume(100);
    commands = xQueueCreate(8, sizeof(Command));
    screenStates = xQueueCreate(1, sizeof(ScreenState));
    if (!commands || !screenStates || !M5Cardputer.Speaker.begin() ||
        xTaskCreatePinnedToCore(play, "Audio", 4096, nullptr, 3, nullptr, 1) != pdPASS) {
        M5Cardputer.Display.println("Audio initialization failed");
        while (true) delay(1000);
    }
}

void loop() {
    static char previousWord[seed::lineCapacity]{};
    static bool previousEnter = false, previousBackspace = false;
    static bool previousUp = false, previousLeft = false, previousRight = false;
    static bool queueBusy = false;
    static ScreenState screen{{130, 1, 1, 40, 40, false, false, false, 0}, seed::Reply::Empty, 0};

    M5Cardputer.update();
    if (M5Cardputer.BtnA.wasPressed()) queueBusy = !queue("stop()");
    const auto& keys = M5Cardputer.Keyboard.keysState();
    if (M5Cardputer.Keyboard.isChange()) {
        for (char character : keys.word) {
            if (character >= 32 && character <= 126 && !std::strchr(previousWord, character)) put(character);
        }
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
        if (keys.enter && !previousEnter && length) {
            queueBusy = !queue(line);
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
        draw(screen, queueBusy);
    }
    delay(2);
}
