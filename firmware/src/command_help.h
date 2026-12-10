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
        {"key(f#,minor) / key(off)", "Set major or minor harmony for generated pitches, or restore their original notes."},
        {"transpose(-12)", "Set an absolute pitch shift between -24 and +24 semitones."},
    }},
    {"Session and kits", {
        {"littleseed start / help", "Open the session. Type help to open this guide."},
        {"tempo 140 / kit house2", "Set BPM or pick a pattern for tracks that explicitly follow the kit."},
        {"kick1 follow / mix", "Follow the kit or inspect track IDs, engines, patterns and levels."},
        {"tracks / clear", "List engine, pattern and level for each track. Use clear to return to the mixer."},
    }},
    {"Pattern editing", {
        {"kick1 808 techno3", "Pick a numbered version for a different rhythm."},
        {"clap(steps=(5,13),cycle=16)", "Set one-based steps in a cycle of 1-64 steps."},
        {"clap(steps=())", "Remove the track and free its mixer channel."},
        {"groove(family=house,seed=42)", "Advanced. Generate a shared arrangement. Set pattern=groove on the tracks that should use it."},
    }},
    {"Effects and mixer", {
        {"filter((kick,bass),cutoff=45)", "Use filter=lowpass, highpass or off. Target one track, a list or all."},
        {"kick.cutoff(10-40,4s)", "Sweep from 10 to 40 in 4 seconds. Cutoff ranges from 0 to 100."},
        {"fx(all,drive=20,tremolo=15)", "Set drive and tremolo from 0 to 100. Track calls also accept effects."},
        {"master(level=85,clip=soft)", "Set output level and choose clip=hard or clip=soft."},
    }},
    {"Routing and performance", {
        {"send(kick,level=20)", "Set the channel send. Use send_master(level=65,delay=90,feedback=30) for the delay."},
        {"sidechain(source=kick,targets=(bass))", "Use amount=0 to clear. send=0 silences the trigger and send=100 keeps it audible."},
        {"mute(kick) / fade_out(kick)", "Fade with seconds=1-300. Use fade((kick,bass),to=40,seconds=4) for a target level."},
        {"fade_in(kick) / return(kick)", "Restore the previous audible performance gain."},
    }},
    {"Drone and key analysis", {
        {"drone1 additive cosmic1", "Launch a sustained scene. Address the drone with drone1 mute or drone1 unmute."},
        {"analyze() / drone(key=detected)", "Listen to pitched tracks. Start a drone when a usable pitch is found. analyze(stop) freezes analysis."},
        {"drone(root=a2,voices=4)", "Set the drone root and number of voices. Use drone_mutate(amount=35) to vary it."},
        {"drone_save(0) / drone_load(0)", "Store or recall a scene in a session slot from 0 to 9."},
    }},
    {"Keys and hotkeys", {
        {"binds", "List the current bindings. Fn plus and minus adjust master volume by five points."},
        {"bind fn + vol up 3", "Change the volume shortcut. Use bind fn + none to remove it."},
        {"Tab / Enter / G0", "Complete a unique prefix, run a command, or stop the session."},
        {"Fn+; / Fn+.", "Browse help pages. On the Cardputer these are Up and Down."},
    }},
};

inline constexpr unsigned helpPageCount = sizeof commandHelp / sizeof *commandHelp;

} // namespace seed
