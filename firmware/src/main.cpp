#include <Arduino.h>
#include <Preferences.h>
#include "session.h"
#include <M5Cardputer.h>
#include <utility/Keyboard/KeyboardReader/TCA8418.h>
#include <freertos/queue.h>
#include <esp_heap_caps.h>
#include <cstdio>
#include <cstring>
#include "audio_stats.h"
#include "terminal.h"
#include "emulator.h"
#include "pitch.h"
#include "native_panel.h"
#include "command_help.h"
#include "visuals.h"

// The UART runner parses full command batches on the Arduino loop task.
SET_LOOP_TASK_STACK_SIZE(16384);

namespace {

constexpr unsigned sampleRate = 22050;
constexpr unsigned blockSize = seed::emulatorBlockSize;
constexpr unsigned blockMicros = blockSize * 1000000 / sampleRate;
constexpr unsigned serviceGoalMicros = blockSize * 750000 / sampleRate;
constexpr unsigned speakerChannel = 0;
constexpr unsigned columns = 36;
constexpr unsigned promptY = 8;
constexpr unsigned inputX = 20;

enum class Transfer { None, Save, Load };
struct Command { char line[seed::lineCapacity]; Transfer transfer; };
seed::Session sessionSlot;
QueueHandle_t slotResults;
Transfer pending = Transfer::None;
char slotName[] = "mix1";
struct ScreenState {
    seed::Status status;
    seed::Reply reply;
    unsigned revision;
    seed::MixerStatus mixer;
    seed::DroneStatus drone;
    seed::KeyStatus key;
    seed::GrooveList grooves{};
    seed::VisualState visual{};
};

seed::Terminal terminal(sampleRate);
seed::StartupPrompt startup;
seed::Visuals visuals;
seed::Hotkeys hotkeys;
QueueHandle_t commands;
QueueHandle_t screenStates;
QueueHandle_t audioReports;
M5Canvas canvas(&M5Cardputer.Display);
seed::NativePanel nativePanel;
bool emulated = false;
char line[seed::lineCapacity] = "littleseed start";
constexpr unsigned historySize = 8;
char history[historySize][seed::lineCapacity]{};
char draft[seed::lineCapacity]{};
unsigned historyNext = 0, historyCount = 0, historyOffset = 0;
unsigned length = sizeof(seed::startCommand) - 1;
unsigned cursor = length;

void setLine(const char* text) {
    std::strcpy(line, text);
    length = cursor = std::strlen(line);
}

void recall(bool older) {
    if (!startup.ready()) {
        setLine(seed::startCommand);
        return;
    }
    if (older) {
        if (historyOffset == historyCount) return;
        if (!historyOffset) std::strcpy(draft, line);
        ++historyOffset;
    } else if (historyOffset) --historyOffset;
    else return;
    setLine(historyOffset ? history[(historyNext + historySize - historyOffset) % historySize] : draft);
}

void play(void*) {
    // M5Unified can retain two blocks per channel while its speaker task plays them.
    static int16_t buffers[3][blockSize];
    unsigned slot = 0;
    unsigned revision = 0;
    auto reply = seed::Reply::Empty;
    uint32_t nextBlock = micros();
    seed::Player player;
    seed::GrooveList recipes;
    seed::AudioStats stats;

    for (;;) {
        const auto depthBefore = emulated ? 0u : M5Cardputer.Speaker.isPlaying(speakerChannel);
        stats.observeDepth(depthBefore);
        if (depthBefore >= 2) {
            vTaskDelay(1);
            continue;
        }
        const uint32_t serviceStart = micros();
        Command command;
        while (xQueueReceive(commands, &command, 0) == pdTRUE) {
            if (command.transfer != Transfer::None) {
                const bool success = command.transfer == Transfer::Save ? sessionSlot.save(terminal) : sessionSlot.load(terminal);
                if (success && command.transfer == Transfer::Load) player.clear();
                xQueueOverwrite(slotResults, &success);
                reply = seed::Reply::Empty;
                ++revision;
                continue;
            }
            reply = player.submit(terminal,command.line);
            if (reply == seed::Reply::Grooves) recipes = terminal.grooveList();
            ++revision;
        }
        if (emulated && !terminal.status().running) {
            ScreenState state{terminal.status(), reply, revision, terminal.mixerStatus(), terminal.droneStatus(), terminal.keyStatus(), recipes};
            state.visual.update(terminal,player);
            xQueueOverwrite(screenStates, &state);
            nextBlock = micros();
            vTaskDelay(1);
            continue;
        }
        if (emulated) {
            const uint32_t now = micros();
            if (static_cast<int32_t>(now - nextBlock) < 0) {
                vTaskDelay(1);
                continue;
            }
            if (now - nextBlock > blockMicros * 4) nextBlock = now;
            nextBlock += blockMicros;
        }
        auto& block = buffers[slot];
        const bool waiting = terminal.droneWaiting();
        player.render(terminal,block);
        if (waiting && !terminal.droneWaiting()) {
            reply = seed::Reply::DroneStarted;
            ++revision;
        }
        unsigned depthAfter = 0;
        bool accepted = true;
        if (emulated) {
            seed::writeEmulatorAudio(block);
        } else {
            depthAfter = M5Cardputer.Speaker.isPlaying(speakerChannel);
            accepted = M5Cardputer.Speaker.playRaw(block, blockSize, sampleRate, false, 1, speakerChannel);
            if (accepted) slot = (slot + 1) % 3;
        }
        ScreenState state{terminal.status(), reply, revision, terminal.mixerStatus(), terminal.droneStatus(), terminal.keyStatus(), recipes};
        state.visual.update(terminal,player);
        xQueueOverwrite(screenStates, &state);
        if (emulated) {
            // A slow QEMU host can miss every PCM deadline. Let the lower-priority
            // keyboard and LCD loop run even when there is no time left to wait.
            vTaskDelay(1);
        } else {
            const bool stopped = stats.playing && !state.status.running;
            const unsigned previousUnderruns = stats.queueUnderruns;
            stats.record(state.status.running, depthBefore, depthAfter, accepted, micros() - serviceStart);
            if (stopped || (stats.playing && (stats.blocks % 32 == 1 || stats.queueUnderruns != previousUnderruns))) {
                xQueueOverwrite(audioReports, &stats);
            }
            if (!accepted) vTaskDelay(1);
        }
    }
}

void reportAudio() {
    static unsigned lastReport = 0, lastBlocks = 0;
    const unsigned now = millis();
    if (now - lastReport < 5000) return;
    lastReport = now;
    seed::AudioStats stats;
    if (xQueuePeek(audioReports, &stats, 0) != pdTRUE || stats.blocks == lastBlocks) return;
    lastBlocks = stats.blocks;
    char text[200];
    const auto heap = static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    const int length = std::snprintf(text, sizeof(text),
        "littleseed audio blocks=%u mean_us=%u max_us=%u goal_us=%u block_us=%u primed=%u queue_underruns=%u rejected=%u min_internal_heap_bytes=%u\n",
        stats.blocks, static_cast<unsigned>(stats.serviceTotal / stats.blocks), stats.serviceMax, serviceGoalMicros,
        blockMicros, static_cast<unsigned>(stats.everPrimed), stats.queueUnderruns, stats.rejectedBlocks, heap);
    if (length > 0 && static_cast<unsigned>(length) < sizeof(text)) seed::writeHardwareReport(text, length);
}

bool queue(const char* text, Transfer transfer = Transfer::None) {
    Command command{};
    command.transfer = transfer;
    std::strcpy(command.line, text);
    return xQueueSendToBack(commands, &command, 0) == pdTRUE;
}

// Flash operations run on the UI task. The two queues pass ownership of
// the shared slot buffer to the renderer and back without copying it.
const char* requestSlot(const char* text) {
    if (pending != Transfer::None) return "Slot busy";
    const bool save = std::strncmp(text, "save ", 5) == 0;
    if (std::strlen(text) != 6 || text[5] < '1' || text[5] > '4') return "Use save 1-4 or load 1-4";
    slotName[3] = text[5];
    if (save) sessionSlot.packKeys(hotkeys);
    else {
        Preferences bank;
        if (!bank.begin("littleseed", true)) return "Slot empty or unavailable";
        const auto length = bank.getBytesLength(slotName);
        sessionSlot.size = length <= sizeof sessionSlot.bytes && length ? bank.getBytes(slotName, sessionSlot.bytes, length) : 0;
        bank.end();
        if (!sessionSlot.size || sessionSlot.size != length) return "Slot empty or unavailable";
    }
    const Transfer op = save ? Transfer::Save : Transfer::Load;
    if (!queue("", op)) return "Audio queue busy";
    pending = op;
    return save ? "Saving..." : "Loading...";
}

const char* finishSlot(bool success) {
    const bool save = pending == Transfer::Save;
    pending = Transfer::None;
    if (!success) return save ? "Wait for queued changes" : "Invalid session";
    if (!save) return sessionSlot.restoreKeys(hotkeys) ? "Loaded. Type play" : "Invalid bindings";
    Preferences bank;
    if (!bank.begin("littleseed", false)) return "Storage unavailable";
    const auto count = bank.putBytes(slotName, sessionSlot.bytes, sessionSlot.size);
    bank.end();
    return count == sessionSlot.size ? "Session saved" : "Save failed. Check NVS space";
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

void draw(const ScreenState& state, bool busy, const char* padFeedback, unsigned helpPage) {
    canvas.fillScreen(0x0861);
    canvas.setTextSize(1);
    auto* display = emulated ? static_cast<lgfx::LGFX_Device*>(&nativePanel) : &M5Cardputer.Display;
    if (visuals.page != seed::Visuals::Console) {
        visuals.draw(canvas,state.visual,state.status,state.mixer,millis());
        if (busy) { canvas.setCursor(8,124); canvas.print("Queue busy"); }
        canvas.pushSprite(display,0,0);
        return;
    }
    canvas.setTextColor(0xbfed);
    canvas.setCursor(8, promptY);
    canvas.print(">");
    canvas.setTextColor(0xffff);
    const unsigned cursorRow = cursor / columns;
    const unsigned firstRow = cursorRow > 2 ? cursorRow - 2 : 0;
    const unsigned first = firstRow * columns;
    for (unsigned i = first; i < length && i < first + 3 * columns; ++i) {
        canvas.setCursor(inputX + 6 * (i % columns), promptY + 11 * (i / columns - firstRow));
        canvas.write(line[i]);
    }
    canvas.drawFastHLine(inputX + 6 * (cursor % columns), promptY + 9 + 11 * (cursorRow - firstRow), 5, 0xbfed);

    canvas.setTextColor(0xad75);
    canvas.setCursor(8, promptY + 38);
    if (busy) canvas.print("Audio queue busy. Try again.");
    else if (padFeedback && !hotkeys.isListing(padFeedback)) canvas.print(padFeedback);
    else if (state.revision && state.reply != seed::Reply::Stopped) canvas.print(seed::message(state.reply));
    canvas.setCursor(8, 59);
    if (state.visual.capture) canvas.print("Recording post-mix...");
    else if (state.visual.take) canvas.print("Sampler: captured mix");
    else if (state.visual.current != seed::noScene) {
        canvas.printf("%s %c",seed::scenes[state.visual.current].title,'A'+state.visual.current%2);
    } else if (startup.ready() && !state.status.running) canvas.print("Enter: library   orbit   timeline");
    canvas.setCursor(8, 72);
    canvas.setTextColor(0xdedb);
    if (state.reply == seed::Reply::Help && !hotkeys.isListing(padFeedback)) {
        const auto& page = seed::commandHelp[helpPage];
        canvas.printf("%u/%u  %s", helpPage + 1, seed::helpPageCount, page.title);
        for (unsigned i = 0; i < 4; ++i) {
            canvas.setCursor(8, 84 + i * 10);
            canvas.print(page.entries[i].example);
        }
        canvas.setCursor(8, 125);
        canvas.setTextColor(0xad75);
        canvas.print("Fn+; / Fn+.  Browse help");
    } else if (state.reply == seed::Reply::Tracks && !hotkeys.isListing(padFeedback)) {
        canvas.print("Tracks  Fn+; / Fn+.");
        for (unsigned i = 0; i < 4; ++i) {
            const auto& channel = state.mixer.channels[(helpPage % 2) * 4 + i];
            if (!channel.instrument) continue;
            canvas.setCursor(8, 84 + i * 11);
            canvas.printf("%s", seed::instrumentName(channel.instrument));
            if (channel.trackId) canvas.printf("%u", channel.trackId);
            canvas.printf(" %s %s %u%%", seed::soundName(channel.sound), seed::patternName(channel.pattern), channel.level);
            if (channel.trackId) {
                canvas.setCursor(191, 84 + i * 11);
                canvas.print(channel.transport == 1 ? "Paused" : channel.transport == 2 ? "Stopped" :
                             channel.performanceTarget ? "Playing" : "Muted");
            }
        }
    } else if (state.reply == seed::Reply::Grooves && !hotkeys.isListing(padFeedback)) {
        canvas.print("Groove recipes");
        for (unsigned row = 0; row < seed::grooveCount; ++row) {
            canvas.setCursor(8, 84 + row * 11);
            canvas.print(state.grooves.rows[row]);
        }
    } else if (hotkeys.isListing(padFeedback)) {
        canvas.print("Hotkeys  Fn+; / Fn+.");
        const char* row = padFeedback;
        for (unsigned i = 0; i < helpPage * 4 && *row; ++i) {
            while (*row && *row++ != '\n') {}
        }
        for (unsigned i = 0; i < 4 && *row; ++i) {
            canvas.setCursor(8, 84 + 11 * i);
            for (unsigned column = 0; *row && *row != '\n'; ++column, ++row) {
                if (column < 37) canvas.write(*row);
            }
            if (*row == '\n') ++row;
        }
    } else {
        const auto& status = state.status;
        if (startup.ready()) {
            canvas.printf("%u BPM  Vol %u%%  %s", status.bpm, state.mixer.masterLevel,
                          status.softClip ? "Soft" : "Hard");
            if (status.chord) canvas.printf("  %s%s %u/%u", seed::pitchName((status.chord - 1) % 12),
                                            status.chord > 12 ? "m" : "", status.chordIndex + 1, status.chordCount);
        } else {
            canvas.print("Enter to start");
            canvas.setCursor(8, 87);
            canvas.print("Then Enter again for the library");
        }
        unsigned row = 0;
        if (status.running || status.paused) {
            for (const auto& channel : state.mixer.channels) {
                if (!channel.instrument) continue;
                canvas.setCursor(8 + (row % 2) * 116, 86 + (row / 2) * 10);
                canvas.print(seed::instrumentName(channel.instrument));
                if (channel.trackId) canvas.printf("%u", channel.trackId);
                canvas.print(channel.transport == 1 ? " Paused" : channel.transport == 2 ? " Stopped" :
                             channel.performanceTarget ? "" : " Muted");
                ++row;
            }
            const auto drawDrone = [&](const char* name, unsigned transport) {
                canvas.setCursor(8 + (row % 2) * 116, 86 + (row / 2) * 10);
                canvas.printf("%s %s", name, transport == 2 ? "Paused" : transport == 3 ? "Stopped" :
                              transport == 4 ? "Muted" : "Playing");
                ++row;
            };
            if (state.drone.active || status.droneTrack) {
                drawDrone(status.droneTrack ? "drone1" : "Drone", status.droneTransport == 1 ? 2u :
                          status.droneTransport == 2 ? 3u : status.droneMuted ? 4u : 1u);
            }
            if (status.extraDroneState) drawDrone("drone2", status.extraDroneState);
        }
        if (row < 10) {
            canvas.setCursor(row == 9 ? 120 : 8, 126);
            if (status.paused) canvas.print("Paused");
            else if (status.running) canvas.printf("Bar %u Beat %u", status.bar, status.beat);
        }
    }
    canvas.pushSprite(display, 0, 0);
}

void submitLine(const char* text, bool& busy, const char*& feedback) {
    if (!startup.ready()) {
        const auto reply = startup.submit(text);
        feedback = startup.ready() ? nullptr : seed::message(reply);
        setLine(startup.ready() ? "" : seed::startCommand);
        return;
    }
    if (visuals.open(text)) {
        feedback = nullptr;
        busy = false;
        setLine("");
        return;
    }
    if (!std::strncmp(text, "save ", 5) || !std::strncmp(text, "load ", 5)) {
        feedback = requestSlot(text);
    } else feedback = hotkeys.configure(text);
    busy = !feedback && !queue(text);
    if (busy) return;
    if (!historyCount || std::strcmp(text, history[(historyNext + historySize - 1) % historySize]) != 0) {
        std::strcpy(history[historyNext], text);
        historyNext = (historyNext + 1) % historySize;
        if (historyCount < historySize) ++historyCount;
    }
    historyOffset = 0;
    setLine("");
}

} // namespace

void setup() {
    const auto emulator = seed::connectEmulator();
    if (emulator == seed::Emulator::Uart) seed::runEmulator(terminal);
    emulated = emulator == seed::Emulator::Cardputer;
    if (emulated) {
        if (!nativePanel.begin()) {
            while (true) delay(1000);
        }
        m5::In_I2C.begin(I2C_NUM_0, 8, 9);
        M5Cardputer.Keyboard.begin(std::make_unique<TCA8418KeyboardReader>());
        pinMode(0, INPUT_PULLUP);
    } else {
        auto config = M5.config();
        config.internal_mic = false;
        M5Cardputer.begin(config, true);
        M5Cardputer.Speaker.setVolume(100);
    }
    canvas.setPsram(!emulated);
    canvas.createSprite(240, 135);
    commands = xQueueCreate(8, sizeof(Command));
    slotResults = xQueueCreate(1, sizeof(bool));
    screenStates = xQueueCreate(1, sizeof(ScreenState));
    if (!emulated) audioReports = xQueueCreate(1, sizeof(seed::AudioStats));
    if (!slotResults || !commands || !screenStates || (!emulated && (!audioReports || !M5Cardputer.Speaker.begin())) ||
        xTaskCreatePinnedToCore(play, "Audio", 16384, nullptr, 3, nullptr, 1) != pdPASS) {
        if (emulated) nativePanel.println("Audio initialization failed");
        else M5Cardputer.Display.println("Audio initialization failed");
        while (true) delay(1000);
    }
}

void loop() {
    static char previousWord[seed::lineCapacity]{};
    static bool previousEnter = false, previousBackspace = false, previousTab = false;
    static bool previousUp = false, previousDown = false, previousLeft = false, previousRight = false;
    static bool queueBusy = false;
    static bool padHeld = false;
    static bool redraw = true, displayedLive = false;
    static unsigned helpPage = 0, feedbackSince = 0;
    static const char* padFeedback = nullptr;
    static ScreenState screen{{130, 1, 1, 40, 40, false, false, false, 0}, seed::Reply::Empty, 0, {}, {}, {}};

    bool result;
    if (xQueueReceive(slotResults, &result, 0) == pdTRUE) {
        padFeedback = finishSlot(result);
        feedbackSince = millis();
        redraw = true;
    }
    bool stopPressed = false;
    if (emulated) {
        auto& keyboard = M5Cardputer.Keyboard;
        keyboard.updateKeyList();
        keyboard.updateKeysState();
        static bool g0Held = false;
        const bool pressed = digitalRead(0) == LOW;
        stopPressed = pressed && !g0Held;
        g0Held = pressed;
        bool tooLong;
        if (const char* command = seed::readEmulatorCommand(tooLong)) {
            if (tooLong) padFeedback = seed::message(startup.ready() ? seed::Reply::LineTooLong : seed::Reply::StartRequired);
            else if (*command) { submitLine(command, queueBusy, padFeedback); feedbackSince = millis(); }
            redraw = true;
        }
    } else {
        M5Cardputer.update();
        stopPressed = M5Cardputer.BtnA.wasPressed();
    }
    if (stopPressed && startup.ready()) {
        queueBusy = !queue("stop");
        redraw = true;
    }
    const auto& keys = M5Cardputer.Keyboard.keysState();
    if (M5Cardputer.Keyboard.isChange()) {
        redraw = true;
        unsigned modifiers = (keys.fn ? seed::Hotkeys::Function : 0) | (keys.ctrl ? seed::Hotkeys::Control : 0)
            | (keys.shift ? seed::Hotkeys::Shift : 0) | (keys.alt ? seed::Hotkeys::Alternate : 0)
            | (keys.opt ? seed::Hotkeys::Option : 0);
        char chord[2]{};
        unsigned keyCount = 0;
        for (const auto& position : M5Cardputer.Keyboard.keyList()) {
            const char raw = M5Cardputer.Keyboard.getKeyValue(position).value_first;
            if ((raw >= 'a' && raw <= 'z') || (raw >= '0' && raw <= '9') || (keys.fn && (raw == '=' || raw == '-'))) {
                if (keyCount < 2) chord[keyCount] = raw;
                ++keyCount;
            }
        }
        const auto match = startup.ready() && keyCount <= 2 ? hotkeys.match(modifiers, chord[0], chord[1]) : seed::Hotkeys::Match{nullptr, false};
        const bool triggerPad = match.command && !padHeld;
        static bool previousToggle = false;
        const bool toggle = startup.ready() && keys.fn && keys.space;
        if (toggle && !previousToggle) {
            queueBusy = !queue(screen.status.running ? "pause" : "play");
            padFeedback = nullptr;
        }
        previousToggle = toggle;
        const bool enter = keys.enter && !previousEnter;
        if (visuals.page != seed::Visuals::Console) {
            char key = enter ? '\n' : 0;
            if (keys.backspace && !previousBackspace) key = 'q';
            if (!toggle && !modifiers) {
                for (char word : keys.word)
                    if (!std::strchr(previousWord, word)) key = word;
                if (key) {
                    const char* action = visuals.key(key,screen.status,screen.mixer);
                    if (action) queueBusy = !queue(action);
                    padFeedback = nullptr;
                    feedbackSince = millis();
                }
            } else if (triggerPad && match.execute && (chord[0] == '=' || chord[0] == '-')) {
                queueBusy = !queue(match.command);
                padHeld = true;
            }
        } else if (enter && startup.ready() && !length) {
            visuals.page = seed::Visuals::Library;
        } else {
            if (triggerPad) {
                if (match.execute && keyCount == 1 && (chord[0] == '=' || chord[0] == '-')) {
                    queueBusy = !queue(match.command);
                    padFeedback = nullptr;
                } else {
                    setLine(match.command);
                    padFeedback = "Hotkey loaded";
                }
                padHeld = true;
            } else if (!padHeld && !toggle) {
                for (char character : keys.word) {
                    if (character >= 32 && character <= 126 && !std::strchr(previousWord, character)) put(character);
                }
            }
            if (keys.backspace && !previousBackspace) erase();
            if (keys.tab && !previousTab && startup.ready() && cursor == length && seed::completeCommand(line)) {
                length = cursor = std::strlen(line);
            }
            if (keys.up && !previousUp) {
                if (!length && hotkeys.isListing(padFeedback)) {
                    helpPage = (helpPage + 2) % 3;
                } else if (!length && screen.reply == seed::Reply::Tracks) {
                    helpPage = (helpPage + 1) % 2;
                } else if (!length && screen.reply == seed::Reply::Help) {
                    helpPage = (helpPage + seed::helpPageCount - 1) % seed::helpPageCount;
                } else recall(true);
            }
            if (keys.down && !previousDown) {
                if (!length && hotkeys.isListing(padFeedback)) {
                    helpPage = (helpPage + 1) % 3;
                } else if (!length && screen.reply == seed::Reply::Tracks) {
                    helpPage = (helpPage + 1) % 2;
                } else if (!length && screen.reply == seed::Reply::Help) {
                    helpPage = (helpPage + 1) % seed::helpPageCount;
                } else recall(false);
            }
            if (keys.left && !previousLeft && cursor) --cursor;
            if (keys.right && !previousRight && cursor < length) ++cursor;
            if (((keys.enter && !previousEnter) || (triggerPad && match.execute && chord[0] != '=' && chord[0] != '-')) && length) {
                submitLine(line, queueBusy, padFeedback);
                feedbackSince = millis();
                if (hotkeys.isListing(padFeedback)) helpPage = 0;
            }
        }
        if (!keyCount) padHeld = false;
        const unsigned count = keys.word.size();
        for (unsigned i = 0; i < count; ++i) previousWord[i] = keys.word[i];
        previousWord[count] = '\0';

        previousTab = keys.tab;
        previousEnter = keys.enter;
        previousBackspace = keys.backspace;
        previousUp = keys.up;
        previousDown = keys.down;
        previousLeft = keys.left;
        previousRight = keys.right;
    }

    const unsigned previousRevision = screen.revision;
    xQueuePeek(screenStates, &screen, 0);
    if (screen.revision != previousRevision && (screen.reply == seed::Reply::Help || screen.reply == seed::Reply::Tracks)) helpPage = 0;
    if (screen.revision != previousRevision) feedbackSince = millis();
    const bool feedbackExpired = millis() - feedbackSince >= 2800;
    const bool visible = !feedbackExpired || hotkeys.isListing(padFeedback);
    static bool lastFeedbackVisible = false;
    redraw |= screen.revision != previousRevision || visible != lastFeedbackVisible;
    lastFeedbackVisible = visible;
    const bool live = screen.status.running || screen.key.listening;
    static unsigned lastDraw = 0;
    if ((redraw || live || displayedLive) && millis() - lastDraw >= 33) {
        lastDraw = millis();
        auto displayState = screen;
        if (!visible && screen.reply != seed::Reply::Help && screen.reply != seed::Reply::Tracks &&
            screen.reply != seed::Reply::Grooves) displayState.reply = seed::Reply::Empty;
        draw(displayState, queueBusy && visible, visible ? padFeedback : nullptr, helpPage);
        redraw = false;
        displayedLive = live;
    }
    if (!emulated) reportAudio();
    delay(2);
}
