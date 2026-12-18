#pragma once

namespace seed {

struct HelpEntry { const char* example; const char* description; };
struct HelpPage { const char* title; HelpEntry entries[4]; };

inline constexpr HelpPage commandHelp[] = {
    {"Start playing", {
        {"kick1 808 techno4", "Create a track with its ID, engine and pattern."},
        {"kick2 sub techno4", "Add another kick on its own channel."},
        {"kick2 pause / kick2 play", "Hold or resume only one track. The rest keeps playing."},
        {"kick2 stop / kick2 del", "Stop and rewind one track, or delete it and free the channel."},
    }},
    {"Presets and sessions", {
        {"preset acid / preset house", "Start a fresh mix. Try preset dusk for a drone. Save your current work first."},
        {"save 1 / load 1", "Use slots 1 to 4. Load recalls settings and bindings, then play starts bar one."},
        {"chords am f c g", "Loop up to eight bars. Use chords off to return to the session key."},
        {"Fn+Space / Alt+Space", "Use Fn+Space on the Cardputer or Alt+Space in the browser to pause or resume."},
    }},
#ifndef __wasm__
    {"Cardputer library", {
        {"genre A1 / study D8 / cross B4", "Load an editable scene. Save your work first."},
        {"bank / orbit / timeline", "Open the library or a live view. Q returns to the console."},
        {"chain study A7 A8", "Play pads in sequence. Omit the pads to hear the full bank."},
        {"sample capture / sample builtin", "Capture 8192 output samples during playback or restore the vowel."},
    }},
    {"Cardputer shortcuts", {
        {"Empty prompt: Enter opens library", "Browse without replacing the mix."},
        {"Library: W/S browse, A/B play", "Choose a pair, then start one variation."},
        {"O Orbit / T Timeline / L Library", "In Orbit and Timeline use 1-8 to focus, M to toggle mute and P to toggle motion."},
        {"Q or Backspace exits a view", "Use Backspace on an empty line to close help, mix, grooves or binds."},
    }},
    {"Speaker diagnostics", {
        {"audio", "Open timing and queue counters on a physical Cardputer ADV."},
        {"audio reset", "Restart the counters without stopping playback."},
        {"Late: over 11609 us", "Count blocks over the render budget."},
        {"Empty: no queued audio", "Check for increases while listening. Backspace closes the panel."},
    }},
    {"Rhythm tools", {
        {"rhythm 2 12 1 4 7 11", "Set channel 2 to a twelve-step cycle and mark four hits."},
        {"map 2 velocity 95 40", "Alternate values over active hits. Try gate, note, chance, shift or ms."},
        {"answer 2 3 2", "Rotate channel 2's pattern by two steps onto channel 3."},
        {"patch 5 osc 6 / map 5 position 8 76", "Use 6 for grains, 7 for slices. Position controls sample start."},
    }},
#endif
    {"Synth and mixer", {
        {"kick1 tune 46 / kick1 decay 70", "Tune, attack, decay and tone accept 0 to 100. Tune centers on 50."},
        {"bass1 resonance 65", "Shape the filter of a 303 bass with resonance from 0 to 100."},
        {"bass1 accent 85 / bass1 slide 60", "Adjust the 303 accent and pitch glide."},
        {"kick1 solo / kick1 unsolo", "Isolate one or more tracks. Use kick1 step 5 to toggle a step."},
    }},
    {"Step editor", {
        {"hit 4 3 note c2", "Set channel 4, step 3. Use note off for generated pitch or clear to reset."},
        {"hit 4 3 velocity 80", "Velocity, gate and chance use 0 to 100. Gate 0 keeps the natural tail."},
        {"hit 4 3 shift -15", "Move a hit by -49 to +49 percent of a step. Bus swing delays even steps."},
        {"lock 4 3 cutoff 25", "Override a control on one step. Replace its value with off to remove."},
    }},
    {"Patch and bus", {
        {"patch 4 osc 2", "Osc 0 uses the engine. 1-5 are sine, saw, pulse, triangle and noise."},
        {"patch 4 blend 30", "Mix in oscillator two. Try second, detune, width, fm, sustain or release."},
        {"patch 4 mode 1", "Filter 0 legacy, 1 low, 2 high, 3 band. Use depth and target for LFO."},
        {"bus swing 30", "Try sync 1-4, verb, chorus, flanger, distort and limit."},
    }},
    {"Drums and sounds", {
        {"kick1 sub techno2", "Kick supports 808, 909 and sub. Edit hits with step."},
        {"clap1 808 house5", "Clap, snare, hats, shaker and percussion support 808 and 909."},
        {"closed_hat1 808 house5", "Each track uses its part of the same numbered pattern."},
        {"snare1 808 techno1", "Use house1 through house5 or techno1 through techno5."},
    }},
    {"Pitched tracks", {
        {"bass1 303 house5", "Bass supports 303 and 808."},
        {"lead1 pulse techno1", "Lead plays melody. Lead and pad support sine, triangle and pulse."},
        {"pad1 triangle techno1", "Pad plays chords. Use pad2 to add another layer."},
        {"bass1 808 techno1", "Change a track's engine and pattern using its existing ID."},
    }},
    {"Drones", {
        {"drone1 additive cosmic1", "Launch an additive scene. Choose cosmic1 through cosmic5."},
        {"drone2 additive cosmic2", "Layer a second drone alongside the first drone and the sequencer."},
        {"drone2 level 35", "Adjust one drone's level."},
        {"drone2 pause / drone2 play", "Use the same pause, play, stop, mute, unmute and del actions as sequenced tracks."},
    }},
    {"Session and kits", {
        {"pause / play / stop", "Pause, resume, or rewind. Stop keeps tracks. Legacy stop() clears them."},
        {"tempo 140", "Set the tempo from 40 to 240 BPM."},
        {"kit house2 / kick1 follow", "Choose a shared pattern and opt individual tracks into it."},
        {"mix / clear", "Inspect mixer channels, levels and sends. Use clear to return to the main mixer."},
    }},
    {"Numbered grooves", {
        {"groove1 set house rolling seed 42", "Set a recipe. Four groove IDs are available for the session."},
        {"bass1 303 groove1", "Attach a track to the recipe. Bound parts change together at the next bar."},
        {"grooves", "List the four recipe slots and their committed settings."},
        {"groove2 del", "Remove a recipe. Its tracks keep playing the last generated part."},
    }},
    {"Mixer and master", {
        {"kick2 level 35 / kick2 send 20", "Set a track level or its send to the shared delay from 0 to 100."},
        {"kick2 mute / kick2 unmute", "Silence or restore a track while its pattern advances. Add 2s for a sequencer fade."},
        {"vol 80 / vol up 3 / vol down 5", "Set the master level or change it by a number of points."},
        {"clip hard / clip soft", "Select hard or soft clipping on the master output."},
    }},
    {"Track effects", {
        {"kick1 cutoff 45", "Set the track cutoff from 0 to 100."},
        {"kick1 drive 20", "Set the track drive from 0 to 100."},
        {"kick1 tremolo 15", "Set the track tremolo from 0 to 100."},
        {"send_master(level=65,delay=90)", "Adjust the shared delay return and delay time."},
    }},
    {"Keys and hotkeys", {
        {"binds", "List bindings. By default, Fn with = or - changes master volume by five points."},
        {"bind fn + vol up 3 / bind fn - none", "Change a shortcut or remove it with none. The + selects the = key. Save a session to keep changes."},
        {"Tab / Enter / G0", "Complete a unique prefix, run a command, or stop the session."},
        {"Fn+; / Fn+.", "Browse help pages or command history. These are Up and Down on the Cardputer."},
    }},
    {"Advanced patterns", {
        {"clap(steps=(5,13),cycle=16)", "Set one-based steps in a cycle of 1-64 steps. Use clap(steps=()) to remove the track."},
        {"groove(family=house,seed=42)", "Generate a shared arrangement. Set pattern=groove on the tracks that should use it."},
        {"key(f#,minor) / key(off)", "Set major or minor harmony for generated pitches, or restore their original notes."},
        {"transpose(-12)", "Set an absolute pitch shift between -24 and +24 semitones."},
    }},
    {"Advanced routing", {
        {"filter((kick,bass),cutoff=45)", "Use filter=lowpass, highpass or off. Target one instrument, a list or all."},
        {"kick.cutoff(10-40,4s)", "Sweep from 10 to 40 in 4 seconds. Cutoff ranges from 0 to 100."},
        {"sidechain(source=kick,targets=bass)", "Use amount=0 to clear. send=0 silences the trigger and send=100 keeps it audible."},
        {"fade_out(kick) / fade_in(kick)", "Fade or restore the previous performance gain. Use seconds=1-300 to set the duration."},
    }},
    {"Drone scenes and tuning", {
        {"drone2 additive dark seed 42", "Use classic, dark, bright, sacred, cosmic, minimal, industrial or nature on either slot."},
        {"drone2 additive dark key detected", "Wait for a usable pitch from bass, lead and pad. Use analyze stop to cancel detection."},
        {"drone1 additive nature root a0", "Use an A0–A3 note or whole Hz from 28 to 220. The note a0 uses 27.5 Hz."},
        {"drone2 additive dark tuning drift", "Choose just, equal or drift. Default is just, or equal with key detected."},
    }},
    {"Drone shaping and recall", {
        {"drone1 additive dark air 60", "Air, drift, time, bloom, space, sub and volume accept values from 0 to 100."},
        {"drone2 additive sacred evolve 60", "Set evolution in seconds or journey in minutes. Use safe on to cap the scene's gain."},
        {"drone2 mutate 35", "Vary the running drone's pitch movement and timbre."},
        {"drone2 save 0 / drone2 load 0", "Store or recall a scene in one of ten session slots per drone."},
    }},
};

inline constexpr unsigned helpPageCount = sizeof commandHelp / sizeof *commandHelp;

} // namespace seed
