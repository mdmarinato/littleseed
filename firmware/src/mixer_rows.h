#pragma once
#include "terminal.h"
#include <cstdio>

namespace seed {

// The slot number never shifts when a neighboring track is removed.
// Use 9 and 0 for the two drone slots on the ten-key number row.
struct MixerRow {
    unsigned slot, id, level;
    const char* name;
    const char* label;
    bool muted;
    char key() const { return "1234567890"[slot]; }
    bool drone() const { return slot >= mixerChannels; }
};
struct MixerRows {
    MixerRow rows[mixerChannels + 2]{};
    unsigned count = 0;

    MixerRows(const Status& status, const MixerStatus& mix, bool droneActive) {
        for (unsigned i = 0; i < mixerChannels; ++i) {
            const auto& ch = mix.channels[i];
            if (!ch.instrument) continue;
            const char* state = ch.transport == 1 ? "Paused" : ch.transport == 2 ? "Stopped" :
                ch.fading ? "Fading" : !ch.performanceTarget ? "Muted" : !ch.monitor ? "Trigger" :
                mix.solos ? (mix.solos & (1u << i) ? "Solo" : "Muted") : "";
            rows[count++] = {i, ch.trackId, ch.level, instrumentName(ch.instrument), state, !ch.performanceTarget};
        }
        for (unsigned i = 0; i < 2; ++i) {
            const bool waiting = mix.waiting & (1u << i);
            const bool active = i ? status.extraDroneState != 0 : droneActive || status.droneTrack;
            if (!active && !waiting) continue;
            const bool muted = i ? bool(mix.extraDroneMuted) : status.droneMuted;
            const bool held = i ? status.extraDroneState == 2 : status.droneTransport == 1;
            const bool parked = i ? status.extraDroneState == 3 : status.droneTransport == 2;
            const char* state = waiting ? "Waiting" : held ? "Paused" : parked ? "Stopped" :
                muted || mix.solos ? "Muted" : "";
            rows[count++] = {mixerChannels+i, i ? 2u : status.droneTrack || waiting ? 1u : 0u,
                i ? mix.extraDroneLevel : mix.droneLevel, "drone", state, muted};
        }
    }
    int find(char key) const {
        for (unsigned i = 0; i < count; ++i) if (rows[i].key() == key) return int(i);
        return -1;
    }
    static const char* toggle(const MixerRow& row, char (&line)[32]) {
        if (!row.id) return nullptr; // Legacy, unnumbered tracks use the command prompt.
        std::snprintf(line, sizeof line, "%s%u %s", row.name, row.id, row.muted ? "unmute" : "mute");
        return line;
    }
};
} // namespace seed
