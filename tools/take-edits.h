#pragma once
#include "../firmware/src/terminal.h"
#include <cstring>

namespace take_edits {

// Restrict the edit pipeline to the existing take-edit console commands.
// The engine parser remains the authority for complete argument validation.
inline bool allowed(const char* text) {
    if (!text || std::strlen(text) >= seed::lineCapacity) return false;
    const auto blank = [](char c) { return c == ' ' || c == '\t'; };
    while (blank(*text)) ++text;
    if (std::strncmp(text, "sample", 6) || !blank(text[6])) return false;
    text += 6;
    while (blank(*text)) ++text;
    const char* end = text;
    while (*end && !blank(*end)) ++end;
    for (const auto* verb : {"reverse", "rotate", "trim", "normalize", "fade", "crop", "loop"})
        if (size_t(end - text) == std::strlen(verb) && !std::memcmp(text, verb, end - text)) return true;
    return false;
}

} // namespace take_edits
