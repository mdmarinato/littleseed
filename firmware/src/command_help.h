#pragma once

namespace seed {

struct HelpEntry { const char* example; const char* description; };
struct HelpPage { const char* title; HelpEntry entries[4]; };

inline constexpr HelpPage commandHelp[] = {
    {"Session", {
        {"littleseed start / --help", "Open the session. Use help, help(), --help or -h for this guide."},
        {"tempo(140) / stop()", "Set 40-240 BPM. Stop all tracks and drone with stop() or G0."},
        {"clear / cls", "Clear feedback while playback continues."},
        {"kick() && clap()", "Join compatible commands. Track edits during playback take effect at the next bar."},
    }},
    {"Drums and sounds", {
        {"kick.808.house", "Shortcut order is instrument, engine, pattern. This is the same as kick(house,808)."},
        {"kick(techno,sub) / kit(808)", "Choose 808 or sub for kick. kit(808) and kit(303) set session defaults."},
        {"clap(house) / snare(garage)", "Reference presets contain the parts present in their source patterns."},
        {"closed_hat() / open_hat()", "Use shaker() or percussion() for additional rhythmic layers."},
    }},
    {"Pitched tracks", {
        {"bass.303.shifted", "Bass supports 303 or 808. Presets include quantized and shifted."},
        {"lead(subculture_alt) / pad()", "Play melodic or chord tracks. Use note=a1 or notes=(a1,c2,e2)."},
        {"key(f#,minor) / key(off)", "Set major or minor harmony for generated pitches, or restore their original notes."},
        {"transpose(-12)", "Set an absolute pitch shift between -24 and +24 semitones."},
    }},
    {"Patterns", {
        {"groove(house,seed=42)", "Families are house, techno, garage, psytrance and subculture."},
        {"kick(groove) / bass.303.groove", "Use a shared groove. Add variation=straight, rolling or broken to groove()."},
        {"clap(steps=(5,13),cycle=16)", "Set one-based steps in a cycle of 1-64 steps."},
        {"clap(steps=())", "Remove the track and free its mixer channel."},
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
        {"drone(root=a2,seed=42,voices=4)", "Play the drone alongside other tracks. Set mood, scale, tuning and volume as needed."},
        {"analyze() / drone(key=detected)", "Listen to pitched tracks. Start a drone when a usable pitch is found. analyze(stop) freezes analysis."},
        {"drone_mutate(35) / drone_stop()", "Vary the drone or fade it out while the sequencer continues."},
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
