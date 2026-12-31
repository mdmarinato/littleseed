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
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    // Metadata only. This uses the existing full validation pass and must
    // run on the stopped audio owner. It never applies a record or keys.
    struct Info {
        uint32_t sourceHash=0;
        uint16_t bytes=0;
        uint8_t version=0,bpm=0,tracks=0;
        bool sampleReference=false; // includes dormant patches/locks
    };
    enum class InfoResult:uint8_t {Ok,RequireStop,Invalid};
    static InfoResult inspectStopped(Terminal& engine,const uint8_t* bytes,unsigned size,Info& info);
#endif
private:
    friend class Player;
    static bool validate(Terminal& engine, const uint8_t* bytes, unsigned size
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
                         ,Info* info=nullptr
#endif
    );
    static void applyValidated(Terminal& engine, const uint8_t* bytes, unsigned size);
    struct Cursor;
    static void bindings(Cursor& c, Hotkeys* keys);
    static void settings(Cursor& c, Terminal& engine);
};

} // namespace seed
