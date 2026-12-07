#pragma once

#include <cstdint>
#include <array>

namespace mdma {

enum class ScaleType : uint8_t {
    Major,
    MinorNatural,
    Dorian,
    Phrygian,
    Lydian,
    Mixolydian,
    PentatonicMajor,
    PentatonicMinor,
    HarmonicMinor,
    WholeTone,
    Hirajoshi,
    Blues,
    Chromatic,
    Count
};

// Scale intervals in semitones from root
constexpr int8_t SCALE_INTERVALS[static_cast<uint8_t>(ScaleType::Count)][12] = {
    // Major (Ionian)
    {0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19},
    // Minor Natural (Aeolian)
    {0, 2, 3, 5, 7, 8, 10, 12, 14, 15, 17, 19},
    // Dorian
    {0, 2, 3, 5, 7, 9, 10, 12, 14, 16, 15, 19},
    // Phrygian
    {0, 1, 3, 5, 7, 8, 10, 12, 13, 15, 17, 19},
    // Lydian
    {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19},
    // Mixolydian
    {0, 2, 4, 5, 7, 9, 10, 12, 14, 16, 17, 19},
    // Pentatonic Major
    {0, 2, 4, 7, 9, 12, 14, 16, 19, 21, 24, 26},
    // Pentatonic Minor
    {0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24, 27},
    // Harmonic Minor
    {0, 2, 3, 5, 7, 8, 11, 12, 14, 15, 17, 19},
    // Whole Tone
    {0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22},
    // Hirajoshi
    {0, 2, 3, 7, 8, 12, 14, 15, 19, 20, 24, 26},
    // Blues
    {0, 3, 5, 6, 7, 10, 12, 15, 17, 18, 19, 22},
    // Chromatic
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}
};

// Scale lengths (number of unique notes per octave)
constexpr uint8_t SCALE_LENGTHS[static_cast<uint8_t>(ScaleType::Count)] = {
    7, 7, 7, 7, 7, 7, 5, 5, 7, 6, 5, 6, 12
};

// Scale names
constexpr const char* SCALE_NAMES[static_cast<uint8_t>(ScaleType::Count)] = {
    "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian",
    "PentaMaj", "PentaMin", "HarmMin", "WholeTone", "Hirajoshi", "Blues", "Chromatic"
};

// Camelot wheel mapping
// Major keys (suffix B): 8B=Gb, 3B=Db, 10B=Ab, 5B=Eb, 12B=Bb, 7B=F, 2B=C, 9B=G, 4B=D, 11B=A, 6B=E, 1B=B
// Minor keys (suffix A): 5A=Eb, 12A=Bb, 7A=F, 2A=C, 9A=G, 4A=D, 11A=A, 6A=E, 1A=B, 8A=Gb, 3A=Db, 10A=Ab

constexpr uint8_t CAMELOT_MAJOR[12] = {8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1};  // C=8B, C#=3B, D=10B, etc.
constexpr uint8_t CAMELOT_MINOR[12] = {5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10}; // C=5A, C#=12A, D=7A, etc.

struct Scale {
    ScaleType type = ScaleType::MinorNatural;
    uint8_t root = 60; // Middle C

    Scale() = default;
    Scale(ScaleType t, uint8_t r) : type(t), root(r) {}

    // Get MIDI note for scale degree (can be negative or > scale length)
    uint8_t get_note(int degree) const {
        const int8_t* intervals = SCALE_INTERVALS[static_cast<uint8_t>(type)];
        uint8_t len = SCALE_LENGTHS[static_cast<uint8_t>(type)];
        int octave = degree / static_cast<int>(len);
        int idx = degree % static_cast<int>(len);
        if (idx < 0) { idx += len; octave--; }
        int note = root + intervals[idx] + octave * 12;
        return static_cast<uint8_t>(clamp_int(note, 0, 127));
    }

    // Get scale degree for a note (inverse)
    int get_degree(uint8_t note) const {
        const int8_t* intervals = SCALE_INTERVALS[static_cast<uint8_t>(type)];
        uint8_t len = SCALE_LENGTHS[static_cast<uint8_t>(type)];
        int diff = static_cast<int>(note) - static_cast<int>(root);
        int octave = diff / 12;
        int semitone = diff % 12;
        if (semitone < 0) { semitone += 12; octave--; }

        // Find closest interval
        for (uint8_t i = 0; i < len; ++i) {
            if (intervals[i] == semitone) {
                return octave * len + i;
            }
        }
        // Not in scale - return nearest
        int best = 0;
        int best_dist = 12;
        for (uint8_t i = 0; i < len; ++i) {
            int dist = abs(intervals[i] - semitone);
            if (dist < best_dist) {
                best_dist = dist;
                best = i;
            }
        }
        return octave * len + best;
    }

    // Get Camelot notation string
    void get_camelot(char* buf, size_t buf_size) const {
        uint8_t pitch_class = root % 12;
        bool is_major = (type == ScaleType::Major || type == ScaleType::Lydian || type == ScaleType::Mixolydian);
        uint8_t num = is_major ? CAMELOT_MAJOR[pitch_class] : CAMELOT_MINOR[pitch_class];
        snprintf(buf, buf_size, "%d%s", num, is_major ? "B" : "A");
    }

    static inline int clamp_int(int v, int min_v, int max_v) {
        return v < min_v ? min_v : (v > max_v ? max_v : v);
    }
};

} // namespace mdma