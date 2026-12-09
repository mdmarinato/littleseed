#pragma once
#include <stdint.h>
#include "drone.h"
#include "key_analysis.h"

namespace seed {

constexpr unsigned lineCapacity = 256;
constexpr unsigned mixerChannels = 8;

enum class Reply {
    Empty, Started, Queued, QueuedBar, Stopped, Help, Syntax, KickArguments,
    LayerArguments, TempoArguments, KitArguments, Updated, CutoffArguments,
    NeedsKick, EffectArguments, MixerArguments, ChannelUnavailable, GrooveArguments,
    PerformanceArguments, DroneStarted, DroneStopped, DroneArguments, DroneSlotEmpty,
    Analyzing, AnalysisFrozen, AnalysisArguments, DroneListening, QueueFull, LineTooLong,
    KeyArguments, TransposeArguments, StartRequired, StartHelp, SessionReady, Cleared,
    Paused, Resumed, TrackMuted, TrackUnmuted, TrackRequired, Tracks
};

const char* message(Reply reply);

inline constexpr char startCommand[] = "littleseed start";

class StartupPrompt {
public:
    Reply submit(const char* line);
    bool ready() const { return ready_; }

private:
    bool ready_ = false;
};

class Hotkeys {
public:
    enum Modifier { Function = 1, Control = 2, Shift = 4, Alternate = 8, Option = 16 };
    struct Match { const char* command; bool execute; };
    const char* configure(const char* line);
    const char* listing() const;
    bool isListing(const char* text) const { return text == listing_; }
    Match match(unsigned modifiers, char first, char second = 0) const;

private:
    struct Pad { unsigned chord = 0; char command[lineCapacity]{}; };
    Pad pads_[12]{
        {(Function << 16) | ('=' << 8), "master(delta=5)"},
        {(Function << 16) | ('-' << 8), "master(delta=-5)"},
    };
    mutable char listing_[12 * (lineCapacity + 40)]{};
};

struct Status {
    unsigned bpm, bar, beat, cutoff, target;
    bool running, ramping, queued;
    unsigned hits;
    bool paused = false, stopped = false, softClip = false, droneMuted = false;
};

struct ChannelStatus {
    unsigned instrument, level, send, peak, monitor;
    unsigned pattern, sound, cycle, step;
    unsigned stepsLow, stepsHigh;
    unsigned performanceGain, performanceTarget, fading;
};

struct MixerStatus {
    ChannelStatus channels[mixerChannels];
    unsigned masterLevel, sendLevel, masterPeak, sendPeak;
};

const char* instrumentName(unsigned instrument);
const char* patternName(unsigned pattern);
const char* soundName(unsigned sound);

class Terminal {
public:
    constexpr explicit Terminal(unsigned sampleRate)
        : rate_(sampleRate), stepPeriod_(sampleRate * 60), drone_(sampleRate), keyAnalysis_(sampleRate),
          attackSamples_(sampleRate / 500),
          pitchDecay_(1 - 55.0f / sampleRate),
          amplitudeDecay_(1 - 16.0f / sampleRate) {}
    Reply submit(const char* line);
    float sample();
    Status status() const;
    MixerStatus mixerStatus() const;
    DroneStatus droneStatus() const { return drone_.status(); }
    KeyStatus keyStatus() const { return keyAnalysis_.status(); }
    bool droneWaiting() const { return droneWaiting_; }

private:
    enum Layer { Kick, Clap, Snare, ClosedHat, OpenHat, Shaker, Percussion, Bass, Lead, Pad, LayerCount };
    enum class Kind { Track, Tempo, Kit, Filter, Effects, Groove, Mixer, Master, SendMaster, Send, Sidechain,
                      Mute, Fade, FadeOut, FadeIn, Return, Key, Transpose };
    enum FilterMode { Unchanged, Off, Lowpass, Highpass };
    enum Pattern { Default, Techno, House, Garage, Psytrance, Subculture, SubcultureAlt, Quantized, Shifted, ThreeAgainstFour, Groove, Manual, FirstNumbered };
    enum Variation { Straight, Rolling, Broken };
    enum Sound { Inherit, Sub, Drum808, Acid303 };
    enum class SessionScale { Off, Major, Minor };
    struct Notes { unsigned count = 0; uint8_t values[64]{}; };
    struct Track {
        uint64_t steps = 0;
        unsigned origin = 0;
        unsigned cycle = 16;
        unsigned channel = 0;
        Pattern pattern = Default;
        Sound sound = Inherit;
        int note = -1;
        Notes notes;
        bool enabled = false;
    };
    struct EffectEdit {
        int cutoff = -1, from = -1, to = -1, drive = -1, tremolo = -1;
        unsigned seconds = 0;
        FilterMode mode = Unchanged;
    };
    struct Effects {
        float cutoff = 100, from = 100, low = 0;
        unsigned target = 100, length = 0, elapsed = 0;
        float drive = 0, tremolo = 0;
        FilterMode mode = Off;
    };
    struct Action {
        Kind kind = Kind::Track;
        Layer layer = Kick;
        unsigned first = 0, second = 0, targets = 0;
        Track track;
        EffectEdit effects;
        int level = -1, send = -1, feedback = -1, semitones = 0;
        unsigned attack = 0, release = 0, delay = 0;
        bool changesPattern = false, changesCycle = false, changesNotes = false, legacyBeat = false;
    };
    struct GrooveSettings { Pattern family = House; Variation variation = Straight; unsigned seed = 0; };
    struct Channel { float level = 1, send = 0, peak = 0; };
    struct Performance {
        float gain = 1, target = 1, increment = 0, saved = 1;
        unsigned remaining = 0;
        bool canReturn = false;
    };
    struct Sidechain {
        unsigned targets = 0;
        float amount = 0, monitor = 1, attack = 0, release = 0, envelope = 0;
    };
    struct Voice {
        float phase[3]{}, increment[3]{};
        float envelope = 0, filter = 0, resonance = 0, pitch = 1;
        unsigned age = 0, notes = 0;
        Sound sound = Inherit;
    };
    static constexpr unsigned queueCapacity = 8;
    static constexpr unsigned delayCapacity = 16384;
    static Track preset(Layer layer, Pattern pattern);
    static Track generate(Layer layer, GrooveSettings groove);
    static bool editTrack(Track (&tracks)[LayerCount], const Action& action, unsigned step, GrooveSettings groove);
    static void changeGroove(GrooveSettings& groove, Track (&tracks)[LayerCount], const Action& action, unsigned step);
    static unsigned readLayer(class Input& input);
    static unsigned readTargets(class Input& input);
    static bool readEffectValue(class Input& input, int& field);
    static bool readFilterMode(class Input& input, FilterMode& mode);
    static bool parseEffects(class Input& input, Action& action, bool sweepAlias = false);
    static bool parseTrack(class Input& input, Action& action);
    static bool parseTrackShortcut(class Input& input, Action& action);
    static Sound readTrackSound(class Input& input, Layer layer);
    static bool parseGroove(class Input& input, Action& action);
    static bool parseKey(class Input& input, Action& action);
    static bool parseRouting(class Input& input, Action& action);
    static bool parsePerformance(class Input& input, Action& action);
    Reply submitDrone(class Input& input);
    void launchDrone(const DroneSettings& settings);
    void chooseDroneKey(DroneSettings& settings) const;
    void applyRouting(const Action& action);
    void applyPerformance(const Action& action);
    void editEffects(Layer layer, const EffectEdit& edit);
    float processEffects(Layer layer, float dry, float pulse);
    void applyQueued();
    void triggerStep();
    void trigger(Layer layer, unsigned step);
    unsigned sessionRoot(unsigned reference) const;
    Sound trackSound(Layer layer) const;
    void stop();
    Reply play();
    float layerSample(Layer layer);
    float noiseSample();
    float mix(const float (&inputs)[LayerCount], float droneSignal);

    unsigned rate_, stepPeriod_;
    Drone drone_;
    KeyAnalysis keyAnalysis_;
    DroneSettings droneSlots_[10]{};
    DroneSettings pendingDrone_, parkedDrone_;
    float droneGain_ = 1;
    unsigned savedDroneSlots_ = 0;
    bool droneWaiting_ = false, droneMuted_ = false, droneParked_ = false;
    unsigned bpm_ = 130, stepPhase_ = 0, step_ = 0, hits_ = 0;
    bool running_ = false, queueAtBar_ = false, paused_ = false, stopped_ = false, softClip_ = false;
    Track tracks_[LayerCount]{};
    Voice voices_[LayerCount]{};
    Effects effects_[LayerCount]{{40, 40, 0, 40, 0, 0, 0, 0, Lowpass}};
    GrooveSettings groove_;
    unsigned tonic_ = 0;
    SessionScale scale_ = SessionScale::Off;
    int transpose_ = 0;
    Channel channels_[mixerChannels]{};
    Performance performance_[LayerCount]{};
    Sidechain sidechains_[LayerCount]{};
    int16_t delayLine_[delayCapacity]{};
    unsigned delayWrite_ = 0, delayFilled_ = 0, delayMilliseconds_ = 120;
    float masterLevel_ = 1, sendLevel_ = 0.75f, delayFeedback_ = 0.25f;
    float masterPeak_ = 0, sendPeak_ = 0;
    Action queue_[queueCapacity]{};
    unsigned queued_ = 0;
    unsigned onsetDelay_[LayerCount]{}, delayedStep_[LayerCount]{};
    Sound kit_ = Inherit;
    uint32_t noise_ = 1;
    unsigned attackSamples_;
    float pitchDecay_, amplitudeDecay_;
};

} // namespace seed
