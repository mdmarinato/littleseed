#pragma once

#ifndef __wasm__
#include "session.h"
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace seed {

// Fixed-size, byte-copyable event for one native UI → audio-owner FIFO.
// No PCM or session bytes, dynamic pointer or storage operation in the event.
struct NativeEvent {
    enum class Kind : uint32_t { None, Save, Load, Take };
    Kind kind = Kind::None;
    uint32_t epoch = 0;
    char line[lineCapacity]{};

    static bool console(NativeEvent& out, const char* text) noexcept {
        if (!text) return false;
        unsigned length = 0;
        while (length < lineCapacity && text[length]) ++length;
        if (length == lineCapacity) return false;
        NativeEvent event{};
        std::memcpy(event.line, text, length);
        out = event;
        return true;
    }
    static NativeEvent session(Kind kind) noexcept {
        NativeEvent event{};
        event.kind = kind;
        return event;
    }
    static NativeEvent take(uint32_t epoch) noexcept {
        NativeEvent event{};
        event.kind = Kind::Take;
        event.epoch = epoch;
        return event;
    }
    bool isSession() const noexcept { return kind == Kind::Save || kind == Kind::Load; }

    // Owner only. UI owns the session stream before enqueue / after ACK.
    // Session save/load is deliberately separate from take transfer bytes.
    template<typename Player>
    bool serviceSession(Terminal& terminal, Session& session, Player& player) const {
        if (!isSession()) return false;
        const bool success = kind == Kind::Save ? session.save(terminal) : session.load(terminal);
        if (success && kind == Kind::Load) player.clear();
        return success;
    }
};
static_assert(std::is_trivially_copyable<NativeEvent>::value, "Native FIFO must copy events by value");
static_assert(sizeof(NativeEvent) <= lineCapacity + 8, "Native FIFO must not carry PCM or session payload");

} // namespace seed
#endif
