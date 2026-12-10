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
    {"Drums and sounds", {
        {"kick1 sub techno2", "Kick supports 808 and sub. Numbered patterns are fixed."},
        {"clap1 808 house5", "Clap, snare, hats, shaker and percussion support 808."},
        {"closed_hat1 808 house5", "Each track uses its part of the same numbered pattern."},
        {"snare1 808 techno1", "Use house1 through house5 or techno1 through techno5."},
    }},
    {"Pitched tracks", {
        {"bass1 303 house5", "Bass supports 303 and 808."},
        {"lead1 synth techno1", "Lead plays melody and pad plays chords."},
        {"pad1 synth techno1", "Use a second ID, such as pad2, to add another layer."},
        {"bass1 808 techno1", "Change a track's engine and pattern using its existing ID."},
    }},
    {"Drones", {
        {"drone1 additive cosmic1", "Launch an additive scene. Choose cosmic1 through cosmic5."},
        {"drone2 additive cosmic2", "Layer a second drone alongside the first drone and the sequencer."},
        {"drone2 level 35", "Adjust one drone's level."},
        {"drone2 pause / drone2 play", "Use the same pause, play, stop, mute, unmute and del actions as sequenced tracks."},
    }},
    {"Session and kits", {
        {"pause / play / stop", "Pause, resume, or rewind the session. Stop keeps track settings."},
        {"tempo 140", "Set the tempo from 40 to 240 BPM."},
        {"kit house2 / kick1 follow", "Choose a shared pattern and opt individual tracks into it."},
        {"mix / clear", "Inspect track IDs, engines, patterns and levels, or return to the mixer."},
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
        {"binds", "List the current bindings. Fn plus and minus adjust master volume by five points."},
        {"bind fn + vol up 3 / bind fn - none", "Change or remove a shortcut for the current session."},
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
    {"Advanced drone scenes", {
        {"analyze() / analyze(stop)", "Analyze the running pitched mix or freeze the last result."},
        {"drone(key=detected)", "Start a drone when a usable pitch is found."},
        {"drone(root=a2,voices=4)", "Set the drone root and number of voices. Use drone_mutate(amount=35) to vary it."},
        {"drone_save(0) / drone_load(0)", "Store or recall a scene in a session slot from 0 to 9."},
    }},
};

inline constexpr unsigned helpPageCount = sizeof commandHelp / sizeof *commandHelp;

} // namespace seed
