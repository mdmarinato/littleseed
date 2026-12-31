#pragma once

namespace seed {

// Each example is one editable line. No keyboard labels or alternatives are
// inserted into a user's command. Categories are in physical key order.
enum HelpGroup { Play, Tracks, Sound, Rhythm, Mix, Drones, Sessions, Device };
inline constexpr const char* helpGroups[] = {
    "Play", "Tracks", "Sound", "Rhythm", "Mix", "Drones", "Sessions", "Device"
};
struct HelpCard { HelpGroup group; const char* example; const char* description; };
inline constexpr char audioCommand[] = "audio";
inline constexpr HelpCard cards[] = {
    {Play, "play", "Start at bar one or resume. Fn+Space toggles playback. Use Alt+Space in Studio."},
    {Play, "pause", "Hold the entire mix in place. Use play to continue."},
    {Play, "stop", "Rewind and keep all tracks. G0 also stops playback."},
    {Play, "preset acid", "Replace the mix. Save first. Try acid, house or dusk."},
    {Play, "tempo 140", "Set the tempo from 40 to 240 BPM."},
#ifndef __wasm__
    {Play, "bank", "Open the current pair. W/S browses, A/B loads and Enter returns."},
    {Play, "genre B8", "Replace the mix with one of 60 genre variations. Save first."},
    {Play, "study D8", "Load one of 32 listening exercises. Save first."},
    {Play, "cross B4", "Load one of 12 crossover variations. Save first."},
    {Play, "chain study A7 A8", "Replace the mix and play in order. Omit the addresses for a full bank."},
    {Play, "scene kick1 genre A1 ch1", "Copy the rhythm into one existing track on the next bar."},
    {Play, "orbit", "Watch patterns as rings. 1-8 selects a channel. M mutes, F folds, P toggles motion."},
    {Play, "timeline", "Watch upcoming steps. O opens Orbit, L opens Library, Q returns."},
#endif
    {Tracks, "kick1 808 techno4", "Create a kick with an ID, engine and pattern. Try 808, 909 or sub."},
    {Tracks, "kick2 sub techno4", "Layer a second kick. Up to eight sequencer channels share the mixer."},
    {Tracks, "kick2 pause", "Hold one track. Use kick2 play to resume."},
    {Tracks, "kick2 stop", "Rewind one track and keep its settings."},
    {Tracks, "kick2 del", "Delete the second kick and free its mixer channel."},
    {Tracks, "kick1 sound 909", "Change the engine for the next hit and keep the rhythm."},
    {Sound, "bass1 303 house5", "Add a 303 or 808 bass. Try bass1 resonance 65, accent 85 or slide 60."},
    {Sound, "lead1 pulse techno1", "Start a melody. Lead and pad support sine, triangle and pulse."},
    {Sound, "pad1 triangle techno1", "Play chords on a pad. Add pad2 for another layer."},
    {Sound, "pad1 voicing first", "Reorder generated chord tones. Try root, first, second or open. Not saved."},
#ifndef __wasm__
    {Sound, "pad1 tie on", "Hold a matching pad chord through a borrowed scene downbeat."},
#endif
    {Sound, "clap1 808 house5", "Clap, snare, hats, shaker and percussion accept 808 and 909."},
    {Sound, "closed_hat1 909 house5", "Each track plays its own part of the shared pattern."},
    {Sound, "snare1 808 techno1", "Try house1 to house5 or techno1 to techno5."},
    {Sound, "kick1 tune 46", "Tune, attack, decay and tone use 0 to 100. Tune centers on 50."},
    {Sound, "patch 4 osc 2", "Use the stock engine (0), sine (1), saw (2), pulse (3), triangle (4) or noise (5)."},
    {Sound, "patch 4 blend 30", "Blend in oscillator two from 0 to 100. Try detune, width or fm."},
    {Sound, "patch 4 mode 1", "Filter modes are legacy (0), low (1), high (2) and band (3)."},
    {Sound, "kick1 cutoff 45", "Set cutoff from 0 to 100. Try kick1 cutoff down 5 while playing."},
#ifndef __wasm__
    {Sound, "sample capture", "Record 8192 output samples. Use sample builtin to restore the vowel."},
    {Sound, "sample reverse", "Reverse a stopped, completed take. Repeat to restore it."},
    {Sound, "sample trim", "Move exact leading silence to the tail. Stop first; quiet nonzero samples stay."},
    {Sound, "sample rotate 128", "Shift take left by frames. Negative shifts right. Stop first."},
    {Sound, "sample normalize 80", "Set take peak 1-100%. Max 16x boost. Stop first; save the original."},
    {Sound, "sample fade 64 128", "Fade in/out in frames. No overlap. Stop first; save the original."},
    {Sound, "sample crop 512 4096 32", "Keep frames start to end (excluded); zero-pad. Optional edge fade. Save original."},
    {Sound, "sample loop 512 4096 32", "Repeat range with optional crossfade (2+ frames). Stop first; save original."},
    {Sound, "patch 5 osc 6", "Choose grains (6) or slices (7). Try map 5 position 8 76."},
#endif
    {Rhythm, "groove1 set house rolling seed 42", "Set one of four recipes. Linked tracks change together on the next bar."},
    {Rhythm, "bass1 303 groove1", "Link the bass to the first groove. Create groove1 first."},
    {Rhythm, "grooves", "Show committed recipes and any pending changes."},
    {Rhythm, "groove2 del", "Remove a recipe. Linked tracks keep the last generated pattern."},
    {Rhythm, "kit house2", "Choose a shared pattern. Use kick1 follow to link a kick."},
    {Rhythm, "chords am f c g", "Loop up to eight bars. Use chords off to restore the original key."},
    {Rhythm, "kick1 step 5", "Toggle a hit. Steps start at 1; edits follow a queued pattern."},
    {Rhythm, "hit 4 3 note c2", "Set channel 4, step 3. Use note off for generated pitch."},
    {Rhythm, "hit 4 3 velocity 80", "Velocity, gate and chance use 0 to 100. Gate 0 preserves the natural tail."},
    {Rhythm, "hit 4 3 shift -15", "Move a hit by -49 to +49 percent of a step."},
    {Rhythm, "lock 4 3 cutoff 25", "Override cutoff for one step. Replace 25 with off to remove the lock."},
#ifndef __wasm__
    {Rhythm, "rhythm 2 12 1 4 7 11", "Set four hits over twelve steps on channel 2."},
    {Rhythm, "map 2 velocity 95 40", "Alternate values across hits. Try gate, note, chance, shift or ms."},
    {Rhythm, "answer 2 3 2", "Copy channel 2 to channel 3 and rotate the rhythm by two steps."},
#endif
    {Rhythm, "clap(steps=(5,13),cycle=16)", "Legacy pattern. Cycles span 1 to 64 steps. An empty list deletes the track."},
    {Rhythm, "key(f#,minor)", "Set a major or minor key. Use key(off) to restore original pitches."},
    {Rhythm, "transpose(-12)", "Set an absolute pitch shift from -24 to +24 semitones."},
    {Mix, "mix", "Inspect levels, sends and playback states for tracks and drones."},
    {Mix, "kick1 level 35", "Set level from 0 to 100. Try kick1 level up 5 or kick1 send down 5."},
    {Mix, "gesture bass1 rec 1", "Capture numbered level, send and cutoff next bar. Use gesture bass1 play."},
    {Mix, "kick1 mute", "Mute while the rhythm advances. Use kick1 unmute to restore."},
    {Mix, "kick1 solo", "Isolate tracks together. Use kick1 unsolo to release one."},
    {Mix, "vol 80", "Set the master from 0 to 100. Try vol up 3 or vol down 5."},
    {Mix, "clip soft", "Choose soft or hard clipping at the master output."},
    {Mix, "undo", "Restore the last live step, level, send or cutoff without rewinding."},
    {Mix, "bus swing 30", "Delay even steps. Try verb, chorus, flanger, distort and limit."},
    {Mix, "send_master(level=65,delay=90)", "Adjust the shared delay return and delay time in milliseconds."},
    {Mix, "filter((kick,bass),cutoff=45)", "Legacy filter routing. Target one instrument, a list or all."},
    {Mix, "kick.cutoff(10-40,4s)", "Sweep cutoff from 10 to 40 over four seconds."},
    {Mix, "sidechain(source=kick,targets=bass)", "Duck bass on each kick. Use amount=0 to clear."},
    {Mix, "fade_out(kick)", "Fade the kick. Use fade_in(kick) to restore its previous gain."},
    {Drones, "drone1 additive cosmic1", "Start an additive layer. Choose cosmic1 to cosmic5."},
    {Drones, "drone2 additive cosmic2", "Layer an independent second drone alongside the sequencer."},
    {Drones, "drone2 level 35", "Set level from 0 to 100. Pause, play, stop, mute, unmute and del work too."},
    {Drones, "drone2 additive dark seed 42", "Choose a repeatable scene. Try bright, sacred, cosmic, industrial or nature."},
    {Drones, "drone2 additive dark key detected", "Wait for bass, lead or pad pitch. Use analyze stop to cancel."},
    {Drones, "drone1 additive nature root a0", "Use a note from A0 to A3 or whole Hz from 28 to 220."},
    {Drones, "drone2 additive dark tuning drift", "Choose just, equal or drift tuning."},
    {Drones, "drone1 additive dark air 60", "Air, drift, time, bloom, space, sub and volume accept 0 to 100."},
    {Drones, "drone2 additive sacred evolve 60", "Use seconds for evolve and minutes for journey. Safe on caps the gain."},
    {Drones, "drone2 mutate 35", "Vary pitch and timbre on the running drone."},
    {Drones, "drone2 save 0", "Save a drone in slot 0 to 9 for this session. Recall with drone2 load 0."},
    {Sessions, "save 1", "Overwrite local slot 1 to 4. Wait for pending changes to finish first."},
    {Sessions, "load 1", "Replace the mix from slot 1 to 4. Type play to start from bar one."},
#ifndef __wasm__
    {Sessions, "song save 1 genre A1 B2", "Save a factory chain recipe in song slot 1 to 4 without replacing the mix."},
    {Sessions, "song show 1", "Preview the saved factory chain without changing playback."},
    {Sessions, "song play 1", "Replace the mix and play the saved factory chain. Save the mix first."},
#endif
    {Sessions, "clear", "Clear feedback and keep the music, including any running chain."},
    {Sessions, "preset empty", "Erase the current mix and cancel the chain. Save first."},
    {Sessions, "stop()", "Legacy command. Deletes all tracks. Use stop to keep them."},
#ifndef __wasm__
    {Device, audioCommand, "Inspect speaker timing on the ADV. Late counts blocks over 11609 us."},
    {Device, "audio reset", "Reset timing without interrupting playback. Watch Empty and Underruns."},
#endif
    {Device, "binds", "Show shortcuts. Fn with = or - changes master volume by five points."},
    {Device, "bind fn + vol up 3", "Bind the = key. Use none to remove the shortcut. Save a slot to keep it."},
    {Device, "help kick", "Find examples by command. Try help groove or help drone."}
};
inline constexpr unsigned cardCount = sizeof cards / sizeof *cards;
inline constexpr int helpIndex = -1, noHelp = -2;

inline int firstCard(unsigned group) {
    for (unsigned i = 0; i < cardCount; ++i) if (cards[i].group == group) return int(i);
    return noHelp;
}
inline bool blank(char c) { return c == ' ' || c == '\t'; }
inline bool matches(const char* text, const char* token) {
    while (*token && *token == *text) { ++text; ++token; }
    while (blank(*text)) ++text;
    return !*token && !*text;
}
inline int lookupHelp(const char* line) {
    while (blank(*line)) ++line;
    if (matches(line, "littleseed --help") || matches(line, "littleseed -h") ||
        matches(line, "--help") || matches(line, "-h") || matches(line, "help()")) return helpIndex;
    if (line[0]!='h' || line[1]!='e' || line[2]!='l' || line[3]!='p') return noHelp;
    line += 4;
    if (*line && !blank(*line)) return noHelp;
    while (blank(*line)) ++line;
    if (!*line) return helpIndex;
    for (unsigned i = 0; i < cardCount; ++i) {
        const char* word = cards[i].example;
        const char* query = line;
        while (*query && !blank(*query) && *query == *word) { ++query; ++word; }
        if (*word && *word != ' ' && *word != '(' && (*word < '1' || *word > '8')) continue;
        while (blank(*query)) ++query;
        if (!*query) return int(i);
    }
    return noHelp;
}
struct HelpView {
    int card = helpIndex;
    void move(bool back) {
        if (card < 0) { card = back ? int(cardCount)-1 : 0; return; }
        const auto group = cards[card].group;
        const int first = firstCard(group);
        int end = first + 1;
        while (end < int(cardCount) && cards[end].group == group) ++end;
        if (back) card = card == first ? end - 1 : card - 1;
        else card = card + 1 == end ? first : card + 1;
    }
};
} // namespace seed
