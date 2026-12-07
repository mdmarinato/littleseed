#pragma once

namespace seed {

inline float midiFrequency(unsigned midi) {
    constexpr float octave[] = {8.175799f, 8.661957f, 9.177024f, 9.722718f, 10.300861f, 10.913382f,
                               11.562326f, 12.249857f, 12.978272f, 13.750000f, 14.567618f, 15.433853f};
    return octave[midi % 12] * (1u << (midi / 12));
}

inline const char* pitchName(unsigned pitchClass) {
    constexpr const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return pitchClass < 12 ? names[pitchClass] : "";
}

} // namespace seed
