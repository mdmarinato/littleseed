export function readStatus(engine, readText) {
    const state = new Uint32Array(engine.memory.buffer, engine.seed_status(), 19);
    const [bpm, bar, beat, cutoff, target, running, ramping, queued, hits, paused, stopped, softClip, droneMuted, droneTrack, droneTransport, extraDroneState, chord, chordIndex, chordCount] = state;
    const mixer = new Uint32Array(engine.memory.buffer, engine.seed_mixer(), 137);
    const bus = new Uint8Array(engine.memory.buffer, engine.seed_bus(), 7).slice();
    const locks = new Uint8Array(engine.memory.buffer, engine.seed_locks(), engine.seed_lock_count() * 4).slice();
    const channels = [];
    for (let i = 0; i < 8; ++i) {
        const [instrument, level, send, peak, monitor, pattern, sound, cycle, step, stepsLow, stepsHigh,
            performanceGain, performanceTarget, fading, trackId, transport] = mixer.subarray(i * 16, (i + 1) * 16);
        if (!instrument) continue;
        const [tune, attack, decay, tone, resonance, accent, slide, solo, cutoff, drive, tremolo] =
            new Uint32Array(engine.memory.buffer, engine.seed_controls(i + 1), 11);
        const lane = new Uint8Array(engine.memory.buffer, engine.seed_lane(i + 1), 340).slice();
        const notes = new Uint8Array(engine.memory.buffer, engine.seed_piano(i + 1), 192).slice();
        channels.push({ notes, lane, tune, attack, decay, tone, resonance, accent, slide, solo, cutoff, drive, tremolo, channel: i + 1, level, send, peak, monitor, cycle, step, stepsLow, stepsHigh,
            performanceGain, performanceTarget, fading, trackId, transport,
            name: readText(engine.seed_instrument_name(instrument)),
            pattern: readText(engine.seed_pattern_name(pattern)),
            sound: readText(engine.seed_sound_name(sound)),
        });
    }
    const [masterLevel, sendLevel, masterPeak, sendPeak, delayMs, feedback, droneLevel, extraDroneLevel, extraDroneMuted] = mixer.subarray(128);
    const droneStatus = slot => {
        const [active, seed, root, voices, mood, scale, tuning, phase, seconds, peak] =
            new Uint32Array(engine.memory.buffer, engine.seed_drone(slot), 10);
        return active && !stopped ? { seed, root, voices, seconds, peak,
            mood: readText(engine.seed_drone_mood(mood)), scale: readText(engine.seed_drone_scale(scale)),
            tuning: readText(engine.seed_drone_tuning(tuning)), phase: readText(engine.seed_drone_phase(phase)),
        } : null;
    };
    const [listening, note, tonic, mode, confidence] =
        new Uint32Array(engine.memory.buffer, engine.seed_key(), 5);
    const chords = Array.from({length: chordCount}, (_, i) => engine.seed_chord(i));
    return { bus, locks, chords, bpm, bar, beat, cutoff, target, running, ramping, queued, hits, paused, stopped, softClip, droneMuted, droneTrack, droneTransport, extraDroneState, chord, chordIndex, chordCount,
        mixer: { channels, masterLevel, sendLevel, masterPeak, sendPeak, delayMs, feedback, droneLevel, extraDroneLevel, extraDroneMuted }, drone: droneStatus(0), secondDrone: droneStatus(1),
        key: { listening, note, tonic, mode, confidence }, droneWaiting: engine.seed_drone_waiting() };
}
