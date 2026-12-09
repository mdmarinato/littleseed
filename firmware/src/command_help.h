#pragma once

namespace seed {

struct HelpEntry { const char* example; const char* description; };
struct HelpPage { const char* title; HelpEntry entries[4]; };

inline constexpr HelpPage commandHelp[] = {
    {"Start playing", {
        {"kick / clap / bass", "Enter a track name to add it. Each track has a default sound and pattern."},
        {"kick(sound=808)", "Change how the kick sounds. Its pattern stays the same."},
        {"kick(pattern=house)", "Change when the kick hits. Its sound stays the same."},
        {"stop", "Stop everything. G0 does the same on the Cardputer."},
    }},
    {"Drums and sounds", {
        {"kick(sound=808,pattern=house)", "Set both options in one command. Kick also supports sound=sub."},
        {"clap(pattern=house)", "House includes kick, clap and hats. Garage includes kick, snare and closed hat."},
        {"closed_hat / open_hat / shaker", "Each name adds a separate drum track."},
        {"snare / percussion", "Add a snare or a percussion track with its default pattern."},
    }},
    {"Pitched tracks", {
        {"bass(sound=303,pattern=shifted)", "Bass supports sound=303 or sound=808. Choose a pattern separately."},
        {"lead / pad", "Add a melody or chords. Use note=a1 or notes=(a1,c2,e2) to set pitches."},
        {"key(f#,minor) / key(off)", "Set major or minor harmony for generated pitches, or restore their original notes."},
        {"transpose(-12)", "Set an absolute pitch shift between -24 and +24 semitones."},
    }},
    {"Session and kits", {
        {"littleseed start / help", "Open the session. Type help to open this guide."},
        {"tempo(140) / kit(808)", "Set 40-240 BPM or choose default sounds for the session. kit(303) switches the bass default to 303."},
        {"kick && clap", "Enter both commands together. Track edits during playback take effect at the next bar."},
        {"clear", "Clear feedback while playback continues."},
    }},
    {"Pattern editing", {
        {"kick(pattern=default)", "Return to the default kick pattern."},
        {"clap(steps=(5,13),cycle=16)", "Set one-based steps in a cycle of 1-64 steps."},
        {"clap(steps=())", "Remove the track and free its mixer channel."},
        {"groove(family=house,seed=42)", "Advanced. Generate a shared arrangement. Set pattern=groove on the tracks that should use it."},
    }},
    {"Effects and mixer", {
        {"filter((kick,bass),cutoff=45)", "Use filter=lowpass, highpass or off. Target one track, a list or all."},
        {"kick.cutoff(10-40,4s)", "Sweep from 10 to 40 in 4 seconds. Cutoff ranges from 0 to 100."},
        {"fx(all,drive=20,tremolo=15)", "Set drive and tremolo from 0 to 100. Track calls also accept effects."},
        {"mixer(club) / master(level=85)", "Select clean or club. A track accepts channel=1-8, level and send."},
    }},
    {"Routing and performance", {
        {"send(kick,level=20)", "Set the channel send. Use send_master(level=65,delay=90,feedback=30) for the delay."},
        {"sidechain(source=kick,targets=(bass))", "Use amount=0 to clear. send=0 silences the trigger and send=100 keeps it audible."},
        {"mute(kick) / fade_out(kick)", "Fade with seconds=1-300. Use fade((kick,bass),to=40,seconds=4) for a target level."},
        {"fade_in(kick) / return(kick)", "Restore the previous audible performance gain."},
    }},
    {"Drone and key analysis", {
        {"drone / drone_stop", "Start the drone alongside the sequence or stop only the drone."},
        {"analyze() / drone(key=detected)", "Listen to pitched tracks. Start a drone when a usable pitch is found. analyze(stop) freezes analysis."},
        {"drone(root=a2,voices=4)", "Set the drone root and number of voices. Use drone_mutate(amount=35) to vary it."},
        {"drone_save(0) / drone_load(0)", "Store or recall a scene in a session slot from 0 to 9."},
    }},
    {"Keys and hotkeys", {
        {"hotkey(fn+4,return(kick))", "Paste an assigned command with Fn. Use Ctrl plus Fn to run it immediately."},
        {"hotkey(fn+4,clear)", "Clear a pad. Up and Down recall command history when help is closed."},
        {"Shift+9 / Shift+0 / Shift+7", "Enter parentheses and ampersands. Enter runs a command. G0 stops playback."},
        {"Fn+; / Fn+.", "Browse help pages. On the Cardputer these are Up and Down."},
    }},
};

inline constexpr unsigned helpPageCount = sizeof commandHelp / sizeof *commandHelp;

} // namespace seed
