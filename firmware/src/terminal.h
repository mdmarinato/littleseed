#pragma once
#include <stdint.h>
#include "studio.h"
#ifndef __wasm__
#include "sampler.h"
#endif
#include "drone.h"
#include "key_analysis.h"
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
#include "ble_midi.h"
#endif

namespace seed {

constexpr unsigned lineCapacity = 256;
constexpr unsigned mixerChannels = 8;
constexpr unsigned grooveCount = 4;

enum class Reply {
    Empty, Started, Queued, QueuedBar, Stopped, Help, Syntax, KickArguments,
    LayerArguments, TempoArguments, KitArguments, Updated, CutoffArguments,
    NeedsKick, EffectArguments, MixerArguments, ChannelUnavailable, GrooveArguments,
    PerformanceArguments, DroneStarted, DroneStopped, DroneArguments, DroneSlotEmpty,
    Analyzing, AnalysisFrozen, AnalysisArguments, DroneListening, QueueFull, LineTooLong,
    KeyArguments, TransposeArguments, StartRequired, StartHelp, SessionReady, Cleared,
    Paused, Resumed, TrackMuted, TrackUnmuted, TrackRequired, Tracks, Grooves,
    GrooveUnavailable, GroovePartUnavailable, ChordArguments, PresetArguments, PresetStarted, StudioArguments, LocksFull, SessionReset, LiveEditUndone, NoLiveEdit,
    GestureArguments, GestureEmpty, GestureReady, GestureArmed, GestureRecording, GestureQueued, GesturePlaying
#if defined(SEED_RTOS_TAKE_PROBE) && !defined(SEED_BLE_MIDI_PROBE) && !defined(SEED_USB_MIDI_PROBE)
    , AuditionArmed, AuditionRendered, AuditionRefused, AuditionCancelled
#endif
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

class Session;
class Hotkeys {
    friend class Session;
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
    unsigned droneTrack = 0, droneTransport = 0, extraDroneState = 0;
    unsigned chord = 0, chordIndex = 0, chordCount = 0;
};

struct ChannelStatus {
    unsigned instrument, level, send, peak, monitor;
    unsigned pattern, sound, cycle, step;
    unsigned stepsLow, stepsHigh;
    unsigned performanceGain, performanceTarget, fading;
    unsigned trackId, transport;
};

struct SceneRhythm {
    uint32_t low, high;
    uint8_t instrument, cycle;
    constexpr uint64_t steps() const { return uint64_t(low) | (uint64_t(high) << 32); }
};
static_assert(sizeof(SceneRhythm) == 12);

struct Controls {
    unsigned tune = 50, attack = 0, decay = 50, tone = 50, resonance = 45, accent = 35, slide = 0, solo = 0;
};
struct ChannelControls {
    Controls synth;
    unsigned cutoff, drive, tremolo;
};

struct MixerStatus {
    ChannelStatus channels[mixerChannels];
    unsigned masterLevel, sendLevel, masterPeak, sendPeak, delayMs, feedback;
    unsigned droneLevel, extraDroneLevel, extraDroneMuted;
    unsigned solos = 0, waiting = 0;
};

struct GrooveList { char rows[grooveCount][42]{}; };

const char* instrumentName(unsigned instrument);
const char* patternName(unsigned pattern);
const char* soundName(unsigned sound);
bool completeCommand(char (&line)[lineCapacity]);

class Terminal {
    friend bool completeCommand(char (&line)[lineCapacity]);
    friend class Session;
public:
    constexpr explicit Terminal(unsigned sampleRate)
        : rate_(sampleRate), stepPeriod_(sampleRate * 60),
          peakDecay_(1 - 5.0f / sampleRate), kickDecay_(1 - 14.0f / sampleRate), fadeStep_(200.0f / sampleRate),
          drone_(sampleRate), extraDrone_(sampleRate), keyAnalysis_(sampleRate),
          attackSamples_(sampleRate / 500), pitchDecay_(1 - 55.0f / sampleRate),
          drumPitchDecay_(1 - 68.0f / sampleRate), nineDecay_(1 - 6.0f / sampleRate),
          tonePole_(5600.0f / (sampleRate + 5600)), beaterPole_(15000.0f / (sampleRate + 15000)),
          bodyPole_(8800.0f / (sampleRate + 8800)), metalPole_(18000.0f / (sampleRate + 18000)),
          shellPole_(22500.0f / (sampleRate + 22500)), hatPole_(54000.0f / (sampleRate + 54000)),
          milliseconds_(1000.0f / sampleRate), secondsPerFrame_(1.0f / sampleRate),
          attackStep_(attackSamples_ ? 1.0f / attackSamples_ : 0) {}
    Reply submit(const char* line);
    float sample();
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    // Exact sequencer position: six MIDI clocks per sixteenth. No drone
    // clock, no transport mutation, and no BLE dependency in the engine.
    ble_midi::ClockState midiClockState() const {
        return {uint32_t(step_*6u+stepPhase_*6u/stepPeriod_),running_&&!paused_&&!stopped_,paused_&&running_};
    }
    void midiFollowerMode(bool enabled);
    void midiFollowerReset();
    void midiFollowerFirst();
    void midiFollowerTick();
    void midiFollowerPause();
    void midiFollowerResume();
    void midiFollowerTempo(unsigned bpm) {if(bpm>=40 && bpm<=240) bpm_=bpm;}
    bool midiFollowing() const {return midiFollowing_;}
    bool midiLocalNotesSet(bool enabled,unsigned lanes=ble_midi::mdmaLaneMask) {
        if(!ble_midi::validMdmaLanes(lanes)) return false;
        return midiNotes_.set(enabled && !midiFollowing_,lanes);
    }
    void midiLocalNotesReconcile() {midiNotes_.reconcile([&](unsigned slot){return midiNoteEligible(slot);});}
    template<class Emit> bool midiLocalNotesDrain(Emit emit) {return midiNotes_.drain(emit);}
#endif
    unsigned untilBar() const {
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
        if(midiFollowing_) return 0; // chain bar prediction is internal-clock only
#endif
        if (paused_ || stopped_ || !running_) return 0;
        return ((16 - step_ % 16) * stepPeriod_ - stepPhase_ + bpm_ * 4 - 1) / (bpm_ * 4);
    }
    void piano(unsigned channel, uint8_t* grid) const;
    float side() const { return side_; }
    const StudioData& studio() const { return studio_; }
#ifdef __wasm__
    struct NoteEvent { unsigned frame, channel, role, note, velocity, gate; };
    NoteEvent events[64]{};
    unsigned eventCount = 0, frame = 0;
#endif
#ifndef __wasm__
    uint8_t pulse(unsigned index) const { return pulses_[index]; }
    float fraction() const { return float(stepPhase_) / stepPeriod_; }
    const Sampler& sampler() const { return sampler_; }
    // A canonical take transfer belongs to the engine owner, between render
    // calls. External storage and the bounded buffer belong to the caller.
    // No queued mix changes, session data or renderer state are modified.
    enum class TakeResult { Ok, WrongRate, Busy, Incomplete, Invalid };
    TakeResult importTake(const uint8_t* bytes, unsigned length);
    TakeResult importTakePlan(const uint8_t* bytes,unsigned length,Sampler::TakePlan crop);
    TakeResult exportTake(uint8_t* bytes, unsigned length) const;
    struct SampleRoutes {
        static constexpr unsigned mapCapacity=9; // base + up to eight step positions
        enum class Source : uint8_t { Builtin, Capture, Take };
        struct Row {
            uint8_t instrument=0,id=0,osc=0,width=0,oscLocks=0,positionLocks=0,cycle=0;
            uint32_t blockedLow=0,blockedHigh=0;
            bool blocked(unsigned step) const {
                if (!step || step>64) return false;
                return step<=32 ? bool(blockedLow&(uint32_t(1)<<(step-1))) :
                                  bool(blockedHigh&(uint32_t(1)<<(step-33)));
            }
            bool melodic() const { return instrument>=Bass+1 && instrument<=Pad+1; }
            bool matches(const ChannelStatus& ch) const { return instrument==ch.instrument && id==ch.trackId; }
        };
        Row rows[mixerChannels]{};
        Source source=Source::Builtin;
        bool valid() const {
            if (source!=Source::Builtin && source!=Source::Capture && source!=Source::Take) return false;
            unsigned locks=0;
            for (const auto& r:rows) {
                if (r.instrument>LayerCount || r.id>mixerChannels || r.osc>7 || r.width>100 || r.cycle>64) return false;
                if (!r.instrument && (r.id || r.osc || r.width || r.oscLocks || r.positionLocks || r.cycle || r.blockedLow || r.blockedHigh)) return false;
                if (r.instrument && !r.cycle) return false;
                unsigned blocked=0;
                for (unsigned step=1;step<=64;++step) blocked+=r.blocked(step);
                if (blocked<r.oscLocks || blocked<r.positionLocks || blocked>unsigned(r.oscLocks)+r.positionLocks) return false;
                locks+=r.oscLocks+r.positionLocks;
            }
            return locks<=StudioData::capacity;
        }
    };
    static_assert(sizeof(SampleRoutes)<=136,"Sample routing metadata only");
    TakeResult inspectSampleRoutes(SampleRoutes& routes) const;
    TakeResult inspectTake(Sampler::TakeStats& stats) const;
    TakeResult inspectTakeEnvelope(Sampler::TakeEnvelope& envelope) const;
    TakeResult inspectWaveform(Sampler::Waveform& waveform, unsigned start = 0, unsigned end = Sampler::size) const;
    TakeResult inspectCutPoints(Sampler::CutPoints& points, unsigned start, unsigned end, unsigned radius = 64) const;
#endif
    Reply borrowRhythm(const char* track, const SceneRhythm& rhythm);
    Status status() const;
    MixerStatus mixerStatus() const;
    unsigned chordAt(unsigned i) const { return i < progression_.count ? progression_.chords[i] : 0; }
    ChannelControls controls(unsigned channel) const;
    GrooveList grooveList() const;
    DroneStatus droneStatus(bool extra = false) const { return (extra ? extraDrone_ : drone_).status(); }
    KeyStatus keyStatus() const { return keyAnalysis_.status(); }
    unsigned waitingMask() const { return unsigned(droneWaiting_[0]) | (unsigned(droneWaiting_[1]) << 1); }
    bool droneWaiting() const { return droneWaiting_[0] || droneWaiting_[1]; }

private:
    enum Layer { Kick, Clap, Snare, ClosedHat, OpenHat, Shaker, Percussion, Bass, Lead, Pad, LayerCount };
    enum class Kind { Track, Tempo, Kit, Filter, Effects, Groove, Mixer, Master, SendMaster, Send, Sidechain,
                      Mute, Fade, FadeOut, FadeIn, Return, Key, Transpose, Numbered, SessionPattern, GrooveDelete, Chords };
    enum class TrackOp { Launch, Level, Mute, Unmute, Pause, Stop, Play, Delete, Follow, Send, Cutoff, Drive, Tremolo, Accent, Slide, Tune, Attack, Decay, Tone, Resonance, Solo, Unsolo, Step, Engine, BorrowRhythm, Voicing, Tie };
    enum class Voicing : uint8_t { Root, First, Second, Open, Count };
    enum TrackTransport { Active, Held, Parked };
    enum class GestureMode : uint8_t { Empty, Armed, Recording, Ready, Queued, Playing };
    static constexpr unsigned slotCount = LayerCount + mixerChannels;
    enum FilterMode { Unchanged, Off, Lowpass, Highpass };
    enum Pattern : unsigned { Default, Techno, House, Garage, Psytrance, Subculture, SubcultureAlt, Quantized, Shifted, ThreeAgainstFour, Groove, Manual, FirstNumbered };
    // v1/v2 persisted numeric pattern identifiers; material can change,
    // but saved records and legacy commands must keep their addresses.
    static_assert(Default==0 && Techno==1 && House==2 && Garage==3 && Psytrance==4 &&
                  Subculture==5 && SubcultureAlt==6 && Quantized==7 && Shifted==8 &&
                  ThreeAgainstFour==9 && Groove==10 && Manual==11 && FirstNumbered==12,
                  "Persisted pattern identifiers must not change");
    enum Variation { Straight, Rolling, Broken };
    enum Sound { Inherit, Sub, Drum808, Acid303, Sine, Triangle, Pulse, Drum909 };
    enum class SessionScale { Off, Major, Minor };
    struct GrooveSettings { Pattern family = House; Variation variation = Straight; unsigned seed = 0; };
    struct GrooveRecipe {
        GrooveSettings settings;
        uint16_t steps[LayerCount]{};
        uint8_t cycles[LayerCount]{};
        bool defined = false;
    };
    struct Progression {
        uint8_t chords[8]{}; // 1-12 major, 13-24 minor
        unsigned count = 0, firstBar = 0;
    };
    struct Notes { unsigned count = 0; uint8_t values[64]{}; };
    struct Track {
        uint64_t steps = 0;
        unsigned origin = 0;
        unsigned cycle = 16;
        unsigned channel = 0;
        unsigned id = 0, heldStep = 0;
        Layer role = Kick;
        TrackTransport transport = Active;
        bool followsKit = false;
        Controls synth;
        Pattern pattern = Default;
        Sound sound = Inherit;
        unsigned grooveId = 0;
        GrooveSettings groove;
        int note = -1;
        Notes notes;
        bool enabled = false;
        Voicing voicing = Voicing::Root; // Live only; v1/v2 sessions recall root.
        bool tie = false;                // Native live setting, not serialized.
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
        float lastCutoff = -1, pole = 0;
    };
    struct Action {
        Kind kind = Kind::Track;
        Layer layer = Kick;
        TrackOp trackOp = TrackOp::Launch;
        unsigned trackId = 0;
        unsigned first = 0, second = 0, targets = 0;
        Track track;
        GrooveRecipe recipe;
        Progression progression;
        EffectEdit effects;
        int level = -1, send = -1, feedback = -1, semitones = 0;
        unsigned attack = 0, release = 0, delay = 0;
        bool changesPattern = false, changesCycle = false, changesNotes = false, legacyBeat = false;
    };
    struct LiveUndo {
        uint64_t steps = 0;
        float value = 0;
        Pattern pattern = Default;
        FilterMode filter = Unchanged;
        TrackOp op = TrackOp::Launch;
        unsigned slot = slotCount, grooveId = 0;
        bool followsKit = false;
    };
    struct Gesture {
        static constexpr unsigned params = 3, capacity = 64;
        static constexpr uint8_t absent = 255;
        uint8_t points[capacity][params]{};
        unsigned start = 0;
        uint8_t slot = 0, length = 0, overridden = 0, recorded = 0;
        FilterMode initialFilter = Off;
        bool restart = false;
        GestureMode mode = GestureMode::Empty;
    };
    static_assert(sizeof(Gesture) <= 224);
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
        float phase[3]{}, increment[3]{}, metalGain[3]{};
        float tune = 1, decayStep = 0, modStep = 0, releaseStep = 0;
        float attackStep = 0, colorMix = 0, depth = 0, sustain = 0;
        float pan = 0, punch = 0, blend = 0, detune = 1, fm = 0, width = 0;
        float noisePole = 0, strikeDecay = 1, glideDecay = 0;

        float previous = 0, retrigger = 0, body = 0, sheen = 0;
        float envelope = 0, filter = 0, resonance = 0, pitch = 1;
        unsigned age = 0, notes = 0;
        float glide = 0, accent = 0, bright = 0, color = 0;
        Sound sound = Inherit;
#ifndef __wasm__
        float cursor[3]{};
#endif
        float secondary[3]{}, velocity = 1, level = 1;
        unsigned gate = 0;
        uint8_t values[ParamCount]{};
        uint32_t locked = 0;
        bool needsEQ = false, hasEffects = false;
    };
    static constexpr unsigned queueCapacity = 8;
#ifdef __wasm__
    // A complete quarter note at 40 BPM even at 96 kHz.
    static constexpr unsigned delayCapacity = 144001;
#else
    static constexpr unsigned delayCapacity = 16384;
#endif
    static Track preset(Layer layer, Pattern pattern);
    static Track generate(Layer layer, GrooveSettings groove);
    static GrooveRecipe makeGroove(GrooveSettings settings);
    static void assignGroove(Track& track, Layer role, unsigned id, const GrooveRecipe& recipe);
    static bool editTrack(Track (&tracks)[slotCount], const Action& action, unsigned step, const GrooveRecipe& groove);
    bool changeGroove(GrooveRecipe (&grooves)[grooveCount], Track (&tracks)[slotCount], const Action& action, bool apply);
    static bool parseNumbered(class Input& input, Action& action);
    static Pattern readNumberedPattern(class Input& input);
    static unsigned numberedSlot(const Track (&tracks)[slotCount], const Action& action);
    static void useSessionPattern(Track (&tracks)[slotCount], Pattern pattern, unsigned step);
    bool editNumbered(Track (&tracks)[slotCount], const Action& action, Pattern pattern,
                      const GrooveRecipe (&grooves)[grooveCount], bool apply);
    static Layer roleFor(unsigned slot, const Track& track);
    static unsigned readLayer(class Input& input);
    static unsigned readTargets(class Input& input);
    static bool readEffectValue(class Input& input, int& field);
    static bool readFilterMode(class Input& input, FilterMode& mode);
    static bool parseEffects(class Input& input, Action& action, bool sweepAlias = false);
    static bool parseTrack(class Input& input, Action& action);
    static bool parseTrackShortcut(class Input& input, Action& action);
    static Sound readTrackSound(class Input& input, Layer layer);
    static bool parseGroove(class Input& input, Action& action);
    static bool readGrooveFamily(class Input& input, unsigned& family);
    static bool readVariation(class Input& input, unsigned& variation);
    static bool parseKey(class Input& input, Action& action);
    static bool parseRouting(class Input& input, Action& action);
    static bool parsePerformance(class Input& input, Action& action);
    Reply submitDrone(class Input& input);
    Reply submitNumberedDrone(class Input& input, bool extra);
    void launchDrone(const DroneSettings& settings);
    void launchNumberedDrone(bool extra, const DroneSettings& settings);
    Reply configureDrone(DroneSettings& settings, bool detected, bool numbered, bool extra);
    Reply editDroneScene(bool extra, bool numbered, bool mutate, bool save, unsigned value);
    void chooseDroneKey(DroneSettings& settings) const;
    void applyRouting(const Action& action);
    void applyPerformance(const Action& action);
    void editEffects(unsigned layer, const EffectEdit& edit);
    void refreshRouting();
    float processEffects(unsigned layer, float dry, unsigned stepPhase);
    void applyQueued();
    void triggerStep();
    void schedule(unsigned slot, bool anticipate);
    void syncControls(unsigned slot);
    void clearStudio();
#ifndef __wasm__
    Reply rhythmCommand(class Input& input, unsigned kind);
    Sampler sampler_;
    uint8_t pulses_[mixerChannels]{};
#endif
    Reply studioCommand(class Input& input, unsigned kind);
    Reply gestureCommand(class Input& input);
    static bool gestureTrack(class Input& input, Action& action);
    static constexpr unsigned gestureParam(TrackOp op) {
        return op == TrackOp::Level ? 0 : op == TrackOp::Send ? 1 : op == TrackOp::Cutoff ? 2 : Gesture::params;
    }
    void captureGesture(unsigned slot, TrackOp op);
    uint8_t gestureValue(unsigned param) const;
    void gestureStep();
    void haltGesture();
    void triggerTrack(unsigned slot);
    unsigned pitches(unsigned layer, unsigned step, uint8_t* notes) const;
    void trigger(unsigned layer, unsigned step);
    Reply submitLine(const char* line, const SceneRhythm* rhythm = nullptr);
    Reply submitArrangement(class Input input, const SceneRhythm* rhythm);
    void rememberLiveEdit(unsigned slot, TrackOp op);
    Reply undoLiveEdit();
    Reply startPreset(unsigned preset);
    void resetSession();
    unsigned chordIndex() const;
    unsigned currentChord() const;
    unsigned sessionRoot(unsigned reference) const;
    Sound trackSound(unsigned layer) const;
    void stop();
    Reply play();
    float layerSample(unsigned layer);
    float noiseSample();
    float mix(const float (&inputs)[slotCount], float droneSignal);

    unsigned rate_, stepPeriod_;
    float peakDecay_, kickDecay_, fadeStep_;
    uint8_t renderSlots_[slotCount]{}, sidechainSlots_[slotCount]{};
    uint8_t kickSlots_[mixerChannels]{};
    unsigned renderCount_ = 0, sidechainCount_ = 0, kickCount_ = 0;
    Drone drone_, extraDrone_;
    KeyAnalysis keyAnalysis_;
    DroneSettings droneSlots_[2][10]{};
    DroneSettings pendingDrone_[2], parkedDrone_;
    float droneGain_ = 1;
    unsigned savedDroneSlots_[2]{};
    bool droneWaiting_[2]{}, pendingNumberedDrone_[2]{};
    bool droneMuted_ = false, droneParked_ = false;
    bool numberedDrone_ = false;
    TrackTransport droneTransport_ = Active;
    float numberedDroneLevel_ = 1;
    DroneSettings extraDroneSettings_;
    bool extraDroneConfigured_ = false, extraDroneMuted_ = false, extraDroneParked_ = false;
    float extraDroneLevel_ = 1, extraDroneGain_ = 1;
    TrackTransport extraDroneTransport_ = Active;
    unsigned bpm_ = 130, stepPhase_ = 0, step_ = 0, hits_ = 0;
    bool running_ = false, queueAtBar_ = false, paused_ = false, stopped_ = false, softClip_ = false;
#if defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    bool midiFollowing_=false,midiFollowerActive_=false;
    uint8_t midiSubphase_=0;
    ble_midi::LocalNotes<slotCount> midiNotes_;
    bool midiNoteEligible(unsigned slot) const {
        if(slot>=slotCount) return false;
        const auto& t=tracks_[slot];
        return !midiFollowing_ && running_ && !paused_ && !stopped_ &&
               t.enabled && t.transport==Active && t.channel && channels_[t.channel-1].level>0 &&
               performance_[slot].target>0 && (!soloMask_ || t.synth.solo);
    }
#endif
    StudioData studio_;
    ChannelDSP dsp_[mixerChannels]{};
    BusDSP bus_;
    float side_ = 0, kickFollower_ = 0;
    bool anticipated_ = false;
    unsigned borrowedAtStep_ = 0;
    unsigned delayClock_ = 0, delayStride_ = 1, delayFrames_ = 0;
    unsigned lastSync_ = 0, lastTempo_ = 0, lastDelay_ = 0;
    float heldEcho_ = 0;
    Track tracks_[slotCount]{};
    alignas(32) Voice voices_[slotCount]{};
    Effects effects_[slotCount]{{40, 40, 0, 40, 0, 0, 0, 0, Lowpass}};
    GrooveRecipe defaultGroove_;
    GrooveRecipe grooves_[grooveCount]{{{}, {}, {}, true}};
    Pattern sessionPattern_ = FirstNumbered;
    Progression progression_;
    unsigned tonic_ = 0;
    SessionScale scale_ = SessionScale::Off;
    int transpose_ = 0;
    Channel channels_[mixerChannels]{};
    Performance performance_[slotCount]{};
    Sidechain sidechains_[slotCount]{};
    DelaySample delayLine_[delayCapacity]{};
    unsigned delayWrite_ = 0, delayFilled_ = 0, delayMilliseconds_ = 120;
    float masterLevel_ = 1, sendLevel_ = 0.75f, delayFeedback_ = 0.25f;
    unsigned soloMask_ = 0;
    float soloGain_[slotCount]{};
    float masterPeak_ = 0, sendPeak_ = 0;
    Action queue_[queueCapacity]{};
    LiveUndo undo_;
    unsigned queued_ = 0;
    Gesture gesture_;
    unsigned earlyDelay_[slotCount]{}, earlyStep_[slotCount]{};
    unsigned onsetDelay_[slotCount]{}, delayedStep_[slotCount]{};
    Sound kit_ = Inherit;
    uint32_t noise_ = 1;
    unsigned attackSamples_;
    float pitchDecay_, drumPitchDecay_, nineDecay_, tonePole_, beaterPole_;
    float bodyPole_, metalPole_, shellPole_, hatPole_, milliseconds_, secondsPerFrame_, attackStep_;
};

} // namespace seed
