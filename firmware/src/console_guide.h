#pragma once
#include "terminal.h"
#include <cstring>

namespace seed {

// Native display wording only. Keep the serial and browser reply protocol
// stable; previews, inspection and recording retain their specific messages.
struct ConsoleFeedback {
    const char* prefix;
    const char* detail;
};

inline ConsoleFeedback consoleFeedback(Reply reply) {
    switch (reply) {
        case Reply::Updated: return {"Applied", ""};
        case Reply::Queued: return {"Next beat", ""};
        case Reply::QueuedBar: return {"Next bar", ""};
        case Reply::Started:
        case Reply::PresetStarted:
        case Reply::Resumed:
        case Reply::Paused:
        case Reply::TrackMuted:
        case Reply::TrackUnmuted:
        case Reply::SessionReset:
        case Reply::LiveEditUndone:
            return {"Applied: ", message(reply)};
        case Reply::DroneListening: return {"Waiting: ", "Detected pitch"};
        case Reply::GestureArmed: return {"Next bar: ", "Record gesture"};
        case Reply::GestureQueued: return {"Next bar: ", "Play gesture"};
        case Reply::QueueFull: return {"Not applied: ", "Queue is full"};
        case Reply::Syntax: return {"Not applied: ", "Check syntax or help"};
        case Reply::LineTooLong: return {"Not applied: ", "Command is too long"};
        case Reply::ChannelUnavailable: return {"Not applied: ", "No free channel"};
        case Reply::TrackRequired: return {"Not applied: ", "Select or start a track"};
        case Reply::GrooveUnavailable: return {"Not applied: ", "Empty groove slot"};
        case Reply::GroovePartUnavailable: return {"Not applied: ", "No steps for layer"};
        case Reply::NoLiveEdit: return {"Not applied: ", "No live edit to undo"};
        case Reply::DroneSlotEmpty:
        case Reply::GestureEmpty:
            return {"Not applied: ", "Nothing stored here"};
        case Reply::LocksFull: return {"Not applied: ", "Step locks are full"};
        case Reply::NeedsKick: return {"Not applied: ", "Start a kick first"};
        case Reply::TempoArguments: return {"Not applied: ", "Tempo: 40-240 BPM"};
        case Reply::CutoffArguments: return {"Not applied: ", "Cutoff: 0-100"};
        case Reply::KitArguments: return {"Not applied: ", "Use kit(808) or kit(303)"};
        case Reply::KeyArguments:
        case Reply::TransposeArguments:
        case Reply::ChordArguments:
            return {"Not applied: ", "Check notes or key"};
        case Reply::PresetArguments: return {"Not applied: ", "Check preset name"};
        case Reply::LayerArguments:
        case Reply::KickArguments:
            return {"Not applied: ", "Check sound or steps"};
        case Reply::MixerArguments:
        case Reply::EffectArguments:
        case Reply::PerformanceArguments:
        case Reply::StudioArguments:
        case Reply::DroneArguments:
        case Reply::AnalysisArguments:
        case Reply::GestureArguments:
        case Reply::GrooveArguments:
            return {"Not applied: ", "Check values or help"};
        default: return {"", message(reply)};
    }
}

// Optional cold-start walkthrough. Only the first Tab action starts audio.
// Later Tab actions fill the prompt; Enter executes, as with ordinary help.
class ConsoleGuide {
public:
    static constexpr const char* demo = "preset acid";
    void begin() { step_ = Loading; pending_ = true; }
    void leave() { step_ = Off; pending_ = false; }
    bool active() const { return step_ != Off; }
    const char* hint() const {
        switch (step_) {
            case Loading: return "Starting Acid Bloom...";
            case Level: return "1/3 Mix   Tab: copy   Bksp: exit";
            case Undo: return "2/3 Undo  Tab: copy   Bksp: exit";
            case Rhythm: return "3/3 Beat  Tab: copy   Bksp: exit";
            case Done: return "Ready    Enter: library  Bksp: exit";
            default: return "";
        }
    }
    const char* example() const {
        switch (step_) {
            case Level: return "kick1 level down 20";
            case Undo: return "undo";
            case Rhythm: return "scene kick1 genre A1 ch1";
            default: return nullptr;
        }
    }
    void submitted(const char* command) {
        if (const char* next = example()) pending_ = std::strcmp(command, next) == 0;
        else if (step_ == Done) leave();
    }
    void observe(Reply reply) {
        if (!pending_ || reply == Reply::Empty) return;
        pending_ = false;
        switch (step_) {
            case Loading:
                if (reply == Reply::PresetStarted) step_ = Level;
                else leave();
                break;
            case Level: if (reply == Reply::Updated) step_ = Undo; break;
            case Undo: if (reply == Reply::LiveEditUndone) step_ = Rhythm; break;
            case Rhythm: if (reply == Reply::QueuedBar) step_ = Done; break;
            default: break;
        }
    }
private:
    enum Step : uint8_t { Off, Loading, Level, Undo, Rhythm, Done };
    Step step_ = Off;
    bool pending_ = false;
};

} // namespace seed
