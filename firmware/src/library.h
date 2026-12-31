#pragma once
#include "session.h"
#include <cstring>

namespace seed {
struct Scene {
    const char* title;
    const char* variation;
    unsigned bpm, bars, size;
    const char* data;
    SceneRhythm rhythms[mixerChannels];
};
inline constexpr Scene scenes[] = {
#include "factory_data.h"
};
struct Collection { const char *command, *title; unsigned offset, count; };
inline constexpr Collection collections[] = {
    {"genre", "GENRES", 0, 60}, {"study", "STUDIES", 60, 32}, {"cross", "CROSS", 92, 12}
};
static_assert(sizeof scenes / sizeof *scenes == 104);
constexpr unsigned noScene = 104;

inline int collection(const char*& line) {
    for (unsigned i = 0; i < 3; ++i) {
        const auto& bank = collections[i];
        unsigned n = std::strlen(bank.command);
        if (!std::strncmp(line, bank.command, n) && (line[n] == ' ' || !line[n])) {
            line += n;
            while (*line == ' ') ++line;
            return i;
        }
    }
    return -1;
}
inline unsigned address(const Collection& bank, const char*& text) {
    char row = *text;
    if (row >= 'a' && row <= 'h') row -= 'a' - 'A';
    if (row < 'A' || row > 'H' || text[1] < '1' || text[1] > '8' || (text[2] && text[2] != ' ')) return noScene;
    const unsigned index = (row - 'A') * 8 + (text[1] - '1');
    text += 2;
    while (*text == ' ') ++text;
    return index < bank.count ? bank.offset + index : noScene;
}

// Factory-only song recipes share the chain grammar. The persisted record
// contains addresses, not PCM, editable patterns or a session snapshot.
inline unsigned sceneOrder(const Collection& bank, const char* text, bool chain, uint8_t (&order)[64]) {
    unsigned count = 0;
    if (chain && !*text) {
        if (bank.count > sizeof order) return 0;
        for (unsigned i = 0; i < bank.count; ++i) order[count++] = bank.offset + i;
    }
    while (*text) {
        const unsigned which = address(bank, text);
        if (which == noScene || count == sizeof order || (count && !chain)) return 0;
        order[count++] = which;
    }
    return count;
}

class SongRecipe {
public:
    static constexpr unsigned prefixSize = 6; // "chain "
    static constexpr unsigned recordCapacity = lineCapacity - prefixSize - 1 + 5;
    enum class Operation { Invalid, Save, Play, Show };

    static Operation request(const char* text, unsigned& slot, const char*& recipe) {
        if (std::strncmp(text, "song ", 5)) return Operation::Invalid;
        text += 5;
        while (*text == ' ') ++text;
        const bool save = !std::strncmp(text, "save ", 5);
        const bool show = !std::strncmp(text, "show ", 5);
        if (!save && !show && std::strncmp(text, "play ", 5)) return Operation::Invalid;
        text += 5;
        while (*text == ' ') ++text;
        if (*text < '1' || *text > '4') return Operation::Invalid;
        slot = *text++ - '0';
        if (*text && *text != ' ') return Operation::Invalid;
        while (*text == ' ') ++text;
        recipe = text;
        if (save) return *recipe ? Operation::Save : Operation::Invalid;
        return *recipe ? Operation::Invalid : show ? Operation::Show : Operation::Play;
    }

    static unsigned pack(const char* recipe, uint8_t (&bytes)[recordCapacity]) {
        const auto length = std::strlen(recipe);
        if (length > recordCapacity - 5 || !valid(recipe)) return 0;
        bytes[0] = 1;
        std::memcpy(bytes + 1, recipe, length);
        const auto sum = checksum(bytes, length + 1);
        for (unsigned i = 0; i < 4; ++i) bytes[length + 1 + i] = sum >> (8 * i);
        return static_cast<unsigned>(length + 5);
    }

    static bool open(const uint8_t (&bytes)[recordCapacity], unsigned size, char (&command)[lineCapacity]) {
        if (size < 6 || size > recordCapacity || bytes[0] != 1) return false;
        const unsigned length = size - 5;
        const auto sum = checksum(bytes, length + 1);
        for (unsigned i = 0; i < 4; ++i) {
            if (bytes[length + 1 + i] != static_cast<uint8_t>(sum >> (8 * i))) return false;
        }
        if (std::memchr(bytes + 1, 0, length)) return false;
        std::memcpy(command, "chain ", prefixSize);
        std::memcpy(command + prefixSize, bytes + 1, length);
        command[prefixSize + length] = 0;
        return valid(command + prefixSize);
    }
private:
    static bool valid(const char* text) {
        const int bank = collection(text);
        uint8_t order[64];
        return bank >= 0 && sceneOrder(collections[bank], text, true, order);
    }
    static uint32_t checksum(const uint8_t* bytes, unsigned size) {
        uint32_t value = 2166136261u;
        for (unsigned i = 0; i < size; ++i) value = (value ^ bytes[i]) * 16777619u;
        return value;
    }
};

// The hardware and UART bridge share one transport, including the exact
// sample boundary between scenes. Only the audio task touches this object.
class Player {
public:
    unsigned current = noScene;
    void clear() { count_ = 0; current = prepared_ = noScene; }
    // Preflight the immutable next scene between blocks. No second engine or
    // writable session buffer is needed, and the old scene keeps its last sample.
    void prepare(Terminal& engine) {
        if (index_ + 1 >= count_ || prepared_ != noScene) return;
        const auto id = order_[index_ + 1];
        const auto& s = scenes[id];
        if (Session::validate(engine, reinterpret_cast<const uint8_t*>(s.data), s.size)) prepared_ = id;
    }
    Reply submit(Terminal& engine, const char* text) {
        if (!std::strncmp(text, "scene ", 6)) {
            if (count_) return Reply::StudioArguments;
            text += 6;
            while (*text == ' ') ++text;
            const auto length = std::strcspn(text, " ");
            char destination[24]{};
            if (!length || length >= sizeof destination || !text[length]) return Reply::StudioArguments;
            std::memcpy(destination, text, length);
            text += length;
            while (*text == ' ') ++text;
            const int bank = collection(text);
            if (bank < 0) return Reply::StudioArguments;
            const unsigned which = address(collections[bank], text);
            if (which == noScene || std::strncmp(text, "ch", 2) || text[2] < '1' || text[2] > '8')
                return Reply::StudioArguments;
            const unsigned channel = text[2] - '1';
            text += 3;
            while (*text == ' ') ++text;
            if (*text) return Reply::StudioArguments;
            return engine.borrowRhythm(destination, scenes[which].rhythms[channel]);
        }
        const bool chain = !std::strncmp(text, "chain ", 6);
        if (chain) text += 6;
        const int id = collection(text);
        if (id < 0) {
            if (chain) return Reply::StudioArguments;
            const auto reply = engine.submit(text);
            if (reply == Reply::Stopped || reply == Reply::PresetStarted ||
                reply == Reply::SessionReset) clear();
            return reply;
        }
        uint8_t order[64];
        const unsigned count = sceneOrder(collections[id], text, chain, order);
        if (!count || !launch(engine, order[0])) return Reply::StudioArguments;
        std::memcpy(order_, order, count);
        index_ = 0;
        count_ = chain ? count : 0;
        return Reply::PresetStarted;
    }
    template<unsigned N>
    void render(Terminal& engine, int16_t (&samples)[N]) {
        unsigned pos = 0;
        while (pos < N) {
            const unsigned left = count_ ? engine.untilBar() : 0;
            const unsigned frames = left && left < N - pos ? left : N - pos;
            const bool next = left && left == frames && engine.status().bar >= scenes[current].bars;
            for (unsigned j = 0; j < frames; ++j) samples[pos++] = static_cast<int16_t>(engine.sample() * 32767);
            if (next && (++index_ == count_ || !launch(engine, order_[index_]))) {
                engine.submit("stop");
                clear();
            }
        }
    }
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    // Same player/chain semantics, with an owner-only sample observation.
    // The callback must do bounded RAM bookkeeping, never radio/queue I/O.
    template<unsigned N,class Observe>
    void renderObserved(Terminal& engine,int16_t (&samples)[N],Observe observe) {
        unsigned pos=0;
        while (pos<N) {
            const unsigned left=count_?engine.untilBar():0;
            const unsigned frames=left&&left<N-pos?left:N-pos;
            const bool next=left&&left==frames&&engine.status().bar>=scenes[current].bars;
            for (unsigned j=0;j<frames;++j) {
                samples[pos++]=static_cast<int16_t>(engine.sample()*32767);
                observe(engine.midiClockState(),pos,false);
            }
            if (next) {
                if (++index_==count_ || !launch(engine,order_[index_])) {engine.submit("stop");clear();}
                observe(engine.midiClockState(),pos,engine.midiClockState().active);
            }
        }
    }
#endif
private:
    bool launch(Terminal& engine, unsigned id) {
        const auto& scene = scenes[id];
        const auto* bytes = reinterpret_cast<const uint8_t*>(scene.data);
        if (prepared_ == id) Session::applyValidated(engine, bytes, scene.size);
        else if (!Session::loadBytes(engine, bytes, scene.size)) return false;
        prepared_ = noScene;
        current = id;
        return engine.submit("play") == Reply::Resumed;
    }
    unsigned count_ = 0, index_ = 0, prepared_ = noScene;
    uint8_t order_[64]{};
};

inline bool gateAt(const ChannelStatus& t, unsigned step) {
    return ((step < 32 ? t.stepsLow : t.stepsHigh) >> (step % 32)) & 1;
}
inline unsigned rhythmLength(const ChannelStatus& t) {
    if (!t.stepsLow && !t.stepsHigh) return t.cycle;
    for (unsigned n = 1; n < t.cycle; ++n) {
        if (t.cycle % n) continue;
        unsigned i = n;
        while (i < t.cycle && gateAt(t,i) == gateAt(t,i%n)) ++i;
        if (i == t.cycle) return n;
    }
    return t.cycle;
}
inline uint64_t extendPeriod(uint64_t period, unsigned steps) {
    uint64_t a = period, b = steps;
    while (b) {
        const auto rest = a % b;
        a = b;
        b = rest;
    }
    return period / a * steps;
}
} // namespace seed
