#include "../firmware/src/session.h"
#include "../firmware/src/command_help.h"

namespace {
seed::Terminal terminal(48000);
char input[seed::lineCapacity];
float output[128], right[128];
static_assert(sizeof(seed::Step) == 5 && sizeof(seed::Lane) == 340 && sizeof(seed::Lock) == 4);
unsigned snapshot[19];
seed::Session session;
seed::ChannelControls controls;
static_assert(sizeof controls == 11 * sizeof(unsigned));
seed::MixerStatus mixer;
seed::DroneStatus drone;
seed::KeyStatus key;
seed::Hotkeys hotkeys;
seed::StartupPrompt startup;
bool hotkeyExecute;
char grooveText[seed::grooveCount * sizeof(seed::GrooveList::rows[0]) + 1];
static_assert(sizeof(seed::ChannelStatus) == 16 * sizeof(unsigned));
static_assert(sizeof(seed::MixerStatus) == 139 * sizeof(unsigned));
static_assert(sizeof(seed::DroneStatus) == 10 * sizeof(unsigned));
static_assert(sizeof(seed::KeyStatus) == 5 * sizeof(unsigned));
}

#define EXPORTED(name) extern "C" __attribute__((export_name(#name)))

EXPORTED(seed_init) void seed_init(unsigned rate) { terminal = seed::Terminal(rate); }
EXPORTED(seed_input) char* seed_input() { return input; }
EXPORTED(seed_input_capacity) unsigned seed_input_capacity() { return seed::lineCapacity; }
EXPORTED(seed_help_count) unsigned seed_help_count() { return seed::cardCount; }
EXPORTED(seed_help_lookup) int seed_help_lookup() { return seed::lookupHelp(input); }
EXPORTED(seed_help_group) unsigned seed_help_group(unsigned i) {
    return i < seed::cardCount ? static_cast<unsigned>(seed::cards[i].group) : 8;
}
EXPORTED(seed_help_title) const char* seed_help_title(unsigned group) {
    return group < 8 ? seed::helpGroups[group] : "";
}
EXPORTED(seed_help_entry) const char* seed_help_entry(unsigned i, bool description) {
    if (i >= seed::cardCount) return "";
    return description ? seed::cards[i].description : seed::cards[i].example;
}

EXPORTED(seed_startup_submit) const char* seed_startup_submit() {
    input[seed::lineCapacity - 1] = '\0';
    return seed::message(startup.submit(input));
}

EXPORTED(seed_startup_ready) bool seed_startup_ready() { return startup.ready(); }

EXPORTED(seed_submit) const char* seed_submit() {
    input[seed::lineCapacity - 1] = '\0';
    const auto reply = terminal.submit(input);
    if (reply != seed::Reply::Grooves) return seed::message(reply);
    char* out = grooveText;
    const auto list = terminal.grooveList();
    for (const auto& row : list.rows) {
        if (out != grooveText) *out++ = '\n';
        for (const char* text = row; *text; ++text) *out++ = *text;
    }
    *out = '\0';
    return grooveText;
}

EXPORTED(seed_render) float* seed_render() {
    for (unsigned i = 0; i < 128; ++i) {
        terminal.frame = i;
        const auto mono = terminal.sample();
        output[i] = mono - terminal.side();
        right[i] = mono + terminal.side();
    }
    terminal.frame = 0;
    return output;
}

EXPORTED(seed_status) unsigned* seed_status() {
    const auto s = terminal.status();
    snapshot[0] = s.bpm;
    snapshot[1] = s.bar;
    snapshot[2] = s.beat;
    snapshot[3] = s.cutoff;
    snapshot[4] = s.target;
    snapshot[5] = s.running;
    snapshot[6] = s.ramping;
    snapshot[7] = s.queued;
    snapshot[8] = s.hits;
    snapshot[9] = s.paused;
    snapshot[10] = s.stopped;
    snapshot[11] = s.softClip;
    snapshot[12] = s.droneMuted;
    snapshot[13] = s.droneTrack;
    snapshot[14] = s.droneTransport;
    snapshot[15] = s.extraDroneState;
    snapshot[16] = s.chord;
    snapshot[17] = s.chordIndex;
    snapshot[18] = s.chordCount;
    return snapshot;
}

EXPORTED(seed_mixer) const seed::MixerStatus* seed_mixer() {
    mixer = terminal.mixerStatus();
    return &mixer;
}

EXPORTED(seed_instrument_name) const char* seed_instrument_name(unsigned id) { return seed::instrumentName(id); }
EXPORTED(seed_pattern_name) const char* seed_pattern_name(unsigned id) { return seed::patternName(id); }
EXPORTED(seed_sound_name) const char* seed_sound_name(unsigned id) { return seed::soundName(id); }

EXPORTED(seed_drone) const seed::DroneStatus* seed_drone(unsigned slot) {
    drone = terminal.droneStatus(slot == 1);
    return &drone;
}

EXPORTED(seed_drone_mood) const char* seed_drone_mood(unsigned id) { return seed::droneMoodName(id); }
EXPORTED(seed_drone_scale) const char* seed_drone_scale(unsigned id) { return seed::droneScaleName(id); }
EXPORTED(seed_drone_tuning) const char* seed_drone_tuning(unsigned id) { return seed::droneTuningName(id); }
EXPORTED(seed_drone_phase) const char* seed_drone_phase(unsigned id) { return seed::dronePhaseName(id); }

EXPORTED(seed_key) const seed::KeyStatus* seed_key() {
    key = terminal.keyStatus();
    return &key;
}

EXPORTED(seed_drone_waiting) unsigned seed_drone_waiting() { return terminal.droneWaiting(); }

EXPORTED(seed_hotkey_configure) const char* seed_hotkey_configure() {
    input[seed::lineCapacity - 1] = '\0';
    return hotkeys.configure(input);
}

EXPORTED(seed_hotkey_match) const char* seed_hotkey_match(unsigned modifiers, int first, int second) {
    const auto match = hotkeys.match(modifiers, static_cast<char>(first), static_cast<char>(second));
    hotkeyExecute = match.execute;
    return match.command;
}

EXPORTED(seed_hotkey_execute) unsigned seed_hotkey_execute() { return hotkeyExecute; }

EXPORTED(seed_complete) bool seed_complete() { return seed::completeCommand(input); }

EXPORTED(seed_controls) const seed::ChannelControls* seed_controls(unsigned channel) {
    controls = terminal.controls(channel);
    return &controls;
}

EXPORTED(seed_buffer) uint8_t* seed_buffer() { return session.bytes; }
EXPORTED(seed_capacity) unsigned seed_capacity() { return session.capacity; }
EXPORTED(seed_pack_keys) unsigned seed_pack_keys() {
    session.packKeys(hotkeys);
    return session.size;
}
EXPORTED(seed_restore_keys) bool seed_restore_keys(unsigned size) {
    session.size = size;
    return session.restoreKeys(hotkeys);
}
EXPORTED(seed_save) unsigned seed_save(unsigned size) {
    session.size = size;
    return session.save(terminal) ? session.size : 0;
}
EXPORTED(seed_load) bool seed_load(unsigned size) {
    session.size = size;
    return session.load(terminal);
}

EXPORTED(seed_chord) unsigned seed_chord(unsigned index) { return terminal.chordAt(index); }

EXPORTED(seed_right) float* seed_right() { return right; }
EXPORTED(seed_lane) const seed::Lane* seed_lane(unsigned channel) {
    return channel && channel <= 8 ? &terminal.studio().lanes[channel - 1] : nullptr;
}
EXPORTED(seed_bus) const uint8_t* seed_bus() { return terminal.studio().bus; }
EXPORTED(seed_locks) const seed::Lock* seed_locks() { return terminal.studio().locks; }
EXPORTED(seed_lock_count) unsigned seed_lock_count() { return terminal.studio().count; }
EXPORTED(seed_events) const seed::Terminal::NoteEvent* seed_events() { return terminal.events; }
EXPORTED(seed_take_events) unsigned seed_take_events() {
    const auto count = terminal.eventCount;
    terminal.eventCount = 0;
    return count;
}
EXPORTED(seed_until_bar) unsigned seed_until_bar() { return terminal.untilBar(); }

EXPORTED(seed_piano) const uint8_t* seed_piano(unsigned channel) {
    static uint8_t notes[192];
    terminal.piano(channel, notes);
    return notes;
}
