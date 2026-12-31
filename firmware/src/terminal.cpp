#include "terminal.h"
#include "command_help.h"
#include "reference_notes.h"
#include "pitch.h"
#include "numbered_patterns.h"

namespace seed {

class Input {
public:
    explicit Input(const char* line) : next_(line) {}

    bool take(const char* token) {
        space();
        const char* cursor = next_;
        while (*token) {
            if (*cursor != *token) return false;
            ++cursor;
            ++token;
        }
        next_ = cursor;
        return true;
    }

    bool word(const char* token) {
        const char* start = next_;
        if (!take(token)) return false;
        const char next = *next_;
        if ((next >= 'a' && next <= 'z') || (next >= '0' && next <= '9') || next == '_') {
            next_ = start;
            return false;
        }
        return true;
    }

    bool attachedNumber(unsigned& result, unsigned maximum) {
        return *next_ >= '0' && *next_ <= '9' && number(result, maximum);
    }

    bool number(unsigned& result, unsigned maximum) {
        space();
        const char* cursor = next_;
        if (*cursor < '0' || *cursor > '9') return false;
        unsigned value = 0;
        do {
            const auto digit = static_cast<unsigned>(*cursor++ - '0');
            if (value > maximum / 10 || (value == maximum / 10 && digit > maximum % 10)) return false;
            value = value * 10 + digit;
        } while (*cursor >= '0' && *cursor <= '9');
        next_ = cursor;
        result = value;
        return true;
    }

    bool steps(uint64_t& mask) {
        if (!take("(")) return false;
        if (take(")")) return true;
        do {
            unsigned step;
            if (!number(step, 64) || !step) return false;
            const uint64_t bit = uint64_t{1} << (step - 1);
            if (mask & bit) return false;
            mask |= bit;
        } while (take(","));
        return take(")");
    }

    char key() {
        space();
        const char value = *next_;
        if ((value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9')) {
            ++next_;
            return value;
        }
        return 0;
    }

    bool namedNote(unsigned& result) {
        space();
        const char* cursor = next_;
        int value;
        if (!noteName(cursor, value)) return false;
        if (*cursor == '-') {
            ++cursor;
            if (*cursor++ != '1') return false;
        } else {
            if (*cursor < '0' || *cursor > '9') return false;
            value += 12 * (*cursor++ - '0' + 1);
        }
        if (value < 0 || value > 127) return false;
        next_ = cursor;
        result = static_cast<unsigned>(value);
        return true;
    }

    bool pitchClass(unsigned& result) {
        space();
        const char* cursor = next_;
        int value;
        if (!noteName(cursor, value)) return false;
        next_ = cursor;
        result = (value + 12) % 12;
        return true;
    }

    bool remainder(char (&line)[lineCapacity]) {
        space();
        unsigned length = 0;
        while (next_[length] && length < lineCapacity - 1) {
            line[length] = next_[length];
            ++length;
        }
        while (length && (line[length - 1] == ' ' || line[length - 1] == '\t')) --length;
        line[length] = 0;
        return length != 0;
    }

    bool quoted(char (&line)[lineCapacity]) {
        if (!take("\"")) return false;
        unsigned length = 0;
        while (*next_ && *next_ != '"') {
            char character = *next_++;
            if (character == '\\') {
                if (*next_ != '\\' && *next_ != '"') return false;
                character = *next_++;
            }
            if (length + 1 >= lineCapacity || character < 32 || character > 126) return false;
            line[length++] = character;
        }
        line[length] = 0;
        return take("\"");
    }

    bool commands(char (&line)[lineCapacity]) {
        space();
        const char* start = next_;
        do {
            if (!identifier()) return false;
            while (take(".")) {
                unsigned value;
                if (!identifier() && !number(value, 999999999)) return false;
            }
            if (!take("(")) {
                if (!atCommandEnd(true)) return false;
                continue;
            }
            unsigned depth = 1;
            bool quote = false;
            while (depth) {
                const char token = *next_;
                if (!token || next_ - start >= lineCapacity - 1) return false;
                ++next_;
                if (quote && token == '\\') {
                    if (!*next_) return false;
                    ++next_;
                } else if (token == '"') quote = !quote;
                else if (!quote && token == '(') ++depth;
                else if (!quote && token == ')') --depth;
            }
        } while (take("&&"));
        const char* end = next_;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) --end;
        if (end - start >= lineCapacity) return false;
        for (unsigned i = 0; start + i < end; ++i) line[i] = start[i];
        line[end - start] = 0;
        return true;
    }

    bool end() {
        space();
        return *next_ == '\0';
    }

    bool separator() { return take("&&") || take(";"); }

    bool atCommandEnd(bool insideCall = false) const {
        Input rest(*this);
        return rest.end() || rest.separator() || (insideCall && rest.take(")"));
    }

    bool minorSuffix() { if (*next_ != 'm') return false; ++next_; return true; }
    bool atSpace() const { return *next_ == ' ' || *next_ == '\t'; }

    bool noArguments() {
        return end() || (take("(") && take(")") && end());
    }

    bool helpFlag() { return (take("--help") || take("-h")) && end(); }

private:
    static bool noteName(const char*& cursor, int& value) {
        char name = *cursor;
        if (name >= 'a' && name <= 'g') name -= 'a' - 'A';
        if (name < 'A' || name > 'G') return false;
        ++cursor;
        constexpr int pitch[] = {9, 11, 0, 2, 4, 5, 7};
        value = pitch[name - 'A'];
        if (*cursor == '#' || *cursor == 'b') value += *cursor++ == '#' ? 1 : -1;
        return true;
    }

    bool identifier() {
        space();
        if (*next_ < 'a' || *next_ > 'z') return false;
        do {
            ++next_;
        } while ((*next_ >= 'a' && *next_ <= 'z') || (*next_ >= '0' && *next_ <= '9') || *next_ == '_');
        return true;
    }

    void space() {
        while (*next_ == ' ' || *next_ == '\t') ++next_;
    }

    const char* next_;
};

namespace {

constexpr unsigned stepsPerBar = 16;
constexpr uint64_t downbeats = 0x1111;
constexpr uint64_t backbeat = 0x1010;
constexpr uint64_t offbeats = 0x4444;
const char* const instrumentNames[] = {"kick", "clap", "snare", "closed_hat", "open_hat", "shaker",
                                       "percussion", "bass", "lead", "pad"};
const char* const patternNames[] = {"default", "techno", "house", "garage", "psytrance", "subculture",
                                    "subculture_alt", "quantized", "shifted", "three_against_four", "groove", "manual"};
constexpr const char* grooveNames[] = {"groove1", "groove2", "groove3", "groove4"};
constexpr const char* voicingNames[] = {"root", "first", "second", "open"};
constexpr const char* variationNames[] = {"straight", "rolling", "broken"};
constexpr unsigned numberedCount = sizeof numberedPatterns / sizeof *numberedPatterns;
constexpr unsigned grooveDisplay = sizeof patternNames / sizeof *patternNames + numberedCount;
static_assert(sizeof grooveNames / sizeof *grooveNames == grooveCount);

unsigned readGrooveId(Input& input) {
    for (unsigned i = 0; i < grooveCount; ++i) {
        if (input.word(grooveNames[i])) return i + 1;
    }
    return 0;
}

uint32_t scramble(uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

template <typename... Steps>
constexpr uint64_t rhythm(Steps... steps) {
    return ((uint64_t{1} << steps) | ...);
}

template <unsigned count>
constexpr uint64_t onsets(const ReferenceNote (&notes)[count]) {
    uint64_t result = 0;
    for (const auto& note : notes) result |= uint64_t{1} << note.step;
    return result;
}

float limited(float value) {
    return value < -1 ? -1 : value > 1 ? 1 : value;
}

unsigned chordCode(unsigned modifiers, char first, char second) {
    const auto normalize = [](char key) { return key >= 'A' && key <= 'Z' ? key + ('a' - 'A') : key; };
    auto a = normalize(first), b = normalize(second);
    if (!a || a == b || (!modifiers && !b)) return 0;
    if (b && b < a) { const auto swap = a; a = b; b = swap; }
    return (modifiers << 16) | (static_cast<unsigned>(a) << 8) | static_cast<unsigned>(b);
}

unsigned readHotkeyChord(Input& input) {
    unsigned modifiers = 0;
    char first = 0, second = 0;
    do {
        unsigned bit = 0;
        if (input.word("function") || input.word("fn")) bit = Hotkeys::Function;
        else if (input.word("control") || input.word("ctrl")) bit = Hotkeys::Control;
        else if (input.word("shift") || input.word("Aa") || input.word("aa")) bit = Hotkeys::Shift;
        else if (input.word("alternate") || input.word("alt")) bit = Hotkeys::Alternate;
        else if (input.word("option") || input.word("opt")) bit = Hotkeys::Option;
        if (bit) {
            if (modifiers & bit) return 0;
            modifiers |= bit;
        } else {
            const char key = input.word("plus") ? '=' : input.word("minus") ? '-' : input.key();
            if (!key || second) return 0;
            if (!first) first = key;
            else second = key;
        }
    } while (input.take("+"));
    return chordCode(modifiers, first, second);
}

} // namespace

Reply StartupPrompt::submit(const char* line) {
    if (ready_) return Reply::Empty;
    Input input(line);
    const bool named = input.word("littleseed");
    if (named && input.word("start") && input.end()) {
        ready_ = true;
        return Reply::SessionReady;
    }
    if (input.helpFlag() || (!named && input.word("help") &&
        (input.end() || (input.take("(") && input.take(")") && input.end())))) {
        return Reply::StartHelp;
    }
    return Reply::StartRequired;
}

const char* Hotkeys::listing() const {
    char* out = listing_;
    const auto append = [&](const char* text) {
        while (*text) *out++ = *text++;
    };
    const auto key = [&](char value) {
        if (value == '=') append("plus");
        else if (value == '-') append("minus");
        else *out++ = value;
    };
    for (const auto& pad : pads_) {
        if (!pad.chord) continue;
        const unsigned modifiers = pad.chord >> 16;
        if (modifiers & Function) append("fn+");
        if (modifiers & Control) append("ctrl+");
        if (modifiers & Shift) append("shift+");
        if (modifiers & Alternate) append("alt+");
        if (modifiers & Option) append("opt+");
        key(static_cast<char>(pad.chord >> 8));
        if (const char second = static_cast<char>(pad.chord)) {
            *out++ = '+';
            key(second);
        }
        append("  ");
        append(pad.command);
        *out++ = '\n';
    }
    *out = 0;
    return listing_;
}

const char* Hotkeys::configure(const char* line) {
    Input input(line);
    if ((input.word("hotkeys") || input.word("binds")) && input.end()) return listing();
    const bool direct = input.word("bind");
    if (!direct && !input.word("hotkey")) return nullptr;
    const char* error = "Use hotkey(fn+4, mute(kick))";
    unsigned chord = 0;
    char command[lineCapacity]{};
    bool hasCommand = false;
    if (direct) {
        if (!input.word("fn")) return "Use bind fn + vol up 3";
        const char key = input.take("+") ? '=' : input.take("-") ? '-' : input.key();
        chord = chordCode(Function, key, 0);
        if (!chord || !input.remainder(command)) return "Use bind fn + vol up 3";
        Input clear(command);
        if (clear.word("none") && clear.end()) command[0] = 0;
    } else {
        if (!input.take("(")) return error;
        Input named = input;
        if (named.word("key") || named.word("command")) {
            do {
                if (input.word("key")) {
                    if (chord || !input.take("=")) return error;
                    chord = readHotkeyChord(input);
                    if (!chord) return error;
                } else if (input.word("command")) {
                    if (hasCommand || !input.take("=") || !input.quoted(command)) return error;
                    hasCommand = true;
                } else return error;
            } while (input.take(","));
        } else {
            chord = readHotkeyChord(input);
            if (!chord || !input.take(",")) return error;
            hasCommand = input.word("clear") || input.commands(command);
        }
        if (!chord || !hasCommand || !input.take(")") || !input.end()) return error;
    }


    Pad* free = nullptr;
    for (auto& pad : pads_) {
        if (pad.chord == chord) {
            free = &pad;
            break;
        }
        if (!pad.chord && !free) free = &pad;
    }
    if (!command[0] && (!free || free->chord != chord)) return "Hotkey cleared";
    if (!free) return "Hotkey bank full";
    free->chord = command[0] ? chord : 0;
    for (unsigned i = 0; (free->command[i] = command[i]); ++i) {}
    return command[0] ? "Hotkey saved" : "Hotkey cleared";
}

Hotkeys::Match Hotkeys::match(unsigned modifiers, char first, char second) const {
    const bool volumeKey = (modifiers & Function) && !second && (first == '=' || first == '-');
    if (volumeKey) modifiers &= ~Shift;
    const bool execute = volumeKey || (modifiers & (Function | Control)) == (Function | Control);
    const unsigned chord = chordCode(modifiers, first, second);
    if (!chord) return {nullptr, false};
    const unsigned fallback = (execute && (modifiers & Control)) ? chordCode(modifiers & ~Control, first, second) : 0;
    const char* command = nullptr;
    for (const auto& pad : pads_) {
        if (pad.chord == chord) return {pad.command, execute};
        if (fallback && pad.chord == fallback) command = pad.command;
    }
    return {command, command && execute};
}

const char* instrumentName(unsigned instrument) {
    return instrument && instrument <= sizeof(instrumentNames) / sizeof(*instrumentNames)
        ? instrumentNames[instrument - 1] : "";
}

const char* patternName(unsigned pattern) {
    constexpr unsigned standard = sizeof(patternNames) / sizeof(*patternNames);
    if (pattern < standard) return patternNames[pattern];
    const unsigned index = pattern - standard;
    if (index < numberedCount) return numberedPatterns[index].name;
    if (pattern - grooveDisplay < grooveCount) return grooveNames[pattern - grooveDisplay];
    return pattern == grooveDisplay + grooveCount ? "frozen" : "";
}

const char* soundName(unsigned sound) {
    const char* const sounds[] = {"sine", "sub", "808", "303", "sine", "triangle", "pulse", "909"};
    return sound < sizeof(sounds) / sizeof(*sounds) ? sounds[sound] : "";
}

bool completeCommand(char (&line)[lineCapacity]) {
    // Complete the current command, including after a sequencer separator.
    unsigned offset = 0;
    for (unsigned i = 0; line[i]; ++i) {
        if (line[i] == ';' || (i && line[i] == '&' && line[i - 1] == '&')) offset = i + 1;
    }
    while (line[offset] == ' ') ++offset;
    if (offset) {
        char tail[lineCapacity]{};
        unsigned n = 0;
        while (line[offset + n]) { tail[n] = line[offset + n]; ++n; }
        if (!completeCommand(tail)) return false;
        while (tail[n]) ++n;
        if (offset + n >= lineCapacity) return false;
        for (unsigned i = 0; i <= n; ++i) line[offset + i] = tail[i];
        return true;
    }
    unsigned length = 0, start = 0, fields = 0;
    for (; line[length]; ++length) {
        if (line[length] == ' ' && length && line[length - 1] != ' ') ++fields;
        if (line[length] == ' ' || line[length] == ';') start = length + 1;
    }
    if (start == length) return false;
    const unsigned prefix = length - start;
    char completion[24]{};
    unsigned matches = 0;
    const auto offer = [&](const char* candidate) {
        unsigned i = 0;
        while (i < prefix && candidate[i] && candidate[i] == line[start + i]) ++i;
        if (i != prefix) return;
        ++matches;
        if (matches != 1) return;
        for (i = 0; (completion[i] = candidate[i]) != 0; ++i) {}
    };
    Input target(line);
    unsigned channel, step;
    if (!fields) {
        constexpr const char* commands[] = {"play", "pause", "stop", "mix", "kit", "help", "vol", "clip",
            "bind", "binds", "tempo", "clear", "undo", "analyze", "grooves", "chords", "preset", "save", "load",
            "bus", "patch", "hit", "lock",
#ifndef __wasm__
            audioCommand, "scene", "chain", "song", "genre", "study", "cross", "bank", "orbit", "timeline", "sample", "rhythm", "map", "answer",
#endif
        };
        for (const char* command : commands) offer(command);
        for (const char* name : grooveNames) offer(name);
        for (const char* name : instrumentNames) {
            char candidate[20]{};
            unsigned i = 0;
            for (; name[i]; ++i) candidate[i] = name[i];
            candidate[i] = prefix > i && line[i] >= '1' && line[i] <= '8' ? line[i] : '1';
            offer(candidate);
        }
        offer(prefix > 5 && line[5] == '2' ? "drone2" : "drone1");
    } else if (fields == 1 && target.word("help")) {
        // Only offer command roots present on this platform.
        for (const auto& card : cards) {
            char word[22]{};
            unsigned n = 0;
            while (n + 1 < sizeof word && ((card.example[n] >= 'a' && card.example[n] <= 'z') || card.example[n] == '_')) {
                word[n] = card.example[n];
                ++n;
            }
            if (n && completion[0] && seed::matches(word, completion)) continue;
            if (n) offer(word);
        }
#ifndef __wasm__
    } else if (fields == 1 && target.word(audioCommand)) {
        offer("reset");
#endif
    } else if (target.word("drone1") || target.word("drone2")) {
        if (fields == 1) {
            constexpr const char* choices[] = {"additive", "mutate", "save", "load", "level", "mute", "unmute",
                              "pause", "play", "stop", "del"};
            for (auto name : choices) offer(name);
        } else if (fields == 2 && target.word("additive")) {
            for (const auto& scene : numberedDroneScenes) offer(scene.name);
            for (unsigned mood = 0; *droneMoodName(mood); ++mood) offer(droneMoodName(mood));
        }
    } else if (readGrooveId(target)) {
        unsigned family, variation;
        if (fields == 1) { offer("set"); offer("del"); }
        else if (target.word("set")) {
            if (fields == 2) {
                for (unsigned i = Terminal::Techno; i <= Terminal::Subculture; ++i) offer(patternNames[i]);
            } else if (Terminal::readGrooveFamily(target, family)) {
                if (fields == 3) for (auto name : variationNames) offer(name);
                if (fields == 3 || (fields == 4 && Terminal::readVariation(target, variation))) offer("seed");
            }
        }
    } else if (fields == 1 && target.word("kit")) {
        for (const auto& pattern : numberedPatterns) offer(pattern.name);
    } else if (fields == 1 && target.word("bus")) {
        for (auto name : busNames) offer(name);
    } else if (fields == 2 && target.word("patch") && target.number(channel, mixerChannels) && channel) {
        for (unsigned i = 0; i < Tune; ++i) offer(parameterNames[i]);
    } else if (fields == 3 && (target.word("hit") || target.word("lock")) &&
               target.number(channel, mixerChannels) && channel && target.number(step, 64) && step) {
        if (Input(line).word("hit")) {
            constexpr const char* choices[] = {"note", "velocity", "gate", "chance", "shift", "clear"};
            for (auto name : choices) offer(name);
        } else for (auto name : parameterNames) offer(name);
    } else if (fields == 1 && target.word("preset")) {
        offer("acid"); offer("house"); offer("dusk"); offer("empty");
    } else if (fields == 1 && target.word("chords")) {
        offer("off");
    } else if (fields == 1 && target.word("analyze")) {
        offer("stop");
    } else if (fields == 1 && target.word("vol")) {
        offer("up"); offer("down");
    } else if (fields == 1 && target.word("clip")) {
        offer("hard"); offer("soft");
#ifndef __wasm__
    } else if (fields == 1 && target.word("song")) {
        offer("save"); offer("show"); offer("play");
    } else if (fields == 3 && target.word("song") && target.word("save") && target.number(channel, 4) && channel) {
        offer("genre"); offer("study"); offer("cross");
    } else if (fields == 1 && target.word("chain")) {
        offer("genre"); offer("study"); offer("cross");
    } else if (target.word("scene")) {
        if (fields == 1) {
            for (const char* name : instrumentNames) {
                char candidate[20]{};
                unsigned i = 0;
                for (; name[i]; ++i) candidate[i] = name[i];
                candidate[i] = prefix > i && line[start + i] >= '1' && line[start + i] <= '8'
                    ? line[start + i] : '1';
                offer(candidate);
            }
        } else if (fields == 2) {
            offer("genre"); offer("study"); offer("cross");
        } else if (fields == 4) {
            for (char number = '1'; number <= '8'; ++number) {
                const char channelName[] = {'c', 'h', number, 0};
                offer(channelName);
            }
        }
    } else if (fields == 1 && target.word("sample")) {
        offer("capture"); offer("builtin"); offer("reverse");
        offer("rotate"); offer("trim"); offer("normalize"); offer("fade"); offer("crop"); offer("loop");
#endif
    } else {
        for (unsigned role = 0; role < Terminal::LayerCount; ++role) {
            Input track(line);
            if (!track.take(instrumentNames[role]) || !track.attachedNumber(channel, mixerChannels) ||
                !channel || !track.atSpace()) continue;
            const auto layer = static_cast<Terminal::Layer>(role);
            if (fields == 1) {
                constexpr const char* choices[] = {"level", "mute", "unmute", "pause", "stop", "play", "del", "follow",
                                  "send", "cutoff", "drive", "tremolo", "tune", "attack", "decay", "tone",
                                  "step", "sound", "solo", "unsolo"};
                for (auto name : choices) offer(name);
                if (role >= Terminal::Bass) offer("resonance");
                if (role == Terminal::Bass) { offer("accent"); offer("slide"); }
                if (role == Terminal::Pad) offer("voicing");
#ifndef __wasm__
                if (role == Terminal::Pad) offer("tie");
#endif
            }
            if (fields == 1 || (fields == 2 && track.word("sound"))) {
                constexpr const char* choices[] = {"808", "909", "303", "sub", "sine", "triangle", "pulse", "synth"};
                for (auto name : choices) {
                    Input sound(name);
                    if (Terminal::readTrackSound(sound, layer) != Terminal::Inherit) offer(name);
                }
            } else if (fields == 2 && role == Terminal::Pad && track.word("voicing")) {
                for (auto name : voicingNames) offer(name);
#ifndef __wasm__
            } else if (fields == 2 && role == Terminal::Pad && track.word("tie")) {
                offer("on"); offer("off");
#endif
            } else if (fields == 2 && (track.word("level") || track.word("send") || track.word("cutoff"))) {
                offer("up"); offer("down");
            } else if (fields == 2 && Terminal::readTrackSound(track, layer) != Terminal::Inherit) {
                for (const auto& pattern : numberedPatterns) offer(pattern.name);
                for (auto name : grooveNames) offer(name);
            }
            break;
        }
    }
    if (matches != 1) return false;
    unsigned size = prefix;
    while (completion[size]) ++size;
    if (start + size + 1 >= lineCapacity) return false;
    unsigned i = prefix;
    while (completion[i]) {
        line[start + i] = completion[i];
        ++i;
    }
    if (start + i + 1 >= lineCapacity) return false;
    line[start + i++] = ' ';
    line[start + i] = 0;
    return true;
}

const char* message(Reply reply) {
    switch (reply) {
        case Reply::GestureArguments: return "Use gesture bass1 rec 1, play or off";
        case Reply::GestureEmpty: return "No gesture for this track";
        case Reply::GestureReady: return "Gesture ready. Use gesture ... play";
        case Reply::GestureArmed: return "Gesture records from next bar";
        case Reply::GestureRecording: return "Gesture recording";
        case Reply::GestureQueued: return "Gesture plays from next bar";
        case Reply::GesturePlaying: return "Gesture looping";
#if defined(SEED_RTOS_TAKE_PROBE) && !defined(SEED_BLE_MIDI_PROBE) && !defined(SEED_USB_MIDI_PROBE)
        case Reply::AuditionArmed: return "Audition rendering";
        case Reply::AuditionRendered: return "Audition rendered";
        case Reply::AuditionRefused: return "Audition refused; refresh";
        case Reply::AuditionCancelled: return "Audition cancelled";
#endif
        case Reply::ChordArguments: return "Use chords am f c g or chords off";
        case Reply::PresetArguments: return "Use preset acid, house, dusk or empty";
        case Reply::PresetStarted: return "Preset playing";
        case Reply::Empty: return "";
        case Reply::Started: return "Playing on beat 1";
        case Reply::Queued: return "Queued for next beat";
        case Reply::QueuedBar: return "Queued for next bar";
        case Reply::Stopped: return "Stopped";
        case Reply::Paused: return "Paused";
        case Reply::Resumed: return "Playing";
        case Reply::TrackMuted: return "Muted";
        case Reply::TrackUnmuted: return "Unmuted";
        case Reply::TrackRequired: return "Create a track: kick1 808 house1";
        case Reply::Tracks: return "Track settings";
        case Reply::Grooves: return "Groove recipes";
        case Reply::GrooveUnavailable: return "Groove slot is empty. Use grooves";
        case Reply::GroovePartUnavailable: return "Groove has no steps for this track";
        case Reply::Help: return "Command help";
        case Reply::Syntax: return "Unknown command or separator";
        case Reply::KickArguments: return "Check kick pattern, sound or steps";
        case Reply::LayerArguments: return "Check pattern, sound, note or steps";
        case Reply::TempoArguments: return "Tempo: 40-240 beats per minute";
        case Reply::KitArguments: return "Use kit(808) or kit(303)";
        case Reply::StudioArguments: return "Check channel, step and value";
        case Reply::LocksFull: return "128 locks in use. Clear a lock.";
        case Reply::SessionReset: return "Session cleared";
        case Reply::Updated: return "Session updated";
        case Reply::LiveEditUndone: return "Live edit undone";
        case Reply::NoLiveEdit: return "No live edit to undo";
        case Reply::CutoffArguments: return "Cutoff: 0-100, 1-300 seconds";
        case Reply::NeedsKick: return "Start a kick before sweeping cutoff";
        case Reply::EffectArguments: return "Check targets, filter or effects";
        case Reply::MixerArguments: return "Check mixer routing or levels";
        case Reply::ChannelUnavailable: return "Mix channel is busy or full";
        case Reply::GrooveArguments: return "Check groove family, variation or seed";
        case Reply::PerformanceArguments: return "Check tracks, fade level or seconds";
        case Reply::DroneStarted: return "Drone started";
        case Reply::DroneStopped: return "Drone stopped";
        case Reply::DroneArguments: return "Check drone settings";
        case Reply::DroneSlotEmpty: return "Drone slot is empty";
        case Reply::Analyzing: return "Listening to pitched tracks";
        case Reply::AnalysisFrozen: return "Key analysis frozen";
        case Reply::AnalysisArguments: return "Use analyze() or analyze(stop)";
        case Reply::DroneListening: return "Listening before starting drone";
        case Reply::QueueFull: return "Queue full. Try after the next bar";
        case Reply::LineTooLong: return "Command is too long";
        case Reply::KeyArguments: return "Use key(a, minor) or key(off)";
        case Reply::TransposeArguments: return "Transpose: -24 to +24 semitones";
        case Reply::StartRequired: return "Run littleseed start. See --help.";
        case Reply::StartHelp: return "Enter littleseed start to begin.";
        case Reply::SessionReady: return "Ready. Type --help for commands.";
        case Reply::Cleared: return "";
    }
    return "";
}

Terminal::Track Terminal::preset(Layer layer, Pattern pattern) {
    Track track;
    track.pattern = pattern;
    const uint64_t defaultSteps[] = {downbeats, backbeat, backbeat, 0xaaaa, offbeats,
                                     0xffff, rhythm(3, 10, 15), 0xeeee, rhythm(3, 7, 11, 15), 1};
    if (pattern >= FirstNumbered) {
        static_assert(sizeof numberedPatterns[0].steps / sizeof *numberedPatterns[0].steps == LayerCount);
        track.steps = numberedPatterns[pattern - FirstNumbered].steps[layer];
    } else if (pattern == Default || pattern == Groove || (pattern == Techno && layer == Kick)) {
        track.steps = defaultSteps[layer];
    } else if (pattern == House || pattern == Garage || pattern == Psytrance) {
        // Single visible reference bars. Garage uses bar two. Marker sizes are not velocities.
        track.steps = pattern == House ? houseSteps[layer] : pattern == Garage ? garageSteps[layer] : psytranceSteps[layer];
    } else if (pattern == Subculture || pattern == SubcultureAlt) {
        track.cycle = 64;
        if (pattern == Subculture && layer == Kick) track.steps = subcultureKickSteps;
        if (pattern == Subculture && layer == Bass) track.steps = onsets(subcultureBass);
        if (layer == Lead) track.steps = pattern == Subculture ? onsets(subcultureLead) : onsets(subcultureLeadAlt);
        if (pattern == Subculture && layer == Pad) track.steps = onsets(subculturePad);
    } else if ((pattern == Quantized || pattern == Shifted) && layer == Bass) {
        track.cycle = 4;
        track.steps = rhythm(2, 3);
    } else if (pattern == ThreeAgainstFour && layer == Percussion) {
        track.cycle = 12;
        track.steps = 1;
    }
    track.enabled = track.steps != 0;
    return track;
}

Terminal::Track Terminal::generate(Layer layer, GrooveSettings groove) {
    auto track = preset(layer, groove.family);
    if (!track.enabled) track = preset(layer, Default);
    track.pattern = Groove;
    track.cycle = 16;
    track.steps &= 0xffff;
    const unsigned choice = scramble(groove.seed ^ (groove.family * 0x9e3779b9u));
    if (layer == Kick && groove.variation == Broken) {
        track.steps &= ~(uint64_t{1} << (4 + (choice & 1) * 4));
        track.steps |= uint64_t{1} << (10 + ((choice >> 1) & 1));
    } else if (layer == Bass) {
        const auto kick = generate(Kick, groove).steps;
        track.steps = 0;
        for (unsigned beat = 0; beat < 4; ++beat) {
            const unsigned offset = beat * 4;
            const unsigned bit = (choice >> (beat * 3)) & 1;
            const unsigned notes = groove.variation == Rolling ? 0xe : groove.variation == Broken ? 4 | (bit << 3) : 4 | (bit ? 8 : 2);
            track.steps |= uint64_t{notes} << offset;
        }
        track.steps &= ~kick;
    } else if (layer == ClosedHat || layer == Shaker) {
        const unsigned fill = 2 + 4 * ((choice >> 4) & 3);
        if (groove.variation == Rolling) track.steps |= uint64_t{1} << fill;
        else if (groove.variation == Broken) track.steps &= ~(uint64_t{1} << (fill + 1));
    } else if (layer == Percussion && groove.family == Techno && groove.variation == Rolling) {
        track.steps = 1;
        track.cycle = 12;
    }
    return track;
}

Terminal::GrooveRecipe Terminal::makeGroove(GrooveSettings settings) {
    GrooveRecipe recipe;
    recipe.defined = true;
    recipe.settings = settings;
    for (unsigned role = 0; role < LayerCount; ++role) {
        const auto part = generate(static_cast<Layer>(role), settings);
        recipe.steps[role] = static_cast<uint16_t>(part.steps);
        recipe.cycles[role] = static_cast<uint8_t>(part.cycle);
    }
    return recipe;
}

void Terminal::assignGroove(Track& track, Layer role, unsigned id, const GrooveRecipe& recipe) {
    track.grooveId = id;
    track.groove = recipe.settings;
    track.steps = recipe.steps[role];
    track.cycle = recipe.cycles[role];
}

bool Terminal::editTrack(Track (&tracks)[slotCount], const Action& action, unsigned step, const GrooveRecipe& groove) {
    auto& track = tracks[action.layer];
    if (!track.enabled || action.changesPattern) {
        const auto sound = track.sound;
        const auto note = track.note;
        const auto notes = track.notes;
        const auto channel = track.channel;
        const auto id = track.id;
        const auto transport = track.transport;
        const auto heldStep = track.heldStep;
        track = action.changesPattern ? action.track : preset(action.layer, Default);
        if (track.pattern == Groove) assignGroove(track, action.layer, 1, groove);
        track.sound = sound;
        track.note = note;
        track.notes = notes;
        track.channel = channel;
        track.id = id;
        track.transport = transport;
        track.heldStep = heldStep % track.cycle;
        track.origin = step;
    }
    if (action.changesCycle) {
        track.cycle = action.track.cycle;
        track.origin = step;
    }
    if (action.track.sound != Inherit) track.sound = action.track.sound;
    if (action.changesNotes) {
        track.note = action.track.note;
        track.notes = action.track.notes;
    }
    if (!track.enabled) {
        track.channel = 0;
        return true;
    }
    unsigned used = 0;
    for (unsigned layer = 0; layer < slotCount; ++layer) {
        if (layer != action.layer && tracks[layer].channel) used |= 1u << tracks[layer].channel;
    }
    if (action.track.channel) track.channel = action.track.channel;
    if (!track.channel) {
        for (unsigned channel = 1; channel <= mixerChannels; ++channel) {
            if (!(used & (1u << channel))) {
                track.channel = channel;
                break;
            }
        }
    }
    return track.channel && !(used & (1u << track.channel));
}

Terminal::Layer Terminal::roleFor(unsigned slot, const Track& track) {
    return slot < LayerCount ? static_cast<Layer>(slot) : track.role;
}

bool Terminal::changeGroove(GrooveRecipe (&grooves)[grooveCount], Track (&tracks)[slotCount],
                            const Action& action, bool apply) {
    auto& recipe = grooves[action.trackId - 1];
    const bool remove = action.kind == Kind::GrooveDelete;
    recipe = action.recipe;
    for (unsigned layer = 0; layer < slotCount; ++layer) {
        auto& track = tracks[layer];
        if (!track.enabled || track.grooveId != action.trackId) continue;
        if (remove) {
            track.grooveId = 0;
            continue;
        }
        const Layer role = roleFor(layer, track);
        if (!recipe.steps[role]) return false;
        assignGroove(track, role, action.trackId, recipe);
        track.heldStep %= track.cycle;
        track.origin = step_;
        if (apply) onsetDelay_[layer] = earlyDelay_[layer] = 0;
    }
    return true;
}

unsigned Terminal::readLayer(Input& input) {
    unsigned layer = 0;
    while (layer < LayerCount && !input.word(instrumentNames[layer])) ++layer;
    return layer;
}

unsigned Terminal::readTargets(Input& input) {
    if (input.word("all")) return (1u << slotCount) - 1;
    const bool list = input.take("(");
    unsigned targets = 0;
    do {
        const unsigned layer = readLayer(input);
        if (layer == LayerCount || (targets & (1u << layer))) return 0;
        targets |= 1u << layer;
    } while (list && input.take(","));
    return !list || input.take(")") ? targets : 0;
}

bool Terminal::readEffectValue(Input& input, int& field) {
    unsigned value;
    if (field >= 0 || !input.take("=") || !input.number(value, 100)) return false;
    field = static_cast<int>(value);
    return true;
}

bool Terminal::readFilterMode(Input& input, FilterMode& mode) {
    if (mode != Unchanged || !input.take("=")) return false;
    if (input.word("lowpass")) mode = Lowpass;
    else if (input.word("highpass")) mode = Highpass;
    else if (input.word("off")) mode = Off;
    else return false;
    return true;
}

bool Terminal::parseEffects(Input& input, Action& action, bool sweepAlias) {
    if (!input.take("(")) return false;
    auto& edit = action.effects;
    unsigned initial;
    if (sweepAlias && input.number(initial, 100)) {
        if (input.take(")")) {
            edit.cutoff = static_cast<int>(initial);
            return true;
        }
        unsigned target;
        if (!input.take("-") || !input.number(target, 100) || !input.take(",") ||
            !input.number(edit.seconds, 300) || !edit.seconds) return false;
        input.word("s");
        edit.from = static_cast<int>(initial);
        edit.to = static_cast<int>(target);
        return input.take(")");
    }

    const bool filter = action.kind == Kind::Filter;
    do {
        if (filter && input.word("cutoff")) {
            if (!readEffectValue(input, edit.cutoff)) return false;
        } else if (filter && input.word("mode")) {
            if (!readFilterMode(input, edit.mode)) return false;
        } else if (filter && input.word("from")) {
            if (!readEffectValue(input, edit.from)) return false;
        } else if (filter && input.word("to")) {
            if (!readEffectValue(input, edit.to)) return false;
        } else if (filter && input.word("seconds")) {
            if (edit.seconds || !input.take("=") || !input.number(edit.seconds, 300) || !edit.seconds) return false;
        } else if (!filter && input.word("drive")) {
            if (!readEffectValue(input, edit.drive)) return false;
        } else if (!filter && input.word("tremolo")) {
            if (!readEffectValue(input, edit.tremolo)) return false;
        } else {
            if (action.targets) return false;
            if ((input.word("targets") || input.word("target")) && !input.take("=")) return false;
            action.targets = readTargets(input);
            if (!action.targets) return false;
        }
    } while (input.take(","));
    if (!action.targets || !input.take(")")) return false;
    if (!filter) return edit.drive >= 0 || edit.tremolo >= 0;
    if (edit.from >= 0 || edit.to >= 0 || edit.seconds) {
        return edit.from >= 0 && edit.to >= 0 && edit.seconds && edit.cutoff < 0;
    }
    return edit.cutoff >= 0 || edit.mode != Unchanged;
}

bool Terminal::parseTrack(Input& input, Action& action) {
    if (!input.take("(")) return false;
    if (input.take(")")) return true;
    const bool pitched = action.layer >= Bass;
    bool legacyTempo = false;
    bool reachedEnd = false;
    do {
        const bool namedPattern = input.word("pattern");
        const bool namedSound = !namedPattern && input.word("sound");
        if (namedPattern || namedSound) {
            if (!input.take("=")) return false;
        }
        if (!namedPattern && !namedSound && input.word("steps")) {
            if (action.changesPattern || !input.take("=") || !input.steps(action.track.steps)) return false;
            action.track.pattern = Manual;
            action.track.enabled = action.track.steps != 0;
            action.changesPattern = true;
        } else if (!namedPattern && !namedSound && input.word("cycle")) {
            if (action.changesCycle || !input.take("=") ||
                !input.number(action.second, 64) || !action.second) return false;
            action.changesCycle = true;
        } else if (!namedPattern && !namedSound && input.word("note")) {
            unsigned note;
            if (!pitched || action.changesNotes || !input.take("=") ||
                (!input.number(note, 127) && !input.namedNote(note))) return false;
            action.track.note = static_cast<int>(note);
            action.changesNotes = true;
        } else if (!namedPattern && !namedSound && input.word("notes")) {
            if (!pitched || action.changesNotes || !input.take("=") || !input.take("(")) return false;
            auto& notes = action.track.notes;
            if (!input.take(")")) {
                do {
                    unsigned note;
                    if (notes.count == sizeof(notes.values) || (!input.number(note, 127) && !input.namedNote(note))) return false;
                    notes.values[notes.count++] = static_cast<uint8_t>(note);
                } while (input.take(","));
                if (!input.take(")")) return false;
            }
            action.changesNotes = true;
        } else if (!namedPattern && !namedSound && input.word("cutoff")) {
            if (!readEffectValue(input, action.effects.cutoff)) return false;
        } else if (!namedPattern && !namedSound && input.word("filter")) {
            if (!readFilterMode(input, action.effects.mode)) return false;
        } else if (!namedPattern && !namedSound && input.word("drive")) {
            if (!readEffectValue(input, action.effects.drive)) return false;
        } else if (!namedPattern && !namedSound && input.word("tremolo")) {
            if (!readEffectValue(input, action.effects.tremolo)) return false;
        } else if (!namedPattern && !namedSound && input.word("channel")) {
            if (action.track.channel || !input.take("=") ||
                !input.number(action.track.channel, mixerChannels) || !action.track.channel) return false;
        } else if (!namedPattern && !namedSound && input.word("level")) {
            if (!readEffectValue(input, action.level)) return false;
        } else if (!namedPattern && !namedSound && input.word("send")) {
            if (!readEffectValue(input, action.send)) return false;
        } else {
            unsigned pattern = 0;
            if (!namedSound) {
                while (pattern < Manual && !input.word(patternNames[pattern])) ++pattern;
            }
            if (!namedSound && pattern < Manual) {
                if (action.changesPattern) return false;
                const auto selection = preset(action.layer, static_cast<Pattern>(pattern));
                if (!selection.enabled) return false;
                action.track.pattern = selection.pattern;
                action.track.steps = selection.steps;
                action.track.enabled = true;
                action.track.cycle = selection.cycle;
                action.changesPattern = true;
            } else if (!namedPattern) {
                const Sound sound = readTrackSound(input, action.layer);
                if (sound != Inherit) {
                    if (action.track.sound != Inherit) return false;
                    action.track.sound = sound;
                } else if (!namedSound && action.layer == Kick && !legacyTempo &&
                           input.number(action.first, 240) && action.first >= 40) {
                    legacyTempo = true;
                } else return false;
            } else return false;
        }
        reachedEnd = input.take(")");
        if (!reachedEnd && !input.take(",")) return false;
    } while (!reachedEnd);
    if (action.changesCycle) action.track.cycle = action.second;
    if (legacyTempo && (action.track.pattern != Techno || action.track.sound != Sub ||
                        action.changesCycle || action.changesNotes)) return false;
    action.legacyBeat = legacyTempo;
    return true;
}

Terminal::Sound Terminal::readTrackSound(Input& input, Layer layer) {
    if (layer == Kick && input.word("sub")) return Sub;
    if (layer < Bass && input.word("909")) return Drum909;
    if (layer <= Bass && input.word("808")) return Drum808;
    if (layer == Bass && input.word("303")) return Acid303;
    if (layer >= Lead) {
        if (input.word("sine") || input.word("synth")) return Sine;
        if (input.word("triangle")) return Triangle;
        if (input.word("pulse")) return Pulse;
    }
    return Inherit;
}

bool Terminal::parseTrackShortcut(Input& input, Action& action) {
    const Sound sound = readTrackSound(input, action.layer);
    if (sound == Inherit || !input.take(".")) return false;
    for (unsigned index = 0; index < sizeof numberedPatterns / sizeof *numberedPatterns; ++index) {
        if (!input.word(numberedPatterns[index].name)) continue;
        action.track = preset(action.layer, static_cast<Pattern>(FirstNumbered + index));
        action.track.sound = sound;
        action.changesPattern = true;
        return true;
    }
    // Accept names from the earlier shortcut syntax for existing commands.
    for (unsigned pattern = 0; pattern < Manual; ++pattern) {
        if (!input.word(patternNames[pattern])) continue;
        action.track = preset(action.layer, static_cast<Pattern>(pattern));
        if (!action.track.enabled) return false;
        action.track.sound = sound;
        action.changesPattern = true;
        return true;
    }
    return false;
}

Terminal::Pattern Terminal::readNumberedPattern(Input& input) {
    for (unsigned i = 0; i < sizeof numberedPatterns / sizeof *numberedPatterns; ++i) {
        if (input.word(numberedPatterns[i].name)) return static_cast<Pattern>(FirstNumbered + i);
    }
    return Default;
}

enum PercentMove : unsigned { AbsolutePercent, RaisePercent, LowerPercent };

static unsigned movePercent(unsigned amount, unsigned move, int current) {
    if (move == AbsolutePercent) return amount;
    const int next = current + (move == RaisePercent ? static_cast<int>(amount) : -static_cast<int>(amount));
    return next < 0 ? 0 : next > 100 ? 100 : static_cast<unsigned>(next);
}

bool Terminal::parseNumbered(Input& input, Action& action) {
    struct Edit { const char* name; TrackOp op; };
    constexpr Edit edits[] = {
        {"level", TrackOp::Level}, {"send", TrackOp::Send}, {"cutoff", TrackOp::Cutoff},
        {"drive", TrackOp::Drive}, {"tremolo", TrackOp::Tremolo}, {"mute", TrackOp::Mute},
        {"unmute", TrackOp::Unmute}, {"pause", TrackOp::Pause}, {"sound", TrackOp::Engine}, {"tune", TrackOp::Tune}, {"attack", TrackOp::Attack}, {"decay", TrackOp::Decay},
        {"tone", TrackOp::Tone}, {"resonance", TrackOp::Resonance}, {"step", TrackOp::Step},
        {"solo", TrackOp::Solo}, {"unsolo", TrackOp::Unsolo}, {"accent", TrackOp::Accent}, {"slide", TrackOp::Slide}, {"stop", TrackOp::Stop},
        {"play", TrackOp::Play}, {"del", TrackOp::Delete}, {"follow", TrackOp::Follow}, {"voicing", TrackOp::Voicing},
#ifndef __wasm__
        {"tie", TrackOp::Tie},
#endif
    };
    for (const auto& edit : edits) {
        if (!input.word(edit.name)) continue;
        action.trackOp = edit.op;
        if (edit.op == TrackOp::Engine) {
            action.track.sound = readTrackSound(input, action.layer);
            return action.track.sound != Inherit && input.atCommandEnd();
        }
        if (edit.op == TrackOp::Voicing) {
            static_assert(sizeof voicingNames / sizeof *voicingNames == static_cast<unsigned>(Voicing::Count));
            if (action.layer != Pad) return false;
            for (unsigned i = 0; i < static_cast<unsigned>(Voicing::Count); ++i) {
                if (input.word(voicingNames[i])) {
                    action.first = i;
                    return input.atCommandEnd();
                }
            }
            return false;
        }
        if (edit.op == TrackOp::Tie) {
            if (action.layer != Pad) return false;
            if (input.word("on")) action.first = 1;
            else if (!input.word("off")) return false;
            return input.atCommandEnd();
        }
        if (edit.op == TrackOp::Step) {
            return input.number(action.first, 64) && action.first && input.atCommandEnd();
        }
        if (edit.op == TrackOp::Resonance || edit.op == TrackOp::Accent || edit.op == TrackOp::Slide) {
            return (action.layer == Bass || (edit.op == TrackOp::Resonance && action.layer > Bass))
                   && input.number(action.first, 100) && input.atCommandEnd();
        }
        if (edit.op == TrackOp::Level || edit.op == TrackOp::Send || edit.op == TrackOp::Cutoff) {
            action.second = input.word("up") ? RaisePercent : input.word("down") ? LowerPercent : AbsolutePercent;
            return input.number(action.first, 100) && (action.second == AbsolutePercent || action.first) &&
                   input.atCommandEnd();
        }
        if ((edit.op >= TrackOp::Tune && edit.op <= TrackOp::Tone) ||
            edit.op == TrackOp::Drive || edit.op == TrackOp::Tremolo) {
            return input.number(action.first, 100) && input.atCommandEnd();
        }
        if ((edit.op == TrackOp::Mute || edit.op == TrackOp::Unmute) && !input.atCommandEnd()) {
            return input.number(action.attack, 300) && action.attack && input.take("s") && input.atCommandEnd();
        }
        return input.atCommandEnd();
    }
    const Sound sound = readTrackSound(input, action.layer);
    const unsigned grooveId = readGrooveId(input);
    const Pattern pattern = grooveId ? Groove : readNumberedPattern(input);
    if (sound == Inherit || pattern == Default || !input.atCommandEnd()) return false;
    action.track = preset(action.layer, pattern);
    action.track.grooveId = grooveId;
    action.track.sound = sound;
    return true;
}

unsigned Terminal::numberedSlot(const Track (&tracks)[slotCount], const Action& action) {
    if (action.trackId == 1) return tracks[action.layer].enabled ? static_cast<unsigned>(action.layer) : slotCount;
    for (unsigned slot = LayerCount; slot < slotCount; ++slot) {
        if (tracks[slot].enabled && tracks[slot].role == action.layer && tracks[slot].id == action.trackId) return slot;
    }
    return slotCount;
}

void Terminal::useSessionPattern(Track (&tracks)[slotCount], Pattern pattern, unsigned step) {
    for (unsigned slot = 0; slot < slotCount; ++slot) {
        auto& track = tracks[slot];
        if (!track.enabled || !track.followsKit) continue;
        track.pattern = pattern;
        track.steps = preset(roleFor(slot, track), pattern).steps;
        track.cycle = 16;
        track.heldStep %= track.cycle;
        track.origin = step;
    }
}

bool Terminal::editNumbered(Track (&tracks)[slotCount], const Action& action, Pattern pattern,
                            const GrooveRecipe (&grooves)[grooveCount], bool apply) {
    unsigned slot = numberedSlot(tracks, action);
    if (action.trackOp == TrackOp::Launch) {
        const bool fresh = slot == slotCount;
        if (fresh) {
            unsigned occupied = 0;
            for (const auto& track : tracks) if (track.channel) occupied |= 1u << track.channel;
            unsigned channel = 1;
            while (channel <= mixerChannels && (occupied & (1u << channel))) ++channel;
            if (channel > mixerChannels) return false;
            slot = action.layer;
            if (action.trackId > 1) {
                slot = LayerCount;
                while (slot < slotCount && tracks[slot].enabled) ++slot;
                if (slot == slotCount) return false;
            }
            tracks[slot] = action.track;
            tracks[slot].channel = channel;
            tracks[slot].role = action.layer;
            tracks[slot].id = action.trackId;
            if (apply) {
                channels_[channel - 1] = Channel{};
                effects_[slot] = slot == Kick ? Effects{40, 40, 0, 40, 0, 0, 0, 0, Lowpass} : Effects{};
                performance_[slot] = Performance{};
            }
        }
        auto& track = tracks[slot];
        track.id = action.trackId;
        track.pattern = action.track.pattern;
        track.steps = action.track.steps;
        track.cycle = action.track.cycle;
        track.sound = action.track.sound;
        track.grooveId = 0;
        if (const unsigned id = action.track.grooveId) assignGroove(track, action.layer, id, grooves[id - 1]);
        track.followsKit = false;
        track.heldStep %= track.cycle;
        track.origin = step_;
        if (apply) onsetDelay_[slot] = earlyDelay_[slot] = 0;
        return true;
    }
    if (slot == slotCount) return false;
    auto& track = tracks[slot];
    switch (action.trackOp) {
        case TrackOp::Engine: track.sound = action.track.sound; return true;
        case TrackOp::Voicing: track.voicing = static_cast<Voicing>(action.first); return true;
        case TrackOp::Tie: track.tie = action.first != 0; return true;
        case TrackOp::Accent: track.synth.accent = action.first; return true;
        case TrackOp::Slide: track.synth.slide = action.first; return true;
        case TrackOp::Tune: track.synth.tune = action.first; return true;
        case TrackOp::Attack: track.synth.attack = action.first; return true;
        case TrackOp::Decay: track.synth.decay = action.first; return true;
        case TrackOp::Tone: track.synth.tone = action.first; return true;
        case TrackOp::Resonance: track.synth.resonance = action.first; return true;
        case TrackOp::Solo: case TrackOp::Unsolo:
            track.synth.solo = action.trackOp == TrackOp::Solo;
            if (apply) refreshRouting();
            return true;
        case TrackOp::BorrowRhythm:
            track.steps = action.track.steps;
            track.cycle = action.track.cycle;
            track.grooveId = 0;
            track.followsKit = false;
            track.pattern = Manual;
            track.origin = step_;
            track.heldStep %= track.cycle;
            if (apply) {
                onsetDelay_[slot] = earlyDelay_[slot] = 0;
                borrowedAtStep_ |= 1u << slot;
            }
            return true;
        case TrackOp::Step:
            if (action.first > track.cycle) return false;
            track.steps ^= uint64_t{1} << (action.first - 1);
            track.grooveId = 0;
            track.followsKit = false;
            track.pattern = Manual;
            if (apply) onsetDelay_[slot] = earlyDelay_[slot] = 0;
            return true;
        case TrackOp::Delete: {
            if (apply) {
                if (gesture_.mode != GestureMode::Empty && gesture_.slot == slot) gesture_ = {};
                studio_.clear(track.channel);
                dsp_[track.channel - 1] = ChannelDSP{};
                channels_[track.channel - 1] = Channel{};
                voices_[slot] = Voice{};
                effects_[slot] = Effects{};
                performance_[slot] = Performance{};
                sidechains_[slot] = Sidechain{};
                for (auto& sidechain : sidechains_) sidechain.targets &= ~(1u << slot);
                onsetDelay_[slot] = earlyDelay_[slot] = 0;
            }
            track = Track{};
            if (apply) refreshRouting();
            return true;
        }
        case TrackOp::Pause:
            if (track.transport == Active) {
                track.heldStep = (step_ - track.origin) % track.cycle;
                track.transport = Held;
            }
            return true;
        case TrackOp::Stop:
            track.transport = Parked;
            track.heldStep = 0;
            if (apply) {
                voices_[slot] = Voice{};
                effects_[slot].low = 0;
                onsetDelay_[slot] = earlyDelay_[slot] = 0;
            }
            return true;
        case TrackOp::Play: {
            const bool restart = track.transport == Parked;
            if (track.transport != Active) track.origin = step_ - track.heldStep;
            track.transport = Active;
            if (restart && apply && running_) triggerTrack(slot);
            return true;
        }
        case TrackOp::Follow:
            if (apply) onsetDelay_[slot] = earlyDelay_[slot] = 0;
            track.followsKit = true;
            track.steps = preset(action.layer, pattern).steps;
            track.cycle = 16;
            track.heldStep %= track.cycle;
            track.pattern = pattern;
            track.grooveId = 0;
            track.origin = step_;
            return true;
        default:
            break;
    }
    if (!apply) return true;
    if (action.trackOp == TrackOp::Level || action.trackOp == TrackOp::Send) {
        auto& channel = channels_[track.channel - 1];
        float& value = action.trackOp == TrackOp::Level ? channel.level : channel.send;
        const int current = action.second == AbsolutePercent ? 0 : static_cast<int>(value * 100 + 0.5f);
        value = movePercent(action.first, action.second, current) * 0.01f;
    } else if (action.trackOp == TrackOp::Mute || action.trackOp == TrackOp::Unmute) {
        Action cue;
        cue.kind = action.trackOp == TrackOp::Mute ? (action.attack ? Kind::FadeOut : Kind::Mute) : Kind::Return;
        cue.attack = action.attack;
        cue.targets = 1u << slot;
        applyPerformance(cue);
    } else {
        EffectEdit effect;
        if (action.trackOp == TrackOp::Cutoff) effect.cutoff = movePercent(action.first, action.second, effects_[slot].target);
        if (action.trackOp == TrackOp::Drive) effect.drive = action.first;
        if (action.trackOp == TrackOp::Tremolo) effect.tremolo = action.first;
        editEffects(slot, effect);
    }
    return true;
}

bool Terminal::readGrooveFamily(Input& input, unsigned& family) {
    for (unsigned value = Techno; value <= Subculture; ++value) {
        if (!input.word(patternNames[value])) continue;
        family = value;
        return true;
    }
    return false;
}

bool Terminal::readVariation(Input& input, unsigned& variation) {
    for (unsigned value = Straight; value <= Broken; ++value) {
        if (!input.word(variationNames[value])) continue;
        variation = value;
        return true;
    }
    return false;
}

bool Terminal::parseGroove(Input& input, Action& action) {
    if (!input.take("(")) return false;
    bool family = false, variation = false, seed = false;
    do {
        if (input.word("variation")) {
            if (variation || !input.take("=") || !readVariation(input, action.second)) return false;
            variation = true;
        } else if (input.word("seed")) {
            if (seed || !input.take("=") || !input.number(action.targets, 999999999)) return false;
            seed = true;
        } else {
            if (family || (input.word("family") && !input.take("=")) || !readGrooveFamily(input, action.first)) return false;
            family = true;
        }
    } while (input.take(","));
    return family && input.take(")");
}

bool Terminal::parseRouting(Input& input, Action& action) {
    if (!input.take("(")) return false;
    if (action.kind == Kind::Mixer) {
        if (input.word("preset") && !input.take("=")) return false;
        if (input.word("clean")) action.first = 0;
        else if (input.word("club")) action.first = 1;
        else return false;
        return input.take(")");
    }

    const bool sidechain = action.kind == Kind::Sidechain;
    const bool sendMaster = action.kind == Kind::SendMaster;
    do {
        if (!sidechain && input.word("level")) {
            if (!readEffectValue(input, action.level)) return false;
        } else if (action.kind == Kind::Master && input.word("clip")) {
            if (action.second || !input.take("=")) return false;
            if (input.word("hard")) action.second = 1;
            else if (input.word("soft")) action.second = 2;
            else return false;
        } else if (action.kind == Kind::Master && input.word("delta")) {
            if (action.semitones || !input.take("=")) return false;
            const bool negative = input.take("-");
            if (!negative) input.take("+");
            unsigned amount;
            if (!input.number(amount, 100) || !amount) return false;
            action.semitones = negative ? -static_cast<int>(amount) : static_cast<int>(amount);
        } else if (sendMaster && input.word("feedback")) {
            if (!readEffectValue(input, action.feedback) || action.feedback > 85) return false;
        } else if (sendMaster && input.word("delay")) {
            if (action.delay || !input.take("=") || !input.number(action.delay, 150) || !action.delay) return false;
        } else if (sidechain && input.word("source")) {
            if (action.first || !input.take("=")) return false;
            const auto layer = readLayer(input);
            if (layer == LayerCount) return false;
            action.first = layer + 1;
        } else if (sidechain && input.word("amount")) {
            if (!readEffectValue(input, action.level)) return false;
        } else if (sidechain && input.word("send")) {
            if (!readEffectValue(input, action.send)) return false;
        } else if (sidechain && input.word("attack")) {
            if (action.attack || !input.take("=") || !input.number(action.attack, 500) || !action.attack) return false;
        } else if (sidechain && input.word("release")) {
            if (action.release || !input.take("=") || !input.number(action.release, 2000) || !action.release) return false;
        } else if (action.kind == Kind::Send && input.word("channel")) {
            if (action.first || action.targets || !input.take("=") ||
                !input.number(action.first, mixerChannels) || !action.first) return false;
        } else if (sidechain || action.kind == Kind::Send) {
            if (action.targets || (!sidechain && action.first)) return false;
            if ((input.word("targets") || input.word("target")) && !input.take("=")) return false;
            action.targets = readTargets(input);
            if (!action.targets) return false;
        } else return false;
    } while (input.take(","));

    if (!input.take(")")) return false;
    if (sidechain) {
        if (!action.first) return false;
        if (action.level == 0) return true;
        return action.targets && !(action.targets & (1u << (action.first - 1)));
    }
    if (sendMaster) return action.level >= 0 || action.feedback >= 0 || action.delay;
    if (action.kind == Kind::Master) return action.second || action.semitones || action.level >= 0;
    return action.level >= 0 && (action.targets || action.first);
}

bool Terminal::parsePerformance(Input& input, Action& action) {
    if (!input.take("(")) return false;
    do {
        if (action.kind != Kind::Mute && input.word("seconds")) {
            if (action.attack || !input.take("=") || !input.number(action.attack, 300) || !action.attack) return false;
        } else if (action.kind == Kind::Fade && input.word("to")) {
            if (!readEffectValue(input, action.level)) return false;
        } else {
            if (action.targets) return false;
            if ((input.word("targets") || input.word("target")) && !input.take("=")) return false;
            action.targets = readTargets(input);
            if (!action.targets) return false;
        }
    } while (input.take(","));
    return action.targets && (action.kind != Kind::Fade || action.level >= 0) && input.take(")");
}

void Terminal::chooseDroneKey(DroneSettings& settings) const {
    const auto key = keyAnalysis_.status();
    settings.midiRoot = 36 + (key.mode == Uncertain ? key.note % 12 : key.tonic);
    if (settings.scale == MoodScale) {
        settings.scale = key.mode == KeyMajor ? Major : key.mode == KeyMinor ? Minor : Open;
    }
}

static bool readDroneOptions(Input& input, DroneSettings& settings, bool& detected, bool legacy) {
    bool chosenTuning = false;
    if (legacy ? input.take(")") : input.end()) return input.end();
    struct Field { const char* name; unsigned DroneSettings::*value; unsigned minimum, maximum; };
    constexpr Field fields[] = {
        {"seed", &DroneSettings::seed, 0, 999999999}, {"root", &DroneSettings::root, 28, 220},
        {"voices", &DroneSettings::voices, 1, 6}, {"air", &DroneSettings::air, 0, 100},
        {"drift", &DroneSettings::drift, 0, 100}, {"time", &DroneSettings::time, 0, 100},
        {"bloom", &DroneSettings::bloom, 0, 100}, {"space", &DroneSettings::space, 0, 100},
        {"sub", &DroneSettings::sub, 0, 100}, {"volume", &DroneSettings::volume, 0, 100},
        {"journey", &DroneSettings::journey, 1, 60}, {"evolve", &DroneSettings::evolve, 0, 600},
    };
    constexpr unsigned fieldCount = sizeof(fields) / sizeof(*fields);
    unsigned seen = 0;
    do {
        unsigned field = 0;
        while (field < fieldCount && !input.word(fields[field].name)) ++field;
        if (field < fieldCount) {
            const auto& spec = fields[field];
            auto& value = settings.*spec.value;
            if ((seen & (1u << field)) || (legacy && !input.take("="))) return false;
            if (spec.value == &DroneSettings::root && input.namedNote(settings.midiRoot)) {
                if (settings.midiRoot < 21 || settings.midiRoot > 57) return false;
            } else if (!input.number(value, spec.maximum) || value < spec.minimum) return false;
        } else {
            if (legacy && input.word("mood")) field = fieldCount;
            else if (input.word("scale")) field = fieldCount + 1;
            else if (input.word("tuning")) field = fieldCount + 2;
            else if (input.word("safe")) field = fieldCount + 3;
            else if (input.word("key")) field = fieldCount + 4;
            else return false;
            if ((seen & (1u << field)) || (legacy && !input.take("="))) return false;
            if (field == fieldCount + 4) {
                if (!input.word("detected")) return false;
                detected = true;
            } else if (field == fieldCount + 3) {
                if (input.word("on")) settings.safe = true;
                else if (input.word("off")) settings.safe = false;
                else return false;
            } else {
                const auto name = field == fieldCount ? droneMoodName : field == fieldCount + 1 ? droneScaleName : droneTuningName;
                unsigned value = 0;
                while (*name(value) && !input.word(name(value))) ++value;
                if (!*name(value)) return false;
                if (field == fieldCount) settings.mood = static_cast<DroneMood>(value);
                else if (field == fieldCount + 1) settings.scale = static_cast<DroneScale>(value);
                else {
                    settings.tuning = static_cast<DroneTuning>(value);
                    chosenTuning = true;
                }
            }
        }
        seen |= 1u << field;
    } while (legacy ? input.take(",") : !input.end());
    if (legacy && !input.take(")")) return false;
    if (!input.end() || (detected && (settings.root || settings.midiRoot < 128))) return false;
    if (detected && !chosenTuning) settings.tuning = Equal;
    return true;
}

void Terminal::launchNumberedDrone(bool extra, const DroneSettings& settings) {
    auto& engine = extra ? extraDrone_ : drone_;
    auto& stored = extra ? extraDroneSettings_ : parkedDrone_;
    auto& configured = extra ? extraDroneConfigured_ : numberedDrone_;
    auto& parked = extra ? extraDroneParked_ : droneParked_;
    auto& transport = extra ? extraDroneTransport_ : droneTransport_;
    auto& level = extra ? extraDroneLevel_ : numberedDroneLevel_;
    if (!configured) {
        level = 1;
        transport = Active;
    }
    configured = true;
    droneWaiting_[extra] = false;
    if (transport == Parked || stopped_) {
        stored = settings;
        parked = transport != Parked;
    } else engine.start(settings);
}

Reply Terminal::configureDrone(DroneSettings& settings, bool detected, bool numbered, bool extra) {
    if (detected) {
        const auto key = keyAnalysis_.status();
        if (running_ || key.note == 128) {
            if (!numbered && drone_.active()) return Reply::DroneArguments;
            if (!key.listening) keyAnalysis_.start();
            droneWaiting_[extra] = true;
            pendingNumberedDrone_[extra] = numbered;
            pendingDrone_[extra] = settings;
            return Reply::DroneListening;
        }
        chooseDroneKey(settings);
    }
    if (numbered) launchNumberedDrone(extra, settings);
    else launchDrone(settings);
    return Reply::DroneStarted;
}

Reply Terminal::editDroneScene(bool extra, bool numbered, bool mutate, bool save, unsigned value) {
    auto& engine = extra ? extraDrone_ : drone_;
    if (mutate || save) {
        if (!engine.active() && (mutate || !numbered)) return Reply::DroneArguments;
        if (mutate) engine.mutate(value);
        else {
            const auto& stored = extra ? extraDroneSettings_ : parkedDrone_;
            droneSlots_[extra][value] = numbered
                ? (engine.active() ? engine.sceneSettings() : stored)
                : engine.settings();
            savedDroneSlots_[extra] |= 1u << value;
        }
        return Reply::Updated;
    }
    if (!(savedDroneSlots_[extra] & (1u << value))) return Reply::DroneSlotEmpty;
    if (numbered) launchNumberedDrone(extra, droneSlots_[extra][value]);
    else launchDrone(droneSlots_[extra][value]);
    return Reply::DroneStarted;
}

Reply Terminal::submitNumberedDrone(Input& input, bool extra) {
    auto& engine = extra ? extraDrone_ : drone_;
    auto& stored = extra ? extraDroneSettings_ : parkedDrone_;
    auto& configured = extra ? extraDroneConfigured_ : numberedDrone_;
    auto& parked = extra ? extraDroneParked_ : droneParked_;
    auto& muted = extra ? extraDroneMuted_ : droneMuted_;
    auto& transport = extra ? extraDroneTransport_ : droneTransport_;
    auto& level = extra ? extraDroneLevel_ : numberedDroneLevel_;
    if (input.word("additive")) {
        DroneSettings settings;
        bool found = false;
        for (const auto& scene : numberedDroneScenes) {
            if (!input.word(scene.name)) continue;
            settings.mood = Cosmic;
            settings.seed = scene.seed;
            found = true;
            break;
        }
        for (unsigned mood = 0; !found && *droneMoodName(mood); ++mood) {
            if (!input.word(droneMoodName(mood))) continue;
            settings.mood = static_cast<DroneMood>(mood);
            found = true;
        }
        bool detected = false;
        if (!found || !readDroneOptions(input, settings, detected, false)) return Reply::DroneArguments;
        return configureDrone(settings, detected, true, extra);
    }
    const bool mutate = input.word("mutate");
    const bool save = !mutate && input.word("save");
    if (mutate || save || input.word("load")) {
        unsigned value;
        if (!input.number(value, mutate ? 100 : 9) || !input.end()) return Reply::DroneArguments;
        if ((mutate || save) && !configured) return Reply::TrackRequired;
        return editDroneScene(extra, true, mutate, save, value);
    }
    if (!configured) {
        if (droneWaiting_[extra] && (input.word("stop") || input.word("del")) && input.end()) {
            droneWaiting_[extra] = false;
            return Reply::Updated;
        }
        return Reply::TrackRequired;
    }
    if (input.word("level")) {
        unsigned amount;
        if (!input.number(amount, 100) || !input.end()) return Reply::DroneArguments;
        level = amount * 0.01f;
        return Reply::Updated;
    }
    TrackOp op;
    if (input.word("mute")) op = TrackOp::Mute;
    else if (input.word("unmute")) op = TrackOp::Unmute;
    else if (input.word("pause")) op = TrackOp::Pause;
    else if (input.word("stop")) op = TrackOp::Stop;
    else if (input.word("play")) op = TrackOp::Play;
    else if (input.word("del")) op = TrackOp::Delete;
    else return Reply::DroneArguments;
    if (!input.end()) return Reply::DroneArguments;

    switch (op) {
        case TrackOp::Mute: muted = true; break;
        case TrackOp::Unmute: muted = false; break;
        case TrackOp::Pause: if (transport == Active) transport = Held; break;
        case TrackOp::Stop:
            droneWaiting_[extra] = false;
            if (engine.active()) stored = engine.sceneSettings();
            engine.silence();
            parked = false;
            transport = Parked;
            break;
        case TrackOp::Play:
            if (transport == Parked) {
                if (stopped_) parked = true;
                else engine.start(stored);
            }
            transport = Active;
            break;
        case TrackOp::Delete:
            engine.silence();
            configured = parked = muted = false;
            droneWaiting_[extra] = false;
            level = 1;
            transport = Active;
            break;
        default: break;
    }
    return Reply::Updated;
}

Reply Terminal::submitDrone(Input& input) {
    if (input.word("drone")) {
        if (input.take(".")) {
            if (!input.word("additive") || !input.take(".")) return Reply::DroneArguments;
            for (const auto& scene : numberedDroneScenes) {
                if (!input.word(scene.name)) continue;
                if (!input.end()) return Reply::DroneArguments;
                DroneSettings settings;
                settings.mood = Cosmic;
                settings.seed = scene.seed;
                launchDrone(settings);
                return Reply::DroneStarted;
            }
            return Reply::DroneArguments;
        }
        const bool bare = input.end();
        if (bare) {
            if (numberedDrone_) return Reply::TrackRequired;
            if (!drone_.active() && !droneParked_) return Reply::TrackRequired;
            droneMuted_ = !droneMuted_;
            return droneMuted_ ? Reply::TrackMuted : Reply::TrackUnmuted;
        }
        if (!bare && !input.take("(")) return Reply::DroneArguments;
        DroneSettings settings;
        bool detected = false;
        if (!readDroneOptions(input, settings, detected, true)) return Reply::DroneArguments;
        return configureDrone(settings, detected, false, false);
    }

    if (input.word("drone_stop")) {
        if (!input.noArguments()) return Reply::DroneArguments;
        if (droneWaiting_[0] && !droneWaiting_[1]) keyAnalysis_.freeze();
        droneWaiting_[0] = false;
        droneParked_ = false;
        drone_.stop();
        if (stopped_) drone_.silence();
        return Reply::DroneStopped;
    }
    const bool mutate = input.word("drone_mutate");
    const bool save = !mutate && input.word("drone_save");
    if (!mutate && !save && !input.word("drone_load")) return Reply::Empty;
    unsigned value;
    if (!input.take("(") || (input.word(mutate ? "amount" : "slot") && !input.take("=")) ||
        !input.number(value, mutate ? 100 : 9) || !input.take(")") || !input.end()) return Reply::DroneArguments;
    return editDroneScene(false, false, mutate, save, value);
}

bool Terminal::parseKey(Input& input, Action& action) {
    if (!input.take("(")) return false;
    if (input.word("off")) return input.take(")");
    auto scale = SessionScale::Off;
    bool hasRoot = false;
    do {
        const bool namedRoot = input.word("root");
        const bool namedScale = !namedRoot && input.word("scale");
        if ((namedRoot || namedScale) && !input.take("=")) return false;
        auto choice = SessionScale::Off;
        if (!namedRoot) {
            if (input.word("major")) choice = SessionScale::Major;
            else if (input.word("minor")) choice = SessionScale::Minor;
        }
        if (choice != SessionScale::Off) {
            if (scale != SessionScale::Off) return false;
            scale = choice;
        } else {
            if (namedScale || hasRoot || !input.pitchClass(action.first)) return false;
            hasRoot = true;
        }
    } while (input.take(","));
    action.second = static_cast<unsigned>(scale);
    return hasRoot && scale != SessionScale::Off && input.take(")");
}

void Terminal::clearStudio() {
    for (unsigned ch = 1; ch <= mixerChannels; ++ch) studio_.clear(ch);
    for (auto& setting : studio_.bus) setting = 0;
    for (auto& state : dsp_) state = ChannelDSP{};
    bus_.reset();
    side_ = kickFollower_ = 0;
}

#ifndef __wasm__
// A map walks active hits in playing order. Parse and preflight the whole
// operation before mutating any steps, including the shared lock budget.
Reply Terminal::rhythmCommand(Input& input, unsigned kind) {
    unsigned ch;
    if (!input.number(ch, mixerChannels) || !ch) return Reply::StudioArguments;
    auto find = [&](unsigned channel) {
        unsigned slot = 0;
        while (slot < slotCount && tracks_[slot].channel != channel) ++slot;
        return slot;
    };
    unsigned slot = find(ch);
    if (slot == slotCount) return Reply::TrackRequired;
    if (kind != 0) {
        unsigned cycle;
        uint64_t steps = 0;
        if (kind == 1) {
            if (!input.number(cycle, 64) || !cycle) return Reply::StudioArguments;
            while (!input.end()) {
                unsigned pos;
                if (!input.number(pos, cycle) || !pos) return Reply::StudioArguments;
                steps |= uint64_t{1} << (pos - 1);
            }
            if (!steps) return Reply::StudioArguments;
        } else {
            const auto& source = tracks_[slot];
            cycle = source.cycle;
            unsigned delay, dest;
            if (!input.number(dest, mixerChannels) || !dest || dest == ch ||
                !input.number(delay, cycle - 1) || !input.end()) return Reply::StudioArguments;
            slot = find(dest);
            if (slot == slotCount) return Reply::TrackRequired;
            for (unsigned i = 0; i < cycle; ++i)
                if (source.steps & (uint64_t{1} << i)) steps |= uint64_t{1} << ((i + delay) % cycle);
        }
        undo_.slot = slotCount;
        auto& track = tracks_[slot];
        track.steps = steps;
        track.cycle = cycle;
        track.heldStep %= cycle;
        track.grooveId = 0;
        track.followsKit = false;
        track.pattern = Manual;
        onsetDelay_[slot] = earlyDelay_[slot] = 0;
        return Reply::Updated;
    }

    enum Field { Velocity, Gate, Chance, Note, Shift, Milliseconds, Parameter };
    const auto field = input.word("velocity") ? Velocity : input.word("gate") ? Gate :
        input.word("chance") ? Chance : input.word("note") ? Note : input.word("shift") ? Shift :
        input.word("ms") ? Milliseconds : Parameter;
    unsigned param = 0;
    if (field == Parameter) {
        if (input.word("position")) param = Width;
        else while (param < ParamCount && !input.word(parameterNames[param])) ++param;
        if (param == ParamCount) return Reply::StudioArguments;
    }
    uint8_t values[64]{};
    unsigned count = 0;
    while (!input.end()) {
        if (count == 64) return Reply::StudioArguments;
        unsigned value;
        if (field == Shift || field == Milliseconds) {
            const bool negative = input.take("-");
            if (!negative) input.take("+");
            if (!input.number(value, 200)) return Reply::StudioArguments;
            if (field == Milliseconds) value = (value * bpm_ + 75) / 150;
            if (value > 49) return Reply::StudioArguments;
            value = negative ? 50 - value : 50 + value;
        } else if (field == Note) {
            if (!input.namedNote(value) && !input.number(value, 127)) return Reply::StudioArguments;
        } else if (field == Parameter && input.word("off")) value = 255;
        else if (!input.number(value, field == Parameter ? paramMax(param) : 100)) return Reply::StudioArguments;
        values[count++] = value;
    }
    const auto& track = tracks_[slot];
    if (!count || !track.steps) return Reply::StudioArguments;
    unsigned hits = 0;
    for (unsigned i = 0; i < track.cycle; ++i) hits += (track.steps >> i) & 1;
    if (count > hits) return Reply::StudioArguments;
    if (field == Parameter) {
        // Stage only the locks. Copying all Studio data here would use
        // several kilobytes on the audio task stack.
        unsigned needed = studio_.count;
        for (unsigned i = 0; i < studio_.count; ++i) {
            const auto& lock = studio_.locks[i];
            if (lock.channel == ch && lock.param == param && ((track.steps >> lock.step) & 1)) --needed;
        }
        for (unsigned i = 0; i < hits; ++i) needed += values[i % count] != 255;
        if (needed > StudioData::capacity) return Reply::LocksFull;
        unsigned index = 0;
        for (unsigned i = 0; i < track.cycle; ++i)
            if (((track.steps >> i) & 1) && values[index++ % count] == 255) studio_.lock(ch, i, param, 255);
    }
    unsigned index = 0;
    for (unsigned i = 0; i < track.cycle; ++i) {
        if (!((track.steps >> i) & 1)) continue;
        auto& step = studio_.lanes[ch - 1].steps[i];
        const auto value = values[index++ % count];
        if (field == Velocity) step.velocity = value;
        else if (field == Gate) step.gate = value;
        else if (field == Chance) step.chance = value;
        else if (field == Note) step.note = value;
        else if (field == Parameter) studio_.lock(ch, i, param, value);
        else step.shift = value;
    }
    return Reply::Updated;
}
#endif

Reply Terminal::studioCommand(Input& input, unsigned kind) {
    unsigned ch, pos = 0, value = 0;
    if (kind == 3) {
        unsigned p = 0;
        while (p < BusCount && !input.word(busNames[p])) ++p;
        if (p == BusCount || !input.number(value, busMax(p)) || !input.end()) return Reply::StudioArguments;
        studio_.bus[p] = value;
        return Reply::Updated;
    }
    if (!input.number(ch, mixerChannels) || !ch) return Reply::StudioArguments;
    unsigned slot = 0;
    while (slot < slotCount && tracks_[slot].channel != ch) ++slot;
    if (slot == slotCount) return Reply::TrackRequired;
    auto& track = tracks_[slot];
    auto& lane = studio_.lanes[ch - 1];
    if (kind != 2) {
        if (!input.number(pos, track.cycle) || !pos) return Reply::StudioArguments;
        --pos;
    }
    if (!kind) {
        auto& hit = lane.steps[pos];
        if (input.word("clear") && input.end()) {
            studio_.clear(ch, pos);
            return Reply::Updated;
        }
        if (input.word("note")) {
            if (input.word("off")) value = 128;
            else if (!input.namedNote(value) && !input.number(value, 127)) return Reply::StudioArguments;
            if (!input.end()) return Reply::StudioArguments;
            hit.note = value;
            if (value < 128) {
                track.steps |= uint64_t{1} << pos;
                track.grooveId = 0;
                track.followsKit = false;
                track.pattern = Manual;
            }
        } else if (input.word("shift")) {
            const bool negative = input.take("-");
            if (!negative) input.take("+");
            if (!input.number(value, 49) || !input.end()) return Reply::StudioArguments;
            hit.shift = negative ? 50 - value : 50 + value;
        } else {
            auto* field = input.word("velocity") ? &hit.velocity : input.word("gate") ? &hit.gate :
                          input.word("chance") ? &hit.chance : nullptr;
            if (!field || !input.number(value, 100) || !input.end()) return Reply::StudioArguments;
            *field = value;
        }
        return Reply::Updated;
    }
    unsigned p = 0;
    while (p < ParamCount && !input.word(parameterNames[p])) ++p;
    if (p == ParamCount) return Reply::StudioArguments;
    if (kind == 1 && input.word("off")) value = 255;
    else if (!input.number(value, paramMax(p))) return Reply::StudioArguments;
    if (!input.end()) return Reply::StudioArguments;
    if (kind == 1) return studio_.lock(ch, pos, p, value) ? Reply::Updated : Reply::LocksFull;
    if (p >= Tune) return Reply::StudioArguments;
    lane.patch[p] = value;
    syncControls(slot);
    return Reply::Updated;
}

void Terminal::syncControls(unsigned slot) {
    const auto& track = tracks_[slot];
    if (!track.channel) return;
    auto& voice = voices_[slot];
    const auto& patch = studio_.lanes[track.channel - 1].patch;
    const auto& s = track.synth;
    const auto& fx = effects_[slot];
    const auto& channel = channels_[track.channel - 1];
    const unsigned base[] = {s.tune, s.attack, s.decay, s.tone, s.resonance, s.accent, s.slide,
        unsigned(fx.cutoff + 0.5f), unsigned(fx.drive * 100 + 0.5f), unsigned(fx.tremolo * 100 + 0.5f),
        unsigned(channel.send * 100 + 0.5f), unsigned(channel.level * 100 + 0.5f)};
    static_assert(ParamCount <= 32 && sizeof(base) / sizeof(*base) == ParamCount - Tune);
    for (unsigned i = 0; i < ParamCount; ++i)
        if (!(voice.locked & (1u << i))) voice.values[i] = i < Tune ? patch[i] : base[i - Tune];

    // Resolve locks first, then calculate the steady part of each voice once.
    const auto* v = voice.values;
    const float x = (static_cast<int>(v[Tune]) - 50) * 0.02f;
    voice.tune = 1 + x * (0.693147f + x * (0.240227f + x * (0.055504f + x * (0.009618f + x * 0.001333f))));
    const float decayScale = 1.5f / (0.25f + 0.025f * v[Decay]);
    const auto role = roleFor(slot, track);
    if (role == Kick) {
        voice.decayStep = decayScale * secondsPerFrame_;
    } else if (role < Bass) {
        constexpr float rates[] = {0, 22, 21, 67, 14, 48, 26};
        voice.decayStep = 1 - rates[role] * decayScale / rate_;
        const float corner = 9700 * voice.tune;
        voice.noisePole = corner / (rate_ + corner);
        if (role == ClosedHat || role == OpenHat) {
            constexpr float partials[] = {4253, 6349, 8183};
            for (unsigned i = 0; i < 3; ++i) {
                const float inc = partials[i] * voice.tune * secondsPerFrame_;
                const float rolloff = (0.49f - inc) * 10;
                voice.increment[i] = inc;
                voice.metalGain[i] = inc >= 0.49f ? 0 : rolloff < 1 ? rolloff : 1;
            }
        }
    } else {
        const float decay = role == Bass ? (voice.sound == Acid303 ? 13 : 10) : role == Lead ? 13 : 1.1f;
        voice.decayStep = decay * decayScale / rate_;
        const float scale = voice.sound == Drum808 ? 1200.0f : 4000.0f;
        voice.glideDecay = 1 - scale / (rate_ * v[Slide] + scale);
        voice.sustain = v[Sustain] * 0.01f;
        voice.blend = v[Blend] * 0.01f;
        voice.detune = 1 + 0.00058f * (int(v[Detune]) - 50);
        voice.fm = 0.006f * v[FM];
        voice.width = v[Width] * 0.02f - 1;
    }
    voice.hasEffects = v[Mode] || fx.mode != Off || fx.elapsed < fx.length || fx.drive || fx.tremolo ||
                       (voice.locked & ((1u << Cutoff) | (1u << Drive) | (1u << Tremolo)));
    voice.pan = v[Pan] * 0.02f - 1;
    voice.punch = v[Punch] * 0.01f;
    voice.colorMix = v[Tone] * 0.02f - 1;
    voice.depth = v[Depth] * 0.01f;
    voice.attackStep = v[Attack] ? 500.0f / (rate_ * v[Attack]) : 0;
    voice.modStep = (0.05f + 0.0015f * v[Rate] * v[Rate]) / rate_;
    voice.needsEQ = v[Low] != 50 || v[Mid] != 50 || v[High] != 50 || v[Comp] || v[Duck];
    voice.releaseStep = 1.0f / ((0.003f + 0.00997f * v[Release]) * rate_);
}

bool Terminal::gestureTrack(Input& input, Action& action) {
    for (unsigned role = 0; role < LayerCount; ++role) {
        Input track(input);
        unsigned id;
        if (!track.take(instrumentNames[role]) || !track.attachedNumber(id, mixerChannels) || !id) continue;
        action.layer = static_cast<Layer>(role);
        action.trackId = id;
        input = track;
        return true;
    }
    return false;
}

Reply Terminal::gestureCommand(Input& input) {
    Action track;
    if (!gestureTrack(input, track) || (!input.atSpace() && !input.end())) return Reply::GestureArguments;
    const auto slot = numberedSlot(tracks_, track);
    if (slot == slotCount) return Reply::TrackRequired;
    const bool same = gesture_.mode != GestureMode::Empty && gesture_.slot == slot;
    if (input.end()) {
        if (!same) return Reply::GestureEmpty;
        switch (gesture_.mode) {
            case GestureMode::Armed: return Reply::GestureArmed;
            case GestureMode::Recording: return Reply::GestureRecording;
            case GestureMode::Queued: return Reply::GestureQueued;
            case GestureMode::Playing: return gesture_.restart ? Reply::GestureQueued : Reply::GesturePlaying;
            default: return Reply::GestureReady;
        }
    }
    if (input.word("rec")) {
        unsigned bars;
        if (!input.number(bars, Gesture::capacity / stepsPerBar) || !bars || !input.end())
            return Reply::GestureArguments;
        if (!running_ || paused_ || stopped_) return Reply::TrackRequired;
        gesture_ = {};
        gesture_.slot = static_cast<uint8_t>(slot);
        gesture_.length = static_cast<uint8_t>(bars * stepsPerBar);
        gesture_.mode = GestureMode::Armed;
        return Reply::GestureArmed;
    }
    if (input.word("off")) {
        if (!input.end()) return Reply::GestureArguments;
        if (!same) return Reply::GestureEmpty;
        haltGesture();
        return gesture_.mode == GestureMode::Empty ? Reply::GestureEmpty : Reply::GestureReady;
    }
    if (input.word("clear")) {
        if (!input.end()) return Reply::GestureArguments;
        if (!same) return Reply::GestureEmpty;
        gesture_ = {};
        return Reply::GestureEmpty;
    }
    if (input.word("play")) {
        if (!input.end()) return Reply::GestureArguments;
        if (!same || gesture_.mode == GestureMode::Armed || gesture_.mode == GestureMode::Recording)
            return Reply::GestureEmpty;
        if (!running_ || paused_ || stopped_) return Reply::TrackRequired;
        if (gesture_.mode == GestureMode::Playing) gesture_.restart = true;
        else gesture_.mode = GestureMode::Queued;
        return Reply::GestureQueued;
    }
    return Reply::GestureArguments;
}

uint8_t Terminal::gestureValue(unsigned param) const {
    const auto slot = gesture_.slot;
    if (param == 2) return static_cast<uint8_t>(effects_[slot].target);
    const auto& ch = channels_[tracks_[slot].channel - 1];
    return static_cast<uint8_t>((param == 0 ? ch.level : ch.send) * 100 + 0.5f);
}

void Terminal::captureGesture(unsigned slot, TrackOp op) {
    if (gesture_.slot != slot ||
        (gesture_.mode != GestureMode::Recording && gesture_.mode != GestureMode::Playing)) return;
    const unsigned p = gestureParam(op);
    if (p == Gesture::params) return;
    if (gesture_.mode == GestureMode::Playing) gesture_.overridden |= 1u << p;
    else if (!paused_ && step_ - gesture_.start < gesture_.length) {
        const auto pos = step_ - gesture_.start;
        gesture_.points[pos][p] = gestureValue(p);
        gesture_.recorded |= 1u << p;
        if (!pos && p == 2) gesture_.initialFilter = effects_[slot].mode;
    }
}

void Terminal::haltGesture() {
    if (gesture_.mode == GestureMode::Armed || gesture_.mode == GestureMode::Recording) gesture_ = {};
    else if (gesture_.mode != GestureMode::Empty) {
        gesture_.mode = GestureMode::Ready;
        gesture_.restart = false;
    }
}

void Terminal::gestureStep() {
    if (gesture_.mode == GestureMode::Empty || gesture_.mode == GestureMode::Ready) return;
    if (!tracks_[gesture_.slot].enabled) {
        gesture_ = {};
        return;
    }
    if (gesture_.mode == GestureMode::Armed || gesture_.mode == GestureMode::Queued) {
        if (step_ % stepsPerBar) return;
        gesture_.start = step_;
        if (gesture_.mode == GestureMode::Armed) {
            for (auto& row : gesture_.points) for (auto& point : row) point = Gesture::absent;
            for (unsigned p = 0; p < Gesture::params; ++p) gesture_.points[0][p] = gestureValue(p);
            gesture_.initialFilter = effects_[gesture_.slot].mode;
            gesture_.mode = GestureMode::Recording;
            return;
        }
        gesture_.overridden = 0;
        gesture_.mode = GestureMode::Playing;
    }

    if (gesture_.restart && step_ % stepsPerBar == 0) {
        gesture_.start = step_;
        gesture_.overridden = 0;
        gesture_.restart = false;
    }
    const auto position = step_ - gesture_.start;
    if (gesture_.mode == GestureMode::Recording) {
        if (position >= gesture_.length) {
            if (gesture_.recorded) gesture_.mode = GestureMode::Ready;
            else gesture_ = {};
        }
        return;
    }
    const auto phase = position % gesture_.length;
    const auto& row = gesture_.points[phase];
    const auto slot = gesture_.slot;
    auto& ch = channels_[tracks_[slot].channel - 1];
    bool changed = false;
    for (unsigned p = 0; p < Gesture::params; ++p) {
        if (row[p] == Gesture::absent || !((gesture_.recorded & ~gesture_.overridden) & (1u << p))) continue;
        if (undo_.slot == slot && gestureParam(undo_.op) == p) undo_.slot = slotCount;
        if (p == 0) ch.level = row[p] * 0.01f;
        else if (p == 1) ch.send = row[p] * 0.01f;
        else {
            EffectEdit fx;
            fx.cutoff = row[p];
            if (!phase) fx.mode = gesture_.initialFilter;
            editEffects(slot, fx);
        }
        changed = true;
    }
    if (changed) syncControls(slot);
}

#ifndef __wasm__
Terminal::TakeResult Terminal::importTake(const uint8_t* bytes, unsigned length) {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    // Paused voices keep their cursor and envelope; replacing the sample there
    // would jump to the new waveform on resume. An explicit stop clears them.
    if (paused_ || status().running || sampler_.recording()) return TakeResult::Busy;
    return sampler_.readTakeWav(bytes, length) ? TakeResult::Ok : TakeResult::Invalid;
}

Terminal::TakeResult Terminal::importTakePlan(const uint8_t* bytes,unsigned length,Sampler::TakePlan crop) {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    if (paused_ || status().running || sampler_.recording()) return TakeResult::Busy;
    return sampler_.readTakePlanWav(bytes,length,crop) ? TakeResult::Ok : TakeResult::Invalid;
}

Terminal::TakeResult Terminal::exportTake(uint8_t* bytes, unsigned length) const {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    if (paused_ || status().running) return TakeResult::Busy;
    if (!sampler_.usingTake()) return TakeResult::Incomplete;
    return sampler_.writeTakeWav(bytes, length) ? TakeResult::Ok : TakeResult::Invalid;
}

#if defined(SEED_RTOS_TAKE_PROBE) || !defined(ARDUINO)
Terminal::TakeResult Terminal::inspectSampleRoutes(SampleRoutes& output) const {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    SampleRoutes routes{};
    routes.source=sampler_.recording() ? SampleRoutes::Source::Capture :
                  sampler_.usingTake() ? SampleRoutes::Source::Take : SampleRoutes::Source::Builtin;
    for (unsigned slot=0;slot<slotCount;++slot) {
        const auto& track=tracks_[slot];
        if (!track.channel) continue;
        const auto& patch=studio_.lanes[track.channel-1].patch;
        auto& row=routes.rows[track.channel-1];
        row.instrument=uint8_t(roleFor(slot,track)+1);
        row.id=uint8_t(track.id);
        row.osc=patch[Osc];
        row.width=patch[Width];
        row.cycle=uint8_t(track.cycle);
    }
    for (unsigned i=0;i<studio_.count;++i) {
        const auto& lock=studio_.locks[i];
        if (!lock.channel || lock.channel>mixerChannels) continue;
        auto& row=routes.rows[lock.channel-1];
        if (!row.instrument) continue;
        if (lock.param==Osc || lock.param==Width) {
            if (lock.param==Osc) ++row.oscLocks;
            else ++row.positionLocks;
            if (lock.step<32) row.blockedLow|=uint32_t(1)<<lock.step;
            else if (lock.step<64) row.blockedHigh|=uint32_t(1)<<(lock.step-32);
        }
    }
    if (!routes.valid()) return TakeResult::Invalid;
    output=routes;
    return TakeResult::Ok;
}
#endif

Terminal::TakeResult Terminal::inspectTake(Sampler::TakeStats& stats) const {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    if (paused_ || status().running) return TakeResult::Busy;
    return sampler_.inspectTake(stats) ? TakeResult::Ok : TakeResult::Incomplete;
}

Terminal::TakeResult Terminal::inspectTakeEnvelope(Sampler::TakeEnvelope& envelope) const {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    if (paused_ || status().running) return TakeResult::Busy;
    return sampler_.inspectEnvelope(envelope) ? TakeResult::Ok : TakeResult::Incomplete;
}

Terminal::TakeResult Terminal::inspectWaveform(Sampler::Waveform& waveform, unsigned start, unsigned end) const {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    if (paused_ || status().running) return TakeResult::Busy;
    if (start >= end || end > Sampler::size) return TakeResult::Invalid;
    return sampler_.inspectWaveform(waveform, start, end) ? TakeResult::Ok : TakeResult::Incomplete;
}

Terminal::TakeResult Terminal::inspectCutPoints(Sampler::CutPoints& points, unsigned start, unsigned end, unsigned radius) const {
    if (rate_ != Sampler::wavRate) return TakeResult::WrongRate;
    if (paused_ || status().running) return TakeResult::Busy;
    if (start >= end || end > Sampler::size || radius > Sampler::CutPoints::maxRadius) return TakeResult::Invalid;
    return sampler_.inspectCutPoints(points, start, end, radius) ? TakeResult::Ok : TakeResult::Incomplete;
}
#endif

Reply Terminal::submit(const char* line) {
    unsigned length = 0;
    while (line[length]) {
        if (++length == lineCapacity) return Reply::LineTooLong;
    }

    Input input(line);
#ifndef __wasm__
    if (input.word("map")) return rhythmCommand(input, 0);
    if (input.word("rhythm")) return rhythmCommand(input, 1);
    if (input.word("answer")) return rhythmCommand(input, 2);
    if (input.word("sample")) {
        // Paused voices retain their cursors; edit only after transport is
        // quiescent or explicitly stopped. Capture/builtin retain their
        // existing behavior.
        const auto editable = [&] { return !paused_ && !status().running; };
#if defined(SEED_RTOS_TAKE_PROBE) || !defined(ARDUINO)
        // Route-position draft carries expected channel identity and mode.
        // Validate at actual owner execution, not merely UI snapshot; never
        // overwrite an existing Osc or Width lock on the requested step.
        if (input.word("routepos")) {
            unsigned ch,step,width,osc,id,instrument;
            if (!input.number(ch,mixerChannels) || !ch || !input.number(step,64) ||
                !input.number(width,100) || !input.number(osc,7) || (osc!=6 && osc!=7) ||
                !input.number(id,mixerChannels) || !input.number(instrument,LayerCount) ||
                instrument<Bass+1 || !input.end()) return Reply::StudioArguments;
            unsigned slot=0;
            while (slot<slotCount && tracks_[slot].channel!=ch) ++slot;
            if (slot==slotCount) return Reply::TrackRequired;
            const auto& track=tracks_[slot];
            auto& lane=studio_.lanes[ch-1];
            if (track.id!=id || roleFor(slot,track)+1u!=instrument || lane.patch[Osc]!=osc || step>track.cycle)
                return Reply::StudioArguments;
            if (step) {
                for (unsigned i=0;i<studio_.count;++i) {
                    const auto& lock=studio_.locks[i];
                    if (lock.channel==ch && lock.step==step-1 && (lock.param==Osc || lock.param==Width))
                        return Reply::StudioArguments;
                }
                return studio_.lock(ch,step-1,Width,width) ? Reply::Updated : Reply::LocksFull;
            }
            lane.patch[Width]=width;
            syncControls(slot);
            return Reply::Updated;
        } else if (input.word("routemap")) {
            // Atomic within one audio-owner command: parse and preflight the
            // entire map, then append only verified new Width locks. Base
            // width and cycle are additional stale-snapshot guards.
            unsigned ch,osc,id,instrument,cycle,base;
            if (!input.number(ch,mixerChannels) || !ch || !input.number(osc,7) || (osc!=6 && osc!=7) ||
                !input.number(id,mixerChannels) || !input.number(instrument,LayerCount) || instrument<Bass+1 ||
                !input.number(cycle,64) || !cycle || !input.number(base,100)) return Reply::StudioArguments;
            struct Position { uint8_t step,width; };
            Position positions[SampleRoutes::mapCapacity]{};
            unsigned count=0, additions=0;
            while (!input.end()) {
                unsigned step,width;
                if (count==SampleRoutes::mapCapacity || !input.number(step,cycle) || !input.number(width,100))
                    return Reply::StudioArguments;
                for (unsigned i=0;i<count;++i) if (positions[i].step==step) return Reply::StudioArguments;
                positions[count++]={uint8_t(step),uint8_t(width)};
                additions+=step!=0;
            }
            if (!count) return Reply::StudioArguments;
            unsigned slot=0;
            while (slot<slotCount && tracks_[slot].channel!=ch) ++slot;
            if (slot==slotCount) return Reply::TrackRequired;
            const auto& track=tracks_[slot];
            auto& lane=studio_.lanes[ch-1];
            if (track.id!=id || roleFor(slot,track)+1u!=instrument || track.cycle!=cycle ||
                lane.patch[Osc]!=osc || lane.patch[Width]!=base) return Reply::StudioArguments;
            for (unsigned i=0;i<studio_.count;++i) {
                const auto& lock=studio_.locks[i];
                if (lock.channel!=ch || (lock.param!=Osc && lock.param!=Width)) continue;
                for (unsigned j=0;j<count;++j)
                    if (positions[j].step && positions[j].step-1u==lock.step) return Reply::StudioArguments;
            }
            if (additions>StudioData::capacity-studio_.count) return Reply::LocksFull;
            bool changedBase=false;
            for (unsigned i=0;i<count;++i) {
                const auto p=positions[i];
                if (!p.step) { lane.patch[Width]=p.width;changedBase=true; }
                else studio_.locks[studio_.count++]={uint8_t(ch),uint8_t(p.step-1),uint8_t(Width),p.width};
            }
            if (changedBase) syncControls(slot);
            return Reply::Updated;
        } else
#endif
        if (input.word("builtin")) {
            if (!input.end()) return Reply::StudioArguments;
            sampler_.builtin();
        } else if (input.word("capture")) {
            if (!input.end() || !status().running) return Reply::StudioArguments;
            sampler_.record();
        } else if (input.word("reverse")) {
            if (!input.end() || !editable() || !sampler_.reverseTake()) return Reply::StudioArguments;
        } else if (input.word("rotate")) {
            const bool negative = input.take("-");
            if (!negative) input.take("+");
            unsigned frames;
            if (!input.number(frames, Sampler::size - 1) || !input.end() || !editable() ||
                !sampler_.rotateTake(negative ? -int(frames) : int(frames))) return Reply::StudioArguments;
        } else if (input.word("trim")) {
            if (!input.end() || !editable() || !sampler_.trimTake()) return Reply::StudioArguments;
        } else if (input.word("normalize")) {
            unsigned percent = 80;
            if (!input.end() && (!input.number(percent, 100) || !percent || !input.end())) return Reply::StudioArguments;
            if (!editable() || !sampler_.normalizeTake(percent)) return Reply::StudioArguments;
        } else if (input.word("fade")) {
            unsigned inFrames, outFrames;
            if (!input.number(inFrames, Sampler::size) || !input.number(outFrames, Sampler::size) ||
                !input.end() || !editable() || !sampler_.fadeTake(inFrames, outFrames)) return Reply::StudioArguments;
        } else if (input.word("crop")) {
            unsigned start, end, fadeFrames = 0;
            if (!input.number(start, Sampler::size) || !input.number(end, Sampler::size) ||
                (!input.end() && (!input.number(fadeFrames, Sampler::size) || !input.end())) ||
                !editable() || !sampler_.cropTake(start, end, fadeFrames)) return Reply::StudioArguments;
        } else if (input.word("loop")) {
            unsigned start, end, crossfade = 0;
            if (!input.number(start, Sampler::size) || !input.number(end, Sampler::size) ||
                (!input.end() && (!input.number(crossfade, Sampler::size) || !input.end())) ||
                !editable() || !sampler_.loopTake(start, end, crossfade)) return Reply::StudioArguments;
        } else return Reply::StudioArguments;
        return Reply::Updated;
    }
#endif
    if (input.word("undo")) return input.end() ? undoLiveEdit() : Reply::Syntax;
    if (input.word("hit")) return studioCommand(input, 0);
    if (input.word("lock")) return studioCommand(input, 1);
    if (input.word("patch")) return studioCommand(input, 2);
    if (input.word("bus")) return studioCommand(input, 3);
    if (input.word("gesture")) return gestureCommand(input);
    if (input.word("preset")) {
        if (input.word("empty")) {
            if (!input.end()) return Reply::PresetArguments;
            resetSession();
            stopped_ = false;
            return Reply::SessionReset;
        }
        const unsigned id = input.word("acid") ? 1 : input.word("house") ? 2 : input.word("dusk") ? 3 : 0;
        if (!id || !input.end()) return Reply::PresetArguments;
        return startPreset(id);
    }
    return submitLine(line);
}

void Terminal::resetSession() {
    borrowedAtStep_ = 0;
    gesture_ = {};
    queued_ = 0;
    stop();
    clearStudio();
    for (auto& track : tracks_) track = Track{};
    for (auto& voice : voices_) voice = Voice{};
    for (auto& channel : channels_) channel = Channel{};
    for (auto& fx : effects_) fx = Effects{};
    effects_[Kick] = Effects{40, 40, 0, 40, 0, 0, 0, 0, Lowpass};
    for (auto& cue : performance_) cue = Performance{};
    for (auto& chain : sidechains_) chain = Sidechain{};
    refreshRouting();
    for (auto& groove : grooves_) groove = GrooveRecipe{};
    defaultGroove_ = grooves_[0] = makeGroove({});
    progression_ = Progression{};
    drone_.silence();
    extraDrone_.silence();
    droneMuted_ = extraDroneMuted_ = droneParked_ = extraDroneParked_ = false;
    numberedDrone_ = extraDroneConfigured_ = false;
    droneTransport_ = extraDroneTransport_ = Active;
    droneGain_ = extraDroneGain_ = numberedDroneLevel_ = extraDroneLevel_ = 1;
    savedDroneSlots_[0] = savedDroneSlots_[1] = 0;
    sessionPattern_ = FirstNumbered;
    kit_ = Inherit;
    tonic_ = transpose_ = 0;
    scale_ = SessionScale::Off;
    masterLevel_ = 1;
    sendLevel_ = 0.75f;
    delayFeedback_ = 0.25f;
    delayMilliseconds_ = 120;
    softClip_ = false;
    bpm_ = 130;
    noise_ = 1;
    keyAnalysis_ = KeyAnalysis(rate_);
}

Reply Terminal::startPreset(unsigned id) {
    // Assemble the complete arrangement while stopped, before triggering beat one.
    resetSession();
    submitLine("vol 75; clip soft");
    if (id == 1) {
        submitLine("tempo 136; chords am am f g; kick1 808 techno4; closed_hat1 808 techno4; clap1 808 techno4; bass1 303 techno4");
        submitLine("bass1 accent 85; bass1 slide 64; bass1 drive 28; bass1 send 18; clap1 level 62");
    } else if (id == 2) {
        submitLine("tempo 124; chords dm bb f c; kick1 808 house2; clap1 808 house2; closed_hat1 808 house2; open_hat1 808 house2; bass1 808 house2; pad1 triangle house1");
        submitLine("pad1 level 65; pad1 send 25; open_hat1 level 45; closed_hat1 level 70");
    } else {
        submitLine("tempo 92; chords cm ab eb bb; pad1 sine house1; lead1 triangle house4; shaker1 808 house2");
        submitLine("lead1 send 45; lead1 level 90; shaker1 level 55; pad1 drive 72; lead1 drive 45; pad1 send 30; vol 88");
        submitLine("drone1 additive dark root c2 voices 4 space 65");
    }
    play();
    return Reply::PresetStarted;
}

Reply Terminal::borrowRhythm(const char* track, const SceneRhythm& rhythm) {
    if (!rhythm.instrument || !rhythm.cycle || rhythm.cycle > 64 ||
        (rhythm.cycle < 64 && (rhythm.steps() >> rhythm.cycle))) return Reply::LayerArguments;
    return submitLine(track, &rhythm);
}

Reply Terminal::submitLine(const char* line, const SceneRhythm* rhythm) {
    Input input(line);
    if (input.end()) return rhythm ? Reply::LayerArguments : Reply::Empty;
    if (!defaultGroove_.defined) {
        defaultGroove_ = makeGroove({});
        grooves_[0] = defaultGroove_;
    }
    if (!rhythm) {
        Input shell(input);
        const bool named = shell.word("littleseed");
        if (shell.helpFlag()) return Reply::Help;
        if (named && shell.word("start") && shell.end()) return Reply::SessionReady;
        Input clear(input);
        if ((clear.word("clear") || clear.word("cls")) && clear.end()) return Reply::Cleared;
        if (input.word("help")) {
            if (lookupHelp(line) != noHelp) return Reply::Help;
            return input.take("(") && input.take(")") && input.end() ? Reply::Help : Reply::Syntax;
        }
        if (input.word("tracks") || input.word("mix")) return input.end() ? Reply::Tracks : Reply::Syntax;
        if (input.word("grooves")) return input.end() ? Reply::Grooves : Reply::Syntax;
        if (input.word("pause")) {
            if (!input.noArguments()) return Reply::Syntax;
            if (!running_ && !drone_.active() && !extraDrone_.active()) return Reply::Stopped;
            paused_ = true;
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
            midiNotes_.releaseAll();
#endif
            return Reply::Paused;
        }
        if (input.word("play")) {
            if (!input.noArguments()) return Reply::Syntax;
            return play();
        }
        if (input.word("stop")) {
            const bool legacy = !input.end();
            if (!input.noArguments()) return Reply::Syntax;
            stop();
            if (legacy) {
                // The original stop() command cleared the session.
                gesture_ = {};
                clearStudio();
                for (auto& track : tracks_) track = Track{};
                refreshRouting();
                for (auto& cue : performance_) cue = Performance{};
                drone_.silence();
                numberedDrone_ = false;
                extraDrone_.silence();
                extraDroneConfigured_ = extraDroneMuted_ = extraDroneParked_ = false;
                extraDroneTransport_ = Active;
                droneTransport_ = Active;
                droneMuted_ = droneParked_ = stopped_ = false;
            }
            return Reply::Stopped;
        }
        if (input.word("analyze")) {
            const bool legacy = input.take("(");
            const bool freeze = input.word("stop");
            if ((legacy && !input.take(")")) || !input.end()) return Reply::AnalysisArguments;
            if (freeze) {
                keyAnalysis_.freeze();
                droneWaiting_[0] = droneWaiting_[1] = false;
                return Reply::AnalysisFrozen;
            }
            keyAnalysis_.start();
            return Reply::Analyzing;
        }
        if (input.word("drone1")) return submitNumberedDrone(input, false);
        if (input.word("drone2")) return submitNumberedDrone(input, true);
        Input inspect = input;
        if (readLayer(inspect) < LayerCount && inspect.end()) return Reply::TrackRequired;
        Input droneInput = input;
        const Reply droneReply = submitDrone(droneInput);
        if (droneReply != Reply::Empty) return droneReply;

    }
    return submitArrangement(input, rhythm);
}

// Keep the action and staged-track arrays out of simple help, transport and
// inspection commands, including when built with link-time optimization.
[[gnu::noinline]] Reply Terminal::submitArrangement(Input input, const SceneRhythm* rhythm) {
    Action actions[queueCapacity]{};
    unsigned count = 0;
    bool atBar = false;
    do {
        if (count == queueCapacity) return Reply::QueueFull;
        auto& action = actions[count++];
        if (const unsigned id = rhythm ? 0 : readGrooveId(input)) {
            action.trackId = id;
            if (input.word("del")) {
                action.kind = Kind::GrooveDelete;
                if (id == 1) action.recipe = defaultGroove_;
            } else {
                if (!input.word("set") || !readGrooveFamily(input, action.first)) return Reply::GrooveArguments;
                readVariation(input, action.second);
                if (input.word("seed") && !input.number(action.targets, 999999999)) return Reply::GrooveArguments;
                action.kind = Kind::Groove;
                action.recipe = makeGroove({static_cast<Pattern>(action.first), static_cast<Variation>(action.second), action.targets});
            }
            if (!input.atCommandEnd()) return Reply::GrooveArguments;
            atBar = true;
            continue;
        }
        Input numbered(input);
        bool hasNumberedId = false;
        for (unsigned role = 0; role < LayerCount; ++role) {
            Input candidate(input);
            if (!candidate.take(instrumentNames[role])) continue;
            unsigned id;
            if (!candidate.attachedNumber(id, mixerChannels) || !id) continue;
            action.layer = static_cast<Layer>(role);
            action.trackId = id;
            numbered = candidate;
            hasNumberedId = true;
            break;
        }
        if (hasNumberedId) {
            action.kind = Kind::Numbered;
            if (rhythm) {
                if (!numbered.end() || rhythm->instrument != action.layer + 1u) return Reply::LayerArguments;
                action.trackOp = TrackOp::BorrowRhythm;
                action.track.steps = rhythm->steps();
                action.track.cycle = rhythm->cycle;
            } else if (!parseNumbered(numbered, action)) return Reply::LayerArguments;
            input = numbered;
            atBar |= action.trackOp == TrackOp::Launch || action.trackOp == TrackOp::Follow ||
                     action.trackOp == TrackOp::BorrowRhythm;
            continue;
        }
        if (rhythm) return Reply::LayerArguments;
        const bool filter = input.word("filter");
        if (filter || input.word("fx")) {
            action.kind = filter ? Kind::Filter : Kind::Effects;
            if (!parseEffects(input, action)) return Reply::EffectArguments;
        } else if (input.word("tempo")) {
            action.kind = Kind::Tempo;
            const bool call = input.take("(");
            if ((call && input.word("beats_per_minute") && !input.take("=")) ||
                !input.number(action.first, 240) || action.first < 40 || (call && !input.take(")"))) return Reply::TempoArguments;
            atBar = true;
        } else if (input.word("vol")) {
            const bool up = input.word("up");
            const bool down = !up && input.word("down");
            unsigned level;
            if (!input.number(level, 100) || ((up || down) && !level)) return Reply::MixerArguments;
            action.kind = Kind::Master;
            if (up || down) action.semitones = down ? -static_cast<int>(level) : static_cast<int>(level);
            else action.level = static_cast<int>(level);
        } else if (input.word("clip")) {
            action.kind = Kind::Master;
            if (input.word("hard")) action.second = 1;
            else if (input.word("soft")) action.second = 2;
            else return Reply::MixerArguments;
        } else if (input.word("kit")) {
            const auto pattern = readNumberedPattern(input);
            if (pattern != Default) {
                action.kind = Kind::SessionPattern;
                action.first = pattern;
                atBar = true;
                continue;
            }
            action.kind = Kind::Kit;
            if (!input.take("(")) return Reply::KitArguments;
            if (input.word("808")) action.first = Drum808;
            else if (input.word("303")) action.first = Acid303;
            else return Reply::KitArguments;
            if (!input.take(")")) return Reply::KitArguments;
            atBar = true;
        } else if (input.word("groove")) {
            action.kind = Kind::Groove;
            if (!parseGroove(input, action)) return Reply::GrooveArguments;
            action.trackId = 1;
            action.recipe = makeGroove({static_cast<Pattern>(action.first), static_cast<Variation>(action.second), action.targets});
            atBar = true;
        } else if (input.word("chords")) {
            action.kind = Kind::Chords;
            auto& plan = action.progression;
            if (!input.word("off")) {
                do {
                    unsigned root;
                    if (plan.count == 8 || !input.pitchClass(root)) return Reply::ChordArguments;
                    plan.chords[plan.count++] = 1 + root + (input.minorSuffix() ? 12 : 0);
                    if (!input.atCommandEnd() && !input.atSpace()) return Reply::ChordArguments;
                } while (!input.atCommandEnd());
            }
            if (!input.atCommandEnd()) return Reply::ChordArguments;
            atBar = true;
        } else if (input.word("key")) {
            action.kind = Kind::Key;
            if (!parseKey(input, action)) return Reply::KeyArguments;
            atBar = true;
        } else if (input.word("transpose")) {
            action.kind = Kind::Transpose;
            unsigned semitones;
            if (!input.take("(") || (input.word("semitones") && !input.take("="))) return Reply::TransposeArguments;
            const bool negative = input.take("-");
            if (!negative) input.take("+");
            if (!input.number(semitones, 24) || !input.take(")")) return Reply::TransposeArguments;
            action.semitones = negative ? -static_cast<int>(semitones) : static_cast<int>(semitones);
            atBar = true;
        } else {
            const char* const cues[] = {"mute", "fade", "fade_out", "fade_in", "return"};
            unsigned cue = 0;
            while (cue < sizeof(cues) / sizeof(*cues) && !input.word(cues[cue])) ++cue;
            if (cue < sizeof(cues) / sizeof(*cues)) {
                action.kind = static_cast<Kind>(static_cast<unsigned>(Kind::Mute) + cue);
                if (!parsePerformance(input, action)) return Reply::PerformanceArguments;
                continue;
            }
            const char* const commands[] = {"mixer", "master", "send_master", "send", "sidechain"};
            unsigned routing = 0;
            while (routing < sizeof(commands) / sizeof(*commands) && !input.word(commands[routing])) ++routing;
            if (routing < sizeof(commands) / sizeof(*commands)) {
                action.kind = static_cast<Kind>(static_cast<unsigned>(Kind::Mixer) + routing);
                if (!parseRouting(input, action)) return Reply::MixerArguments;
                continue;
            }
            const unsigned layer = readLayer(input);
            if (layer == LayerCount) return Reply::Syntax;
            action.layer = static_cast<Layer>(layer);
            if (input.take(".")) {
                const bool cutoff = input.word("cutoff");
                if (!cutoff && !input.word("fx")) {
                    if (!parseTrackShortcut(input, action)) return Reply::Syntax;
                    atBar = true;
                    continue;
                }
                action.kind = cutoff ? Kind::Filter : Kind::Effects;
                action.targets = 1u << layer;
                if (!parseEffects(input, action, cutoff)) {
                    return cutoff ? Reply::CutoffArguments : Reply::EffectArguments;
                }
                action.legacyBeat = cutoff && layer == Kick && action.effects.seconds != 0;
            } else {
                if (!parseTrack(input, action)) return layer == Kick ? Reply::KickArguments : Reply::LayerArguments;
                atBar |= !action.legacyBeat;
            }
        }
    } while (input.separator());
    if (!input.end()) return Reply::Syntax;
    if (count == 1 && (actions[0].kind == Kind::Master || actions[0].kind == Kind::SendMaster)) {
        applyRouting(actions[0]);
        return Reply::Updated;
    }
    // A single performance edit targets the currently sounding part, not
    // the staged arrangement. It does not consume a slot in the bar queue.
    const auto& first = actions[0];
    const bool liveNumbered = count == 1 && running_ && first.kind == Kind::Numbered &&
                              !atBar && first.trackOp != TrackOp::Delete;
    if (liveNumbered) {
        bool useCurrent = true;
        if (first.trackOp == TrackOp::Step) {
            // Bar changes retain their ordering. A legacy beat queue can
            // replace a pattern too, unlike a queue of filter sweeps alone.
            useCurrent = !queueAtBar_;
            for (unsigned i = 0; useCurrent && i < queued_; ++i) {
                const auto& pending = queue_[i];
                useCurrent = pending.kind != Kind::Track && pending.kind != Kind::SessionPattern &&
                             pending.kind != Kind::Groove && pending.kind != Kind::GrooveDelete &&
                             !(pending.kind == Kind::Numbered && (pending.trackOp == TrackOp::Launch ||
                               pending.trackOp == TrackOp::Follow || pending.trackOp == TrackOp::Step ||
                               pending.trackOp == TrackOp::BorrowRhythm ||
                               pending.trackOp == TrackOp::Delete));
            }
        }
        if (useCurrent) {
            const auto slot = numberedSlot(tracks_, first);
            if (slot != slotCount) {
                if (first.trackOp == TrackOp::Step && first.first > tracks_[slot].cycle) return Reply::LayerArguments;
                rememberLiveEdit(slot, first.trackOp);
                if (!editNumbered(tracks_, first, sessionPattern_, grooves_, true)) return Reply::LayerArguments;
                syncControls(slot);
                captureGesture(slot, first.trackOp);
                return Reply::Updated;
            }
        }
    }
    if (count > queueCapacity - queued_) return Reply::QueueFull;

    Track staged[slotCount];
    for (unsigned layer = 0; layer < slotCount; ++layer) staged[layer] = tracks_[layer];
    GrooveRecipe stagedGrooves[grooveCount];
    for (unsigned i = 0; i < grooveCount; ++i) stagedGrooves[i] = grooves_[i];
    Pattern sessionPattern = sessionPattern_;
    bool needsKick = false;
    for (unsigned i = 0; i < queued_ + count; ++i) {
        const auto& action = i < queued_ ? queue_[i] : actions[i - queued_];
        if (action.kind == Kind::Groove || action.kind == Kind::GrooveDelete) {
            if (action.kind == Kind::GrooveDelete && !stagedGrooves[action.trackId - 1].defined) return Reply::GrooveUnavailable;
            if (!changeGroove(stagedGrooves, staged, action, false)) return Reply::GroovePartUnavailable;
        }
        if (action.kind == Kind::SessionPattern) {
            sessionPattern = static_cast<Pattern>(action.first);
            useSessionPattern(staged, sessionPattern, step_);
        }
        if (action.kind == Kind::Numbered) {
            if (const unsigned id = action.track.grooveId) {
                const auto& recipe = stagedGrooves[id - 1];
                if (!recipe.defined) return Reply::GrooveUnavailable;
                if (!recipe.steps[action.layer]) return Reply::GroovePartUnavailable;
            }
            if (!editNumbered(staged, action, sessionPattern, stagedGrooves, false)) {
                return action.trackOp == TrackOp::Launch ? Reply::ChannelUnavailable :
                       action.trackOp == TrackOp::Step ? Reply::LayerArguments : Reply::TrackRequired;
            }
        }
        if (action.kind == Kind::Track) {
            if (action.track.pattern == Groove && !stagedGrooves[0].steps[action.layer]) return Reply::GroovePartUnavailable;
            if (!editTrack(staged, action, step_, stagedGrooves[0])) return Reply::ChannelUnavailable;
            const auto& track = staged[action.layer];
            if (track.cycle < 64 && track.steps >> track.cycle) return Reply::LayerArguments;
        }
        if (action.kind == Kind::Send && !action.first && action.targets != (1u << slotCount) - 1) {
            for (unsigned layer = 0; layer < slotCount; ++layer) {
                if ((action.targets & (1u << layer)) && !staged[layer].channel) return Reply::MixerArguments;
            }
        }
        if (i >= queued_ && action.kind == Kind::Filter && action.legacyBeat) needsKick = true;
    }
    if (needsKick && !staged[Kick].enabled) return Reply::NeedsKick;

    for (unsigned i = 0; i < count; ++i) queue_[queued_++] = actions[i];
    queueAtBar_ |= atBar;
    if (running_) {
        if (!paused_) return queueAtBar_ ? Reply::QueuedBar : Reply::Queued;
        for (unsigned i = 0; i < queued_; ++i)
            if (queue_[i].kind == Kind::Numbered && queue_[i].trackOp == TrackOp::BorrowRhythm)
                return Reply::QueuedBar;
    }

    applyQueued();
    if (stopped_ || paused_ || rhythm) return Reply::Updated;
    for (const auto& track : tracks_) running_ |= track.enabled;
    if (!running_) return Reply::Updated;
    triggerStep();
    return Reply::Started;
}

void Terminal::rememberLiveEdit(unsigned slot, TrackOp op) {
    const auto& track = tracks_[slot];
    const auto& channel = channels_[track.channel - 1];
    const auto& fx = effects_[slot];
    undo_.slot = slotCount;
    switch (op) {
        case TrackOp::Level: undo_.value = channel.level; break;
        case TrackOp::Send: undo_.value = channel.send; break;
        case TrackOp::Cutoff:
            // Changing the target during a time-based sweep stops that sweep.
            // Do not pretend undo can restore the elapsed audio history.
            if (fx.elapsed < fx.length) return;
            undo_.value = static_cast<float>(fx.target);
            undo_.filter = fx.mode;
            break;
        case TrackOp::Step:
            undo_.steps = track.steps;
            undo_.grooveId = track.grooveId;
            undo_.pattern = track.pattern;
            undo_.followsKit = track.followsKit;
            break;
        default: return;
    }
    undo_.slot = slot;
    undo_.op = op;
}

Reply Terminal::undoLiveEdit() {
    const auto slot = undo_.slot;
    if (slot == slotCount) return Reply::NoLiveEdit;
    undo_.slot = slotCount;
    auto& track = tracks_[slot];
    auto& channel = channels_[track.channel - 1];
    switch (undo_.op) {
        case TrackOp::Level: channel.level = undo_.value; break;
        case TrackOp::Send: channel.send = undo_.value; break;
        case TrackOp::Cutoff: {
            EffectEdit effect;
            effect.cutoff = static_cast<int>(undo_.value);
            effect.mode = undo_.filter;
            editEffects(slot, effect);
            break;
        }
        case TrackOp::Step:
            track.steps = undo_.steps;
            track.pattern = undo_.pattern;
            track.grooveId = undo_.grooveId;
            track.followsKit = undo_.followsKit;
            onsetDelay_[slot] = earlyDelay_[slot] = 0;
            break;
        default: return Reply::NoLiveEdit;
    }
    syncControls(slot);
    captureGesture(slot, undo_.op);
    return Reply::LiveEditUndone;
}

void Terminal::applyQueued() {
    if (queued_) undo_.slot = slotCount;
    for (unsigned i = 0; i < queued_; ++i) {
        const auto& action = queue_[i];
        switch (action.kind) {
            case Kind::Numbered:
                editNumbered(tracks_, action, sessionPattern_, grooves_, true);
                break;
            case Kind::SessionPattern:
                sessionPattern_ = static_cast<Pattern>(action.first);
                useSessionPattern(tracks_, sessionPattern_, step_);
                for (unsigned slot = 0; slot < slotCount; ++slot)
                    if (tracks_[slot].followsKit) onsetDelay_[slot] = earlyDelay_[slot] = 0;
                break;
            case Kind::Track: {
                const unsigned previousChannel = tracks_[action.layer].channel;
                editTrack(tracks_, action, step_, grooves_[0]);
                if (!tracks_[action.layer].enabled) {
                    if (gesture_.mode != GestureMode::Empty && gesture_.slot == action.layer) gesture_ = {};
                    voices_[action.layer].envelope = 0;
                    performance_[action.layer] = Performance{};
                }
                onsetDelay_[action.layer] = earlyDelay_[action.layer] = 0;
                editEffects(action.layer, action.effects);
                if (previousChannel && previousChannel != tracks_[action.layer].channel) {
                    studio_.clear(previousChannel);
                    dsp_[previousChannel - 1] = ChannelDSP{};
                    channels_[previousChannel - 1].peak = 0;
                }
                if (const unsigned channel = tracks_[action.layer].channel) {
                    auto& strip = channels_[channel - 1];
                    if (previousChannel != channel) strip.peak = 0;
                    if (action.level >= 0) strip.level = action.level * 0.01f;
                    if (action.send >= 0) strip.send = action.send * 0.01f;
                }
                if (action.legacyBeat) bpm_ = action.first;
                break;
            }
            case Kind::Tempo: bpm_ = action.first; break;
            case Kind::Kit: kit_ = static_cast<Sound>(action.first); break;
            case Kind::Chords:
                progression_ = action.progression;
                progression_.firstBar = step_ / stepsPerBar;
                break;
            case Kind::Key:
                tonic_ = action.first;
                scale_ = static_cast<SessionScale>(action.second);
                break;
            case Kind::Transpose: transpose_ = action.semitones; break;
            case Kind::Filter:
            case Kind::Effects:
                for (unsigned layer = 0; layer < slotCount; ++layer) {
                    if (action.targets & (1u << layer)) editEffects(layer, action.effects);
                }
                break;
            case Kind::Groove:
            case Kind::GrooveDelete:
                changeGroove(grooves_, tracks_, action, true);
                break;
            case Kind::Mixer:
            case Kind::Master:
            case Kind::SendMaster:
            case Kind::Send:
            case Kind::Sidechain:
                applyRouting(action);
                break;
            case Kind::Mute:
            case Kind::Fade:
            case Kind::FadeOut:
            case Kind::FadeIn:
            case Kind::Return:
                applyPerformance(action);
                break;
        }
    }
    queued_ = 0;
    queueAtBar_ = false;
    for (unsigned i = 0; i < slotCount; ++i) syncControls(i);
    refreshRouting();
}

void Terminal::applyPerformance(const Action& action) {
    const bool restore = action.kind == Kind::Return || action.kind == Kind::FadeIn;
    const bool quick = action.kind == Kind::Mute || (action.kind == Kind::Return && !action.attack);
    const unsigned frames = quick ? (rate_ + 199) / 200 : rate_ * (action.attack ? action.attack : 1);
    for (unsigned layer = 0; layer < slotCount; ++layer) {
        if (!(action.targets & (1u << layer)) || !tracks_[layer].channel) continue;
        auto& cue = performance_[layer];
        float target = action.kind == Kind::Fade ? action.level * 0.01f : 0;
        if (restore) {
            if (!cue.canReturn) continue;
            target = cue.saved;
            cue.canReturn = false;
        } else if (cue.target > 0 && cue.target != target) {
            cue.saved = cue.target;
            cue.canReturn = true;
        }
        cue.target = target;
        cue.remaining = cue.gain == target ? 0 : frames;
        cue.increment = cue.remaining ? (target - cue.gain) / cue.remaining : 0;
    }
}

void Terminal::applyRouting(const Action& action) {
    if (action.kind == Kind::Mixer) {
        const bool club = action.first != 0;
        for (auto& channel : channels_) {
            channel.level = club ? 0.85f : 1;
            channel.send = club ? 0.12f : 0;
        }
        masterLevel_ = club ? 0.85f : 1;
        sendLevel_ = club ? 0.65f : 0.75f;
        delayMilliseconds_ = club ? 90 : 120;
        delayFeedback_ = club ? 0.32f : 0.25f;
    } else if (action.kind == Kind::Master) {
        if (action.second) softClip_ = action.second == 2;
        if (action.level >= 0) masterLevel_ = action.level * 0.01f;
        if (action.semitones) {
            const float adjusted = masterLevel_ + action.semitones * 0.01f;
            masterLevel_ = adjusted < 0 ? 0 : limited(adjusted);
        }
    } else if (action.kind == Kind::SendMaster) {
        if (action.level >= 0) sendLevel_ = action.level * 0.01f;
        if (action.feedback >= 0) delayFeedback_ = action.feedback * 0.01f;
        if (action.delay) delayMilliseconds_ = action.delay;
    } else if (action.kind == Kind::Send) {
        if (action.first) channels_[action.first - 1].send = action.level * 0.01f;
        if (action.targets == (1u << slotCount) - 1) {
            for (auto& channel : channels_) channel.send = action.level * 0.01f;
            return;
        }
        for (unsigned layer = 0; layer < slotCount; ++layer) {
            const unsigned channel = tracks_[layer].channel;
            if (channel && (action.targets & (1u << layer))) channels_[channel - 1].send = action.level * 0.01f;
        }
    } else {
        auto& sidechain = sidechains_[action.first - 1];
        sidechain = Sidechain{};
        if (action.level == 0) return;
        sidechain.targets = action.targets;
        sidechain.amount = action.level >= 0 ? action.level * 0.01f : 0.70f;
        sidechain.monitor = action.send >= 0 ? action.send * 0.01f : 0;
        sidechain.attack = 1000.0f / (1000 + rate_ * (action.attack ? action.attack : 5));
        sidechain.release = 1000.0f / (1000 + rate_ * (action.release ? action.release : 120));
    }
}

void Terminal::editEffects(unsigned layer, const EffectEdit& edit) {
    auto& effects = effects_[layer];
    if (edit.mode != Unchanged) {
        if (effects.mode == Off || edit.mode == Off) effects.low = 0;
        effects.mode = edit.mode;
    } else if (effects.mode == Off && (edit.cutoff >= 0 || edit.seconds)) {
        effects.mode = Lowpass;
    }
    if (edit.cutoff >= 0) {
        effects.cutoff = static_cast<float>(edit.cutoff);
        effects.target = static_cast<unsigned>(edit.cutoff);
        effects.length = effects.elapsed = 0;
    } else if (edit.seconds) {
        effects.from = effects.cutoff = static_cast<float>(edit.from);
        effects.target = static_cast<unsigned>(edit.to);
        effects.length = edit.seconds * rate_;
        effects.elapsed = 0;
    }
    if (edit.drive >= 0) effects.drive = edit.drive * 0.01f;
    if (edit.tremolo >= 0) effects.tremolo = edit.tremolo * 0.01f;
}

SEED_HOT float Terminal::processEffects(unsigned layer, float dry, unsigned stepPhase) {
    auto& effects = effects_[layer];
    const auto& voice = voices_[layer];
    const auto* v = voice.values;
    const bool locked = voice.locked & (1u << Cutoff);
    if (v[Mode] && tracks_[layer].channel) {
        auto& dsp = dsp_[tracks_[layer].channel - 1];
        dry = dsp.tone(dry, rate_, v, voice.envelope);
    } else if ((effects.mode != Off || locked) && (dry != 0 || effects.low != 0)) {
        const float cutoff = locked ? v[Cutoff] : effects.cutoff;
        if (cutoff != effects.lastCutoff) {
            effects.lastCutoff = cutoff;
            const float scaled = cutoff * 0.01f;
            const float angular = 6.2831853f * (35 + 16000 * scaled * scaled * scaled);
            effects.pole = angular / (rate_ + angular);
        }
        effects.low += effects.pole * (dry - effects.low);
        if (dry == 0 && effects.low > -0.000001f && effects.low < 0.000001f) effects.low = 0;
        dry = effects.mode == Highpass ? dry - effects.low : effects.low;
    }
    if (effects.elapsed < effects.length) {
        const float fraction = static_cast<float>(++effects.elapsed) / effects.length;
        effects.cutoff = effects.from + (static_cast<float>(effects.target) - effects.from) * fraction;
    }
    if (dry == 0) return 0; // The sweep and any filter tail have already advanced.
    const float drive = voice.locked & (1u << Drive) ? v[Drive] * 0.01f : effects.drive;
    const float tremolo = voice.locked & (1u << Tremolo) ? v[Tremolo] * 0.01f : effects.tremolo;
    if (drive > 0) {
        const float driven = dry * (1 + 6 * drive);
        const float magnitude = driven < 0 ? -driven : driven;
        dry += drive * (driven / (1 + magnitude) - dry);
    }
    if (!tremolo) return dry;
    const float phase = (step_ % 4 + static_cast<float>(stepPhase) / stepPeriod_) * 0.25f;
    const float pulse = phase < 0.5f ? phase * 2 : 2 - phase * 2;
    return dry * (1 - tremolo * pulse);
}

void Terminal::triggerStep() {
    anticipated_ = false;
    for (unsigned slot = 0; slot < slotCount; ++slot) triggerTrack(slot);
    borrowedAtStep_ = 0;
}

void Terminal::triggerTrack(unsigned slot) { schedule(slot, false); }

void Terminal::schedule(unsigned slot, bool anticipate) {
    const auto& track = tracks_[slot];
    if (!track.enabled || track.transport != Active || !track.channel) return;
    const unsigned global = step_ + (anticipate ? 1 : 0);
    const unsigned local = (global - track.origin) % track.cycle;
    if (!(track.steps & (uint64_t{1} << local))) return;
    const auto& hit = studio_.lanes[track.channel - 1].steps[local];
    if (!hit.velocity || (hit.chance < 100 && scramble(global ^ (slot + 1) * 0x9e3779b9u) % 100 >= hit.chance)) return;
    int offset = int(hit.shift) - 50 + ((local & 1) ? studio_.bus[Swing] : 0);
    if (offset > 95) offset = 95;
    // A newly installed rhythm has not had a chance to anticipate its first hit.
    if (offset < 0 && (!global || (borrowedAtStep_ & (1u << slot)))) offset = 0;
    if (anticipate != (offset < 0)) return;
    unsigned divisor = 0;
    if (!offset && !studio_.bus[Swing] && hit.shift == 50) {
        if (roleFor(slot, track) == Bass && track.pattern == Shifted) divisor = local == 2 ? 12 : 6;
        if (track.pattern == Groove && track.groove.variation != Straight && (local & 1))
            divisor = (scramble(track.groove.seed ^ (local + 1)) & 1) ? 8 : 6;
    }
    const unsigned duration = stepPeriod_ / (bpm_ * 4);
    unsigned delay = divisor ? duration / divisor : (anticipate ? 50 + offset : offset) * duration / 100;
    if (delay) {
        // A late hit and the following early hit may both be pending.
        if (anticipate) {
            earlyDelay_[slot] = delay + 1;
            earlyStep_[slot] = local;
        } else {
            onsetDelay_[slot] = delay + 1;
            delayedStep_[slot] = local;
        }
    } else trigger(slot, local);
}
Terminal::Sound Terminal::trackSound(unsigned layer) const {
    const auto sound = tracks_[layer].sound;
    if (sound != Inherit) return sound;
    const Layer role = roleFor(layer, tracks_[layer]);
    if (role == Bass) return kit_ == Drum808 ? Drum808 : Acid303;
    if (role < Bass) return kit_ != Inherit || role != Kick ? Drum808 : Sub;
    return Inherit;
}

unsigned Terminal::chordIndex() const {
    return progression_.count ? (step_ / stepsPerBar - progression_.firstBar) % progression_.count : 0;
}

unsigned Terminal::currentChord() const {
    return progression_.count ? progression_.chords[chordIndex()] : 0;
}

unsigned Terminal::sessionRoot(unsigned reference) const {
    const auto chord = currentChord();
    if (!chord && scale_ == SessionScale::Off) return reference;
    const unsigned tonic = chord ? (chord - 1) % 12 : tonic_;
    const int distance = static_cast<int>((tonic + 18 - reference % 12) % 12) - 6;
    return static_cast<unsigned>(static_cast<int>(reference) + distance);
}

void Terminal::trigger(unsigned layer, unsigned step) {
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    if(layer>=slotCount) return;
#endif
    const auto& track = tracks_[layer];
    auto& voice = voices_[layer];
    const Layer role = roleFor(layer, tracks_[layer]);
    if (!track.channel || !track.enabled || step >= track.cycle) return;
    const auto& hit = studio_.lanes[track.channel - 1].steps[step];
#ifndef __wasm__
    // An opt-in native pad can carry one still-held chord onto the borrowed
    // downbeat. Neither a released tail nor a new chord is silently tied.
    if (role == Pad && track.tie && step == 0 && (borrowedAtStep_ & (1u << layer)) &&
        voice.notes && voice.envelope > 0.001f && voice.level > 0 && voice.gate &&
        voice.age <= voice.gate && !voice.locked && voice.sound == trackSound(layer)) {
        bool match = true;
        for (unsigned i = 0; i < studio_.count; ++i) {
            const auto& lock = studio_.locks[i];
            if (lock.channel == track.channel && lock.step == step) { match = false; break; }
        }
        if (match) {
            uint8_t notes[3];
            const auto count = pitches(layer, step, notes);
            match = count == voice.notes;
            for (unsigned i = 0; match && i < count; ++i)
                match = voice.increment[i] == midiFrequency(notes[i]) / rate_;
            if (match) {
                const unsigned duration = stepPeriod_ / (bpm_ * 4);
                voice.gate = voice.age + (hit.gate ? hit.gate * duration / 100 : duration);
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
                if(midiNotes_.enabled() && midiNoteEligible(layer)) midiNotes_.extend(layer,voice.gate-voice.age);
#endif
                return;
            }
        }
    }
#endif
    voice.locked = 0;
    for (unsigned i = 0; i < studio_.count; ++i) {
        const auto& item = studio_.locks[i];
        if (item.channel == track.channel && item.step == step) {
            voice.values[item.param] = item.value;
            voice.locked |= 1u << item.param;
        }
    }
    const Sound previousSound = voice.sound;
    voice.sound = trackSound(layer);
    syncControls(layer);
#ifndef __wasm__
    ++pulses_[track.channel - 1];
    for (auto& cursor : voice.cursor) cursor = 0;
#endif
    // Preserve the outgoing signal at a retrigger instead of jumping
    // from an arbitrary point on the previous note to zero.
    voice.retrigger = voice.previous;
    voice.velocity = hit.velocity * 0.01f;
    const unsigned duration = stepPeriod_ / (bpm_ * 4);
    voice.gate = hit.gate ? hit.gate * duration / 100 :
                 (voice.values[Sustain] || voice.values[Release]) ? duration : 0;
    voice.level = 1;
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    const bool midiSend=midiNotes_.enabled() && midiNoteEligible(layer);
    const unsigned midiGate=voice.gate?voice.gate:duration;
    const unsigned midiVelocity=(hit.velocity*127u+50)/100;
    if(midiSend && role<Bass) midiNotes_.trigger(layer,0,&ble_midi::mdmaDrumNotes[role],1,midiVelocity,midiGate);
#endif
#ifdef __wasm__
    auto emit = [&](unsigned note) {
        if (eventCount < 64) events[eventCount++] = {frame, track.channel, role, note, hit.velocity,
                                                     voice.gate ? voice.gate : duration};
    };
    if (role < Bass) {
        constexpr unsigned drums[] = {36, 39, 38, 42, 46, 70, 56};
        emit(drums[role]);
    }
#endif
    // A step lock opts into 808 portamento. A stored global 303 slide
    // setting must not silently change older 808 patterns.
    const bool glideEnabled = voice.sound == Acid303 ||
                              (voice.sound == Drum808 && (voice.locked & (1u << Slide)));
    const bool slide = role == Bass && glideEnabled && voice.values[Slide] &&
                       voice.notes && voice.envelope > 0.001f && previousSound == voice.sound;
    const float previousPitch = voice.increment[0] + voice.glide;
    voice.glide = voice.bright = 0;
    voice.accent = (step % 4 == 0 || step % 8 == 6) ? voice.values[Accent] * 0.01f : 0;
    voice.strikeDecay = 1 - 12.0f * (1 - voice.velocity) / rate_;
    voice.envelope = voice.pitch = 1;
    voice.age = 0;
    voice.notes = 0;
    if (!slide) voice.filter = voice.resonance = 0;
    if (role == Kick) {
        ++hits_;
        voice.phase[0] = 0.25f;
    } else if (role <= Percussion) {
        voice.phase[0] = voice.phase[1] = voice.phase[2] = 0.25f;
    } else {
        uint8_t notes[3];
        const auto count = pitches(layer, step, notes);
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
        if(midiSend) midiNotes_.trigger(layer,ble_midi::mdmaMelodicChannels[role-Bass],notes,count,midiVelocity,midiGate);
#endif
        for (unsigned i = 0; i < count; ++i) {
#ifdef __wasm__
            emit(notes[i]);
#endif
            if (!slide) voice.secondary[i] = voice.phase[i] = 0.25f;
            voice.increment[i] = midiFrequency(notes[i]) / rate_;
        }
        voice.notes = count;
    }
    if (slide && voice.notes) voice.glide = previousPitch - voice.increment[0];
}

void Terminal::piano(unsigned channel, uint8_t* grid) const {
    for (unsigned i = 0; i < 64 * 3; ++i) grid[i] = 128;
    for (unsigned i = 0; i < slotCount; ++i) {
        const auto& track = tracks_[i];
        if (!channel || track.channel != channel || roleFor(i, track) < Bass) continue;
        for (unsigned j = 0; j < track.cycle; ++j)
            if (track.steps & (uint64_t{1} << j)) pitches(i, j, grid + j * 3);
    }
}

unsigned Terminal::pitches(unsigned layer, unsigned step, uint8_t* result) const {
    const auto& track = tracks_[layer];
    const Layer role = roleFor(layer, track);
    const auto& hit = studio_.lanes[track.channel - 1].steps[step];
    unsigned count = 0;
    auto addNote = [&](unsigned note) {
        if (count >= 3) return;
        int shifted = static_cast<int>(note) + transpose_;
        while (shifted < 0) shifted += 12;
        while (shifted > 127) shifted -= 12;
        result[count++] = shifted;
    };
    const unsigned chord = currentChord();
    const unsigned third = (chord ? chord > 12 : scale_ == SessionScale::Minor) ? 3 : 4;
    if (hit.note < 128) {
        addNote(hit.note);
    } else if (track.notes.count) {
        unsigned index = 0;
        uint64_t previous = track.steps & ((uint64_t{1} << step) - 1);
        for (; previous; previous &= previous - 1) ++index;
        addNote(track.notes.values[index % track.notes.count]);
    } else if (track.note >= 0) {
        addNote(static_cast<unsigned>(track.note));
    } else if (role == Bass) {
        unsigned note = sessionRoot(33);
        if (track.pattern == Subculture) {
            for (const auto& event : subcultureBass) if (event.step == step) note = event.midi;
        }
        // A fifth and an octave give chord-driven acid lines a glide target.
        if (chord && trackSound(layer) == Acid303 && (track.pattern == Manual || track.pattern >= FirstNumbered)) {
            if (step % 16 == 10) note += 7;
            if (step % 16 == 11 || step % 16 == 14) note += 12;
        }
        if (track.pattern == Groove) {
            const unsigned root = sessionRoot(track.groove.family == Subculture ? 42 : 33);
            constexpr unsigned intervals[] = {0, 0, 7, 12};
            const unsigned pick = scramble(track.groove.seed ^ (step + 1) * 0x9e3779b9u) & 3;
            note = root + (step % 4 == 1 ? 0 : intervals[pick]);
        }
        addNote(note);
    } else if (role == Lead && (track.pattern == Subculture || track.pattern == SubcultureAlt)) {
        const auto& notes = track.pattern == Subculture ? subcultureLead : subcultureLeadAlt;
        for (const auto& note : notes) if (note.step == step) addNote(note.midi);
    } else if (role == Pad) {
        if (track.pattern == Subculture) {
            for (const auto& note : subculturePad) if (note.step == step) addNote(note.midi);
        } else {
            const unsigned root = sessionRoot(57);
            switch (track.voicing) {
                case Voicing::First: addNote(root + third); addNote(root + 7); addNote(root + 12); break;
                case Voicing::Second: addNote(root + 7); addNote(root + 12); addNote(root + third + 12); break;
                case Voicing::Open: addNote(root); addNote(root + 7); addNote(root + third + 12); break;
                default: addNote(root); addNote(root + third); addNote(root + 7); break;
            }
        }
    } else {
        const unsigned index = step % 3;
        const unsigned intervals[] = {0, third, 7};
        addNote(!chord && scale_ == SessionScale::Off ? 69 + index * 3 : sessionRoot(69) + intervals[index]);
    }
    return count;
}

void Terminal::launchDrone(const DroneSettings& settings) {
    droneWaiting_[0] = droneMuted_ = false;
    if (stopped_) {
        parkedDrone_ = settings;
        droneParked_ = true;
    } else {
        drone_.start(settings);
    }
}

Reply Terminal::play() {
    if (paused_) {
        paused_ = false;
        // A drone can pause the session before the first sequencer track exists.
        if (!running_) {
            for (const auto& track : tracks_) running_ |= track.enabled;
            if (running_) triggerStep();
        }
        return Reply::Resumed;
    }
    if (stopped_) {
        stopped_ = false;
        if (droneParked_) {
            if (droneTransport_ != Parked) drone_.start(parkedDrone_);
            droneParked_ = false;
        }
        if (extraDroneParked_) {
            if (extraDroneTransport_ != Parked) extraDrone_.start(extraDroneSettings_);
            extraDroneParked_ = false;
        }
        for (unsigned i = 0; i < slotCount; ++i) {
            running_ |= tracks_[i].enabled;
            soloGain_[i] = soloMask_ && !(soloMask_ & (1u << i)) ? 1 : 0;
        }
        if (running_) triggerStep();
    }
    return running_ || drone_.active() || extraDrone_.active() ? Reply::Resumed : Reply::TrackRequired;
}

void Terminal::stop() {
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    midiNotes_.suspend();
#endif
    undo_.slot = slotCount;
    applyQueued();
    haltGesture();
    paused_ = false;
    stopped_ = true;
    keyAnalysis_.freeze();
    droneWaiting_[0] = droneWaiting_[1] = false;
    if (drone_.active()) {
        parkedDrone_ = numberedDrone_ ? drone_.sceneSettings() : drone_.settings();
        droneParked_ = true;
        drone_.silence();
    }
    droneGain_ = droneMuted_ ? 0 : 1;
    if (extraDrone_.active()) {
        extraDroneSettings_ = extraDrone_.sceneSettings();
        extraDroneParked_ = true;
        extraDrone_.silence();
    }
    extraDroneGain_ = extraDroneMuted_ ? 0 : 1;
    running_ = false;
    queued_ = 0;
    queueAtBar_ = false;
    stepPhase_ = step_ = hits_ = progression_.firstBar = 0;
    for (auto& delay : onsetDelay_) delay = 0;
    for (auto& delay : earlyDelay_) delay = 0;
    for (auto& state : dsp_) state = ChannelDSP{};
    bus_.reset();
    delayClock_ = 0;
    heldEcho_ = side_ = kickFollower_ = 0;
    for (auto& attenuation : soloGain_) attenuation = 0;
    for (auto& effects : effects_) {
        effects.length = effects.elapsed = 0;
        effects.target = static_cast<unsigned>(effects.cutoff + 0.5f);
        effects.low = 0;
    }
    for (auto& track : tracks_) track.origin = track.heldStep = 0;
    for (auto& voice : voices_) voice = Voice{};
    for (auto& strip : channels_) strip.peak = 0;
    for (auto& cue : performance_) {
        cue.gain = cue.target;
        cue.remaining = 0;
    }
    for (auto& sidechain : sidechains_) sidechain.envelope = 0;
    delayFilled_ = delayWrite_ = 0;
    masterPeak_ = sendPeak_ = 0;
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    midiNotes_.resumeCapture();
#endif
}

float Terminal::noiseSample() {
    noise_ ^= noise_ << 13;
    noise_ ^= noise_ >> 17;
    noise_ ^= noise_ << 5;
    return static_cast<float>(noise_ & 65535u) / 32768 - 1;
}

SEED_KERNEL float Terminal::layerSample(unsigned layer) {
    auto& voice = voices_[layer];
    const Layer role = roleFor(layer, tracks_[layer]);
    const float attack = voice.age < attackSamples_ ? voice.age * attackStep_ : 1;
    ++voice.age;
    const auto* v = voice.values;
    auto& dsp = dsp_[tracks_[layer].channel - 1];
    if (voice.gate && voice.age > voice.gate) {
        voice.level -= voice.releaseStep;
        if (voice.level <= 0) { voice.envelope = 0; return voice.previous = 0; }
    }
    dsp.mod = 0;
    if (v[Depth]) {
        dsp.phase += voice.modStep;
        if (dsp.phase >= 1) --dsp.phase;
        dsp.mod = voice.depth * sine(dsp.phase);
    }
    const float tune = !v[Target] ? voice.tune * (1 + dsp.mod * 0.18f) : voice.tune;
    const auto finish = [&](float value) {
        value *= voice.level * voice.velocity;
        if (v[Target] == 2) value *= 1 - 0.5f * (voice.depth - dsp.mod);
        if (v[Attack]) {
            const float ramp = voice.age * voice.attackStep;
            if (ramp < 1) value *= ramp;
        }
        if (v[Tone] != 50) {
            voice.color += tonePole_ * (value - voice.color);
            value += voice.colorMix * (value - voice.color);
        }
        if (role >= Bass) value += (1 - attack) * voice.retrigger;
        return voice.previous = value;
    };
    if (role == Kick) {
        const bool nine = voice.sound == Drum909;
        const bool drum = voice.sound == Drum808 || nine;
        float dry = (drum ? 0.77f : 0.82f) * attack * voice.envelope * sine(voice.phase[0]);
        if (drum) {
            // Fast beater sweep over a slower, gently saturated resonant tail.
            const float drive = 1.0f + 0.35f * voice.pitch;
            dry *= drive;
            dry *= 1.1f - 0.22f * dry * dry;
        }
        if (drum && voice.age < rate_ / 100) {
            const float transient = 1 - 100.0f * voice.age * secondsPerFrame_;
            voice.body += beaterPole_ * (noiseSample() - voice.body);
            dry += (nine ? 0.24f : 0.09f) * transient * transient * voice.body;
        }
        voice.phase[0] += tune * (nine ? 55 + 225 * voice.pitch * voice.pitch : drum ? 54 + 76 * voice.pitch + 115 * voice.pitch * voice.pitch : 49 + 107 * voice.pitch) * secondsPerFrame_;
        if (voice.phase[0] >= 1) voice.phase[0] -= 1;
        voice.pitch *= drum ? drumPitchDecay_ : pitchDecay_;
        voice.envelope *= 1 - (drum ? 6.2f + 7.5f * voice.pitch : 16.0f) * voice.decayStep;
        return finish(nine ? dry * (1 + 0.45f * voice.pitch) : dry);
    }
    if (role < Bass) {
        constexpr float levels[] = {0, 0.30f, 0.33f, 0.23f, 0.20f, 0.15f, 0.28f};
        const auto osc = [&](unsigned i, float hz) {
            auto& phase = voice.phase[i];
            const float increment = hz * tune * secondsPerFrame_;
            if (increment >= 0.49f) return 0.0f;
            phase += increment;
            if (phase >= 1) phase -= 1;
            const float rolloff = (0.49f - increment) * 10;
            return sine(phase) * (rolloff < 1 ? rolloff : 1);
        };
        const float noise = noiseSample();
        float noisePole = voice.noisePole;
        if (!v[Target] && v[Depth]) {
            const float corner = 9700 * tune;
            noisePole = corner / (rate_ + corner);
        }
        voice.filter += noisePole * (noise - voice.filter);
        // A band of noise excites the shell or the metal partials.
        // Keep the high shelf below Nyquist and give the shell a lower center.
        const float pole = role == Clap || role == Snare ? shellPole_ : hatPole_;
        voice.sheen += pole * (noise - voice.filter - voice.sheen);
        const float high = voice.sheen;
        float shape;
        if (role == Snare) {
            const float shell = 0.72f * osc(0, 176 + 36 * voice.envelope) + 0.28f * osc(1, 339);
            shape = 0.94f * high + shell * voice.envelope;
        } else if (role == Clap) {
            // Three closely spaced hand strikes followed by a diffuse tail.
            const float ms = voice.age * milliseconds_;
            const float since = ms < 9 ? ms : ms < 23 ? ms - 9 : ms - 23;
            const float burst = 1 / (1 + 0.34f * since);
            voice.body += bodyPole_ * (high - voice.body);
            shape = (high + 0.95f * voice.body) * (0.45f + burst);
        } else if (role == Percussion) {
            const float shell = 215 + 165 * tune;
            shape = 0.65f * osc(0, shell + 74 * voice.envelope) +
                    0.23f * osc(1, 1.51f * shell) + 0.28f * high;
        } else {
            float metal = 0;
            if (role != Shaker) {
                if (!v[Target] && v[Depth]) {
                    metal = (osc(0, 4253) + osc(1, 6349) + osc(2, 8183)) * 0.33f;
                } else {
                    for (unsigned i = 0; i < 3; ++i) {
                        if (!voice.metalGain[i]) continue;
                        auto& phase = voice.phase[i];
                        phase += voice.increment[i];
                        if (phase >= 1) phase -= 1;
                        metal += sine(phase) * voice.metalGain[i];
                    }
                    metal *= 0.33f;
                }
            }
            // A light stroke excites less metal and rings for less time.
            const float strike = voice.velocity * voice.envelope;
            const float raw = role == Shaker ? high : 1.08f * high + (0.20f + 0.28f * strike) * metal;
            voice.envelope *= voice.strikeDecay;
            voice.bright += metalPole_ * (raw - voice.bright);
            shape = raw - voice.bright;
        }
        if (voice.sound == Drum909) {
            shape = 1.12f * shape + 0.32f * high * voice.envelope;
            voice.envelope *= nineDecay_;
        }
        const float sample = levels[role] * voice.envelope * shape;
        voice.envelope *= voice.decayStep;
        return finish(sample);
    }

    // A replacement oscillator never needs the stock oscillator underneath it.
    const bool replace = v[Osc] || v[FM];
    const float width = 0.5f + 0.43f * limited(voice.width + (v[Target] == 3 ? dsp.mod : 0));
    float tone = 0;
    for (unsigned i = 0; i < voice.notes; ++i) {
        const float phase = voice.phase[i];
        const float increment = (voice.increment[i] + voice.glide) * tune;
        float oscillator = 0;
        if (!replace) {
            if (voice.sound == Acid303) {
                oscillator = 2 * phase - 1;
                if (phase < increment) {
                    const float edge = 1 - phase / increment;
                    oscillator += edge * edge;
                } else if (phase > 1 - increment) {
                    const float edge = 1 - (1 - phase) / increment;
                    oscillator -= edge * edge;
                }
            } else if (voice.sound == Triangle) {
                oscillator = phase < 0.5f ? phase * 4 - 1 : 3 - phase * 4;
            } else if (voice.sound == Pulse) {
                // Odd Chebyshev terms of -cos(phase) give the same partials
                // without evaluating three more oscillators per chord note.
                const float x = sine(phase);
                oscillator = 0.75f * x;
                if (3 * increment < 0.5f) {
                    const float twice = 4 * x * x - 2;
                    const float third = twice * x - x;
                    oscillator -= 0.25f * third;
                    if (5 * increment < 0.5f) {
                        const float fifth = twice * third - x;
                        oscillator += 0.15f * fifth;
                        if (7 * increment < 0.5f) oscillator -= (0.75f / 7) * (twice * fifth - third);
                    }
                }
            } else oscillator = sine(phase);
        }
#ifndef __wasm__
        if (v[Osc] >= 6) {
            oscillator = sampler_.play(v[Osc] == 6, v[Width], voice.cursor[i], increment, rate_);
        } else
#endif
        if (replace || v[Blend]) {
            const float other = voice.secondary[i];
            auto wave = [&](unsigned shape, float p) {
                if (shape == 0) return sine(p);
                auto edge = [increment](float point) {
                    if (point < increment) {
                        const float a = 1 - point / increment;
                        return -a * a;
                    }
                    if (point > 1 - increment) {
                        const float a = 1 - (1 - point) / increment;
                        return a * a;
                    }
                    return 0.0f;
                };
                if (shape == 1) return 2 * p - 1 - edge(p);
                if (shape == 2) {
                    const float falling = p < width ? 1 + p - width : p - width;
                    return 0.8f * ((p < width ? 1 : -1) + edge(p) - edge(falling));
                }
                if (shape == 3) return p < 0.5f ? p * 4 - 1 : 3 - p * 4;
                return noiseSample();
            };
            // Keep advancing noise even when the second voice is inaudible.
            const float b = (v[Blend] || v[FM] || v[Second] == 4) ? wave(v[Second], other) : 0;
            if (replace) {
                float position = phase;
                if (v[FM]) {
                    const float modulated = 1 + phase + voice.fm * b;
                    position = modulated - unsigned(modulated);
                }
                oscillator = wave(v[Osc] ? v[Osc] - 1 : 0, position);
            }
            oscillator += voice.blend * (b - oscillator);
            const float next = other + increment * voice.detune;
            voice.secondary[i] = next < 1 ? next : next - unsigned(next);
        }
        if (role == Bass && !v[Osc] && !v[FM]) {
            // Support the fundamental beneath the moving filter. A restrained
            // second harmonic keeps low notes audible on small speakers.
            if (voice.sound == Drum808 && increment < 0.22f) {
                const float twice = 2 * phase;
                oscillator += 0.16f * (1 - voice.blend) * sine(twice - unsigned(twice));
            }
            if (voice.sound == Acid303) {
                const float shifted = phase + 0.75f;
                oscillator = oscillator * 0.82f + 0.25f * sine(shifted - unsigned(shifted));
            }
        }
        tone += oscillator;
        voice.phase[i] += increment;
        if (voice.phase[i] >= 1) voice.phase[i] -= static_cast<unsigned>(voice.phase[i]);
    }
    if (voice.glide != 0) {
        voice.glide *= voice.glideDecay;
        if (voice.glide > -1e-8f && voice.glide < 1e-8f) voice.glide = 0;
    }
    if (voice.sound == Acid303) {
        const float sweep = voice.envelope * voice.envelope;
        const float corner = 820 + (6900 + 6500 * voice.accent) * sweep;
        const float coefficient = corner / (rate_ + corner);
        const float drive = 1.6f * tone - (0.2f + 0.04f * v[Resonance] + 0.7f * voice.accent) * voice.resonance;
        const float saturated = drive / (1 + 0.35f * (drive < 0 ? -drive : drive));
        voice.filter += coefficient * (saturated - voice.filter);
        voice.resonance += coefficient * (voice.filter - voice.resonance);
        tone = (1.12f + 0.52f * voice.accent) * voice.resonance;
    } else if (role == Bass && voice.sound == Drum808) {
        tone *= 1.1f - 0.14f * tone * tone;
    }
    const float level = role == Bass ? 0.34f : role == Lead ? 0.20f : 0.10f;
    const float fade = role == Pad && voice.age < rate_ / 20 ? 20.0f * voice.age * secondsPerFrame_ : attack;
    const float sample = level * fade * voice.envelope * tone * (voice.notes > 1 ? 0.5f : 1);
    if (!v[Attack] || voice.age * 500 >= rate_ * v[Attack])
        voice.envelope += (voice.sustain - voice.envelope) * voice.decayStep;
    return finish(sample);
}

#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
void Terminal::midiFollowerMode(bool enabled) {
    if(enabled==midiFollowing_) return;
    midiFollowing_=enabled;midiFollowerReset();
}
void Terminal::midiFollowerReset() {
    midiFollowerActive_=false;midiSubphase_=0;stop();
}
void Terminal::midiFollowerFirst() {
    if(!midiFollowing_) return;
    midiFollowerActive_=true;midiSubphase_=0;play();
}
void Terminal::midiFollowerPause() {
    if(!midiFollowing_) return;
    midiFollowerActive_=false;paused_=true;
}
void Terminal::midiFollowerResume() {
    if(!midiFollowing_) return;
    midiFollowerActive_=true;play();
}
void Terminal::midiFollowerTick() {
    if(!midiFollowing_ || !midiFollowerActive_ || paused_ || stopped_) return;
    if(++midiSubphase_==6) {
        midiSubphase_=0;stepPhase_=0;++step_;
        const unsigned boundary=queueAtBar_?stepsPerBar:4;
        if(queued_ && step_%boundary==0) applyQueued();
        gestureStep();triggerStep();
    } else stepPhase_=(stepPeriod_*midiSubphase_+5)/6;
}
#endif

SEED_HOT float Terminal::sample() {
    side_ = 0;
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    if(midiFollowing_ && !midiFollowerActive_) return 0;
#endif
    if (paused_ || stopped_) return 0;
    const float increment = fadeStep_;
    const auto renderDrone = [&](Drone& engine, bool muted, TrackTransport transport, float level, float& gain) {
        if (transport != Active || !engine.active()) return 0.0f;
        if (!muted && !soloMask_) gain = limited(gain + increment);
        else if (gain > 0) {
            gain -= increment;
            if (gain < 0) gain = 0;
        }
        return engine.sample() * gain * level;
    };
    const float audibleDrone = renderDrone(drone_, droneMuted_, droneTransport_, numberedDrone_ ? numberedDroneLevel_ : 1, droneGain_)
        + renderDrone(extraDrone_, extraDroneMuted_, extraDroneTransport_, extraDroneLevel_, extraDroneGain_);
    if (!running_) {
        if (!drone_.active() && !extraDrone_.active()) return 0;
        const float silence[slotCount]{};
        return mix(silence, audibleDrone);
    }
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    if (!midiFollowing_ && stepPhase_ >= stepPeriod_) {
#else
    if (stepPhase_ >= stepPeriod_) {
#endif
        stepPhase_ -= stepPeriod_;
        ++step_;
        const unsigned boundary = queueAtBar_ ? stepsPerBar : 4;
        if (queued_ && step_ % boundary == 0) applyQueued();
        gestureStep();
        triggerStep();
    }
    if (!anticipated_ && stepPhase_ >= stepPeriod_ / 2) {
        anticipated_ = true;
        for (unsigned slot = 0; slot < slotCount; ++slot) schedule(slot, true);
    }
    const unsigned stepPhase = stepPhase_;
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    if(!midiFollowing_) stepPhase_ += bpm_ * 4;
#else
    stepPhase_ += bpm_ * 4;
#endif
    float inputs[slotCount];
    for (unsigned index = 0; index < renderCount_; ++index) {
        const unsigned layer = renderSlots_[index];
        if (!tracks_[layer].enabled || tracks_[layer].transport != Active) {
            inputs[layer] = 0;
            if (!tracks_[layer].enabled && effects_[layer].elapsed < effects_[layer].length)
                processEffects(layer, 0, stepPhase);
            continue;
        }
        const auto voice = layer;
        if (earlyDelay_[layer] && --earlyDelay_[layer] == 0 && tracks_[layer].enabled) trigger(voice, earlyStep_[layer]);
        if (onsetDelay_[layer] && --onsetDelay_[layer] == 0) trigger(voice, delayedStep_[layer]);
        auto& active = voices_[voice];
        const float dry = active.envelope < 0.001f ? (active.previous = 0) : layerSample(voice);
        // A restored sweep can start before a track's first note.
        const auto& fx = effects_[voice];
        inputs[layer] = voices_[voice].hasEffects || fx.elapsed < fx.length
            ? processEffects(voice, dry, stepPhase) : dry;
    }
    const float output = mix(inputs, audibleDrone);
    if (droneWaiting()) {
        const auto key = keyAnalysis_.status();
        const unsigned windows = keyAnalysis_.windows();
        if (key.note != 128 && ((key.mode != Uncertain && windows >= 3) || windows >= 6)) {
            keyAnalysis_.freeze();
            for (unsigned slot = 0; slot < 2; ++slot) {
                if (!droneWaiting_[slot]) continue;
                auto& settings = pendingDrone_[slot];
                chooseDroneKey(settings);
                if (pendingNumberedDrone_[slot]) launchNumberedDrone(slot != 0, settings);
                else launchDrone(settings);
            }
        }
    }
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    if(midiNotes_.enabled()) midiNotes_.advance([&](unsigned slot){return midiNoteEligible(slot);});
#endif
    return output;
}

void Terminal::refreshRouting() {
    // Cache sparse IDs when routing changes. Preserve summation order and
    // advance legacy cutoff ramps even when their track is not yet playing.
    renderCount_ = sidechainCount_ = kickCount_ = soloMask_ = 0;
    for (unsigned i = 0; i < slotCount; ++i) {
        if (tracks_[i].enabled || effects_[i].elapsed < effects_[i].length)
            renderSlots_[renderCount_++] = i;
        if (tracks_[i].enabled && roleFor(i, tracks_[i]) == Kick) kickSlots_[kickCount_++] = i;
        if (sidechains_[i].targets) sidechainSlots_[sidechainCount_++] = i;
        if (tracks_[i].enabled && tracks_[i].synth.solo) soloMask_ |= 1u << i;
    }
}

ChannelControls Terminal::controls(unsigned channel) const {
    if (channel) for (unsigned i = 0; i < slotCount; ++i) {
        if (tracks_[i].channel != channel) continue;
        const auto& fx = effects_[i];
        return {tracks_[i].synth, static_cast<unsigned>(fx.cutoff + 0.5f),
                static_cast<unsigned>(fx.drive * 100 + 0.5f), static_cast<unsigned>(fx.tremolo * 100 + 0.5f)};
    }
    return {};
}

SEED_KERNEL float Terminal::mix(const float (&inputs)[slotCount], float droneSignal) {
    const auto magnitude = [](float value) { return value < 0 ? -value : value; };
    const auto peak = [&](float previous, float value) {
        const float current = magnitude(value);
        previous *= peakDecay_;
        return current > previous ? current : previous;
    };
    float gains[slotCount];
    if (sidechainCount_) for (auto& gain : gains) gain = 1;
    for (unsigned index = 0; index < sidechainCount_; ++index) {
        const unsigned source = sidechainSlots_[index];
        auto& sidechain = sidechains_[source];
        const float key = tracks_[source].channel ? magnitude(inputs[source]) : 0;
        const float coefficient = key > sidechain.envelope ? sidechain.attack : sidechain.release;
        sidechain.envelope += coefficient * (key - sidechain.envelope);
        const float duck = 1 - sidechain.amount * limited(sidechain.envelope * 3);
        for (unsigned target = 0; target < slotCount; ++target) {
            if (sidechain.targets & (1u << target)) gains[target] *= duck;
        }
    }

    kickFollower_ *= kickDecay_;
    for (unsigned index = 0; index < kickCount_; ++index) {
        const float key = magnitude(inputs[kickSlots_[index]]);
        if (key > kickFollower_) kickFollower_ = key;
    }
    const bool listening = keyAnalysis_.status().listening;
    float dry = 0, send = 0, pitched[3]{}, stereo = 0;
    for (unsigned index = 0; index < renderCount_; ++index) {
        const unsigned layer = renderSlots_[index];
        const unsigned channel = tracks_[layer].channel;
        if (!channel) continue;
        auto& strip = channels_[channel - 1];
        if (tracks_[layer].transport != Active) {
            strip.peak = peak(strip.peak, 0);
            continue;
        }
        auto& cue = performance_[layer];
        if (cue.remaining) {
            cue.gain = --cue.remaining ? cue.gain + cue.increment : cue.target;
        }
        const bool isolated = soloMask_ && !(soloMask_ & (1u << layer));
        auto& attenuation = soloGain_[layer];
        const float delta = fadeStep_;
        if (isolated) attenuation = limited(attenuation + delta);
        else if (attenuation > 0) attenuation = attenuation < delta ? 0 : attenuation - delta;
        const auto& voice = voices_[layer];
        const auto* v = voice.values;
        // Keep fades, trigger signals and meters moving during silent steps.
        // EQ and compressor state must still decay when the input is zero.
        if (inputs[layer] == 0 && !voice.needsEQ) {
            strip.peak = peak(strip.peak, 0);
            continue;
        }
        const float level = voice.locked & (1u << Level) ? v[Level] * 0.01f : strip.level;
        const float fx = voice.locked & (1u << Send) ? v[Send] * 0.01f : strip.send;
        float x = inputs[layer];
        if (v[Punch]) x *= 1 + voice.punch * voice.envelope;
        if (voice.age && voice.needsEQ) x = dsp_[channel - 1].equalize(x, rate_, v, kickFollower_);
        const float signal = x * (1 - attenuation) * (sidechainCount_ ? gains[layer] : 1) * level * sidechains_[layer].monitor * cue.gain;
        stereo += signal * voice.pan;
        dry += signal;
        if (listening) {
            const Layer role = roleFor(layer, tracks_[layer]);
            if (role >= Bass) pitched[role - Bass] += signal * masterLevel_;
        }
        send += signal * fx;
        const float meter = sidechains_[layer].monitor == 0 ? inputs[layer] : signal;
        strip.peak = peak(strip.peak, meter);
    }

    float wet = 0;
    if (send != 0 || delayFilled_) {
        const unsigned sync = studio_.bus[Sync];
        if (sync != lastSync_ || bpm_ != lastTempo_ || delayMilliseconds_ != lastDelay_) {
            lastSync_ = sync;
            lastTempo_ = bpm_;
            lastDelay_ = delayMilliseconds_;
            const unsigned frames = sync ? rate_ * 60 / (bpm_ * (1u << (sync - 1))) :
                                    1 + (rate_ * delayMilliseconds_ - 1) / 1000;
            delayStride_ = 1 + frames / delayCapacity;
            delayFrames_ = frames / delayStride_;
        }
        if (!delayClock_) {
            const unsigned delay = delayFrames_;
            const unsigned read = (delayWrite_ + delayCapacity - delay) % delayCapacity;
            const float echo = delayFilled_ >= delay ? delayLine_[read].read() : 0;
            delayLine_[delayWrite_].write(limited(send + echo * delayFeedback_));
            delayWrite_ = (delayWrite_ + 1) % delayCapacity;
            if (delayFilled_ < delayCapacity) ++delayFilled_;
            heldEcho_ = echo;
        }
        if (++delayClock_ >= delayStride_) delayClock_ = 0;
        wet = heldEcho_ * sendLevel_;
    }
    if (listening) keyAnalysis_.add(pitched[0], pitched[1], pitched[2]);
    sendPeak_ = peak(sendPeak_, wet);
    const float mixed = bus_.process((dry + wet + droneSignal) * masterLevel_, rate_, studio_.bus,
                                     stereo * masterLevel_);
    side_ = bus_.side;
    const float excess = magnitude(mixed) - 0.75f;
    const float output = softClip_ && excess > 0
        ? (mixed < 0 ? -1 : 1) * (0.75f + 0.25f * excess / (0.25f + excess))
        : limited(mixed);
    const float margin = 1 - 0.005f * studio_.bus[Limit] - magnitude(output);
    if (magnitude(side_) > margin) side_ = side_ < 0 ? -margin : margin;
    masterPeak_ = peak(masterPeak_, magnitude(output) + magnitude(side_));
#ifndef __wasm__
    sampler_.capture(output);
#endif
    return output;
}

Status Terminal::status() const {
    const auto& kick = effects_[Kick];
    return {bpm_, step_ / 16 + 1, step_ / 4 % 4 + 1, static_cast<unsigned>(kick.cutoff + 0.5f),
            kick.target, !paused_ && !stopped_ && (running_ || drone_.active() || extraDrone_.active()),
            kick.elapsed < kick.length, queued_ != 0, hits_, paused_, stopped_, softClip_, droneMuted_, numberedDrone_ ? 1u : 0u, droneTransport_,
            !extraDroneConfigured_ ? 0u : extraDroneTransport_ == Held ? 2u :
            extraDroneTransport_ == Parked ? 3u : extraDroneMuted_ ? 4u : 1u,
            currentChord(), chordIndex(), progression_.count};
}

GrooveList Terminal::grooveList() const {
    GrooveList list;
    for (unsigned i = 0; i < grooveCount; ++i) {
        auto* row = list.rows[i];
        const auto append = [&](const char* text) {
            while (*text) *row++ = *text++;
        };
        append(grooveNames[i]);
        *row++ = ' ';
        const auto& recipe = grooves_[i];
        if (!recipe.defined) {
            append("Empty");
            continue;
        }
        append(patternName(recipe.settings.family));
        *row++ = ' ';
        append(variationNames[recipe.settings.variation]);
        *row++ = ' ';
        unsigned value = recipe.settings.seed;
        char digits[9];
        unsigned count = 0;
        do {
            digits[count++] = '0' + value % 10;
            value /= 10;
        } while (value);
        while (count) *row++ = digits[--count];
    }
    return list;
}

MixerStatus Terminal::mixerStatus() const {
    const auto percent = [](float value) { return static_cast<unsigned>(limited(value) * 100 + 0.5f); };
    MixerStatus result{{}, percent(masterLevel_), percent(sendLevel_), percent(masterPeak_), percent(sendPeak_),
                       delayMilliseconds_, percent(delayFeedback_), percent(numberedDroneLevel_),
                       percent(extraDroneLevel_), extraDroneMuted_, 0, waitingMask()};
    for (unsigned layer = 0; layer < slotCount; ++layer) {
        const auto& track = tracks_[layer];
        const unsigned channel = track.channel;
        if (!channel) continue;
        const auto& strip = channels_[channel - 1];
        const auto& cue = performance_[layer];
        unsigned pattern = track.pattern;
        if (track.pattern == Groove) {
            if (!track.grooveId) pattern = grooveDisplay + grooveCount;
            else if (track.id) pattern = grooveDisplay + track.grooveId - 1;
        }
        if (track.synth.solo) result.solos |= 1u << (channel - 1);
        result.channels[channel - 1] = {roleFor(layer, track) + 1u, percent(strip.level), percent(strip.send),
                                       percent(strip.peak), percent(sidechains_[layer].monitor),
                                       pattern, trackSound(layer), track.cycle,
                                       (track.transport == Active ? (step_ - track.origin) % track.cycle : track.heldStep) + 1,
                                       static_cast<unsigned>(track.steps), static_cast<unsigned>(track.steps >> 32),
                                       percent(cue.gain), percent(cue.target), cue.remaining != 0, track.id, track.transport};
    }
    return result;
}

} // namespace seed
