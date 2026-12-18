#pragma once
#include "terminal.h"

namespace seed {

// The UI owns shortcuts and persistent storage. Only the audio task touches the
// sequencer. A slot moves between them as a bounded, versioned byte stream.
class Session {
public:
    static constexpr unsigned capacity = 12288;
    uint8_t bytes[capacity]{};
    unsigned size = 0;
    void packKeys(Hotkeys& keys);
    bool restoreKeys(Hotkeys& keys);
    bool save(Terminal& engine);
    bool load(Terminal& engine);
    static bool loadBytes(Terminal& engine, const uint8_t* bytes, unsigned size);
private:
    friend class Player;
    static bool validate(Terminal& engine, const uint8_t* bytes, unsigned size);
    static void applyValidated(Terminal& engine, const uint8_t* bytes, unsigned size);
    struct Cursor;
    static void bindings(Cursor& c, Hotkeys* keys);
    static void settings(Cursor& c, Terminal& engine);
};

} // namespace seed
