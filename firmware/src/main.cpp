#include <Arduino.h>
#if defined(SEED_SESSION_INSPECT_PROBE) && (defined(SEED_BLE_MIDI_PROBE) || defined(SEED_USB_MIDI_PROBE) || defined(SEED_RTOS_TAKE_PROBE) || defined(SEED_SD_READ_PROBE))
#error Slot inspection is a standalone experimental profile
#endif
#include <Preferences.h>
#include "session.h"
#include "native_fifo.h"
#ifdef SEED_BLE_MIDI_PROBE
#include "ble_midi_central.h"
#endif
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
#include "take_diag.h"
#endif
#ifdef SEED_RTOS_TAKE_PROBE
#include "queued_take.h"
#include "live_take_view.h"
#include "ram_cut_selection.h"
#include "native_take_feedback.h"
#include "sample_route_view.h"
#if !defined(SEED_BLE_MIDI_PROBE) && !defined(SEED_USB_MIDI_PROBE)
#include "sample_anchor_audition.h"
#include "sample_anchor_snap.h"
#define SEED_ANCHOR_AUDITION 1
#endif
#endif
#ifdef SEED_SD_READ_PROBE
#include "sd_take_probe.h"
#endif
#include <M5Cardputer.h>
#include "emulated_keyboard.h"
#ifdef SEED_USB_MIDI_PROBE
#include "usb_midi_controller.h"
#endif
#include <freertos/queue.h>
#include <esp_heap_caps.h>
#include <cstdio>
#include <cstring>
#include "audio_stats.h"
#include "terminal.h"
#include "emulator.h"
#include "pitch.h"
#include "native_panel.h"
#include "command_help.h"
#include "mixer_rows.h"
#include "visuals.h"
#include "splash.h"
#include "console_guide.h"

// The UART runner parses full command batches on the Arduino loop task.
SET_LOOP_TASK_STACK_SIZE(16384);

namespace {

constexpr unsigned sampleRate = 22050;
constexpr unsigned blockSize = seed::emulatorBlockSize;
constexpr unsigned blockMicros = blockSize * 1000000 / sampleRate;
static_assert(blockMicros == seed::audioBlockMicros);
static_assert(blockSize * 750000 / sampleRate == seed::audioGoalMicros);
constexpr unsigned speakerChannel = 0;
constexpr unsigned columns = 36;
constexpr unsigned promptY = 8;
constexpr unsigned inputX = 20;

using Command = seed::NativeEvent;
using Transfer = Command::Kind;
seed::Session sessionSlot;
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
seed::TakeDiag takeDiag; // UI task exclusively owns diagnostics
uint32_t takeMicros() { return uint32_t(micros()); }
seed::TakeHeapSample takeHeap() {
    constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    return {uint32_t(heap_caps_get_free_size(caps)),uint32_t(heap_caps_get_largest_free_block(caps)),
            uint32_t(heap_caps_get_minimum_free_size(caps))};
}
#endif
#ifdef SEED_RTOS_TAKE_PROBE
// Experimental single volatile caller-owned buffer. No SD/NVS persistence;
// its lifetime is the firmware, and UI never accesses it while loaned.
seed::TakeBuffer ramTakeBuffer{};
seed::QueuedTakeUi ramTakeUi(ramTakeBuffer);
seed::QueuedTakeOwner ramTakeOwner(ramTakeBuffer);
seed::RamCutSelection ramCutSelection;
QueueHandle_t ramTakeResults;
seed::LiveTakeUi liveTakeUi;
seed::NativeTakeFeedback takeFeedback;
using FeedbackChannel=seed::NativeTakeFeedback::Channel;
const char takeOutcomesTag[]="Take outcomes";
bool isTakeOutcomes(const char* feedback) { return feedback==takeOutcomesTag; }
seed::LiveTakeOwner liveTakeOwner;
seed::LiveInspectDiag liveInspectDiag;
QueueHandle_t liveTakeResults;
const char liveViewWaiting[]="Waiting for live inspection";
const char liveCutTag[]="Live cut points";
seed::LiveCutInfo liveCutSnapshot;
seed::SampleRouteView sampleRouteView;
#ifdef SEED_ANCHOR_AUDITION
seed::SampleRouteAuditionUi routeAudition;
seed::SampleAnchorSnapUi routeSnap;
QueueHandle_t anchorSnapResults;
#endif
const char sampleRoutesTag[]="Sample routing";
bool isSampleRoutes(const char* feedback) { return feedback==sampleRoutesTag; }
bool isLiveCut(const char* feedback) { return feedback==liveCutTag; }
#endif
QueueHandle_t slotResults;
Transfer pending = Transfer::None;
char slotName[] = "mix1";
#ifdef SEED_SESSION_INSPECT_PROBE
seed::Session::Info sessionInfo{};
seed::Session::InfoResult sessionInfoResult=seed::Session::InfoResult::Invalid;
char slotInfoText[48]{};
seed::SessionInfoExchange slotInfoExchange;
const char* slotInfoCancelMessage=nullptr;
seed::SessionInfoStopIntent slotInfoStop;
#endif
struct ScreenState {
    seed::Status status;
    seed::Reply reply;
    unsigned revision;
    seed::MixerStatus mixer;
    seed::DroneStatus drone;
    seed::KeyStatus key;
    seed::GrooveList grooves{};
    seed::VisualState visual{};
#ifdef SEED_ANCHOR_AUDITION
    bool auditionReady=false; // owner-published completed-source/stop guard
    uint32_t auditionSourceRevision=0,auditionTicket=0;
#endif
};

seed::Terminal terminal(sampleRate);
#ifdef SEED_USB_MIDI_PROBE
seed::usb_midi::Controller usbMidi(sampleRate);
#endif
#ifdef SEED_BLE_MIDI_PROBE
seed::BleMidiCentral bleMidi;
#endif
seed::StartupPrompt startup;
seed::ConsoleGuide tutorial;
seed::Visuals visuals;
seed::Hotkeys hotkeys;
QueueHandle_t commands;
QueueHandle_t screenStates;
QueueHandle_t audioReports;
M5Canvas canvas(&M5Cardputer.Display);
seed::NativePanel nativePanel;
bool emulated = false;
bool showAudio = false, showHelp = false, showMixer = false;
seed::HelpView guide;
char selectedKey = 0;
unsigned currentScene = seed::noScene;
char line[seed::lineCapacity] = "littleseed start";
constexpr unsigned historySize = 8;
char history[historySize][seed::lineCapacity]{};
char draft[seed::lineCapacity]{};
unsigned historyNext = 0, historyCount = 0, historyOffset = 0;
unsigned length = sizeof(seed::startCommand) - 1;
unsigned cursor = length;

void setLine(const char* text) {
    std::strcpy(line, text);
    length = cursor = std::strlen(line);
}

void recall(bool older) {
    if (!startup.ready()) {
        setLine(seed::startCommand);
        return;
    }
    if (older) {
        if (historyOffset == historyCount) return;
        if (!historyOffset) std::strcpy(draft, line);
        ++historyOffset;
    } else if (historyOffset) --historyOffset;
    else return;
    setLine(historyOffset ? history[(historyNext + historySize - historyOffset) % historySize] : draft);
}

void play(void*) {
    // M5Unified can retain two blocks per channel while its speaker task plays them.
    alignas(32) static int16_t buffers[3][blockSize];
    unsigned slot = 0;
    unsigned revision = 0;
    auto reply = seed::Reply::Empty;
    uint32_t nextBlock = micros();
    seed::Player player;
#ifdef SEED_ANCHOR_AUDITION
    seed::SampleAnchorAudition audition;
    uint32_t auditionSourceRevision=0,auditionTicket=0;
#endif
    seed::GrooveList recipes;
    bool pendingRecipes = false;
    seed::AudioStats stats;
    unsigned consecutiveBusy = 0;
    unsigned lastRevision = 0, untilSnapshot = 0;

#ifdef SEED_SESSION_INSPECT_PROBE
    seed::SessionInfoReservation slotInfoReservation;
#endif
    for (;;) {
        const auto depthBefore = emulated ? 0u : M5Cardputer.Speaker.isPlaying(speakerChannel);
        stats.observeDepth(depthBefore);
        // Two buffers can still be in flight. Render into the third now,
        // while the speaker drains its queue, instead of waiting to start.
        const uint32_t serviceStart = micros();
        Command command;
#ifdef SEED_BLE_MIDI_PROBE
        if(!emulated && bleMidi.available()) bleMidi.ownerBegin(terminal,player,millis());
#endif
#ifdef SEED_USB_MIDI_PROBE
        if (!emulated && usbMidi.available()) usbMidi.ownerBegin(terminal,player,millis(),[]{return uint32_t(millis());});
#endif
        while (xQueueReceive(commands, &command, 0) == pdTRUE) {
#ifdef SEED_SESSION_INSPECT_PROBE
            using SlotService=seed::SessionInfoReservation::Service;
            const auto slotService=slotInfoReservation.service(command,terminal,sessionSlot,sessionInfo,sessionInfoResult);
            if(slotService!=SlotService::Pass) {
                if(slotService!=SlotService::Rejected) {
                    const bool success=slotService==SlotService::Grant || slotService==SlotService::Cancelled ||
                        (slotService==SlotService::Complete && sessionInfoResult==seed::Session::InfoResult::Ok);
                    xQueueOverwrite(slotResults,&success); // existing one-flight ACK, one phase at a time
                }
                reply=slotService==SlotService::Rejected?seed::Reply::QueueFull:seed::Reply::Empty;
                ++revision;
                continue;
            }
#endif
#ifdef SEED_ANCHOR_AUDITION
            // No preview survives any subsequent owner event (including a
            // sample/session import). Already accepted speaker blocks may drain.
            const auto previewService=audition.ownerEvent(terminal,command,revision,sampleRate);
            if (previewService!=seed::SampleAnchorAudition::Service::Pass) {
                if (previewService!=seed::SampleAnchorAudition::Service::Ignored) {
                    auditionTicket=command.epoch;
                    reply=previewService==seed::SampleAnchorAudition::Service::Armed?seed::Reply::AuditionArmed:
                        previewService==seed::SampleAnchorAudition::Service::Cancelled?seed::Reply::AuditionCancelled:
                        seed::Reply::AuditionRefused;
                    ++revision;
                }
                continue;
            }
            if (command.kind==Transfer::TakeAnchorSnap) {
                const auto snap=seed::SampleAnchorSnap::inspect(terminal,command,revision,auditionSourceRevision,sampleRate);
                const bool sent=xQueueOverwrite(anchorSnapResults,&snap)==pdTRUE;
                reply=sent?seed::Reply::Empty:seed::Reply::QueueFull;
                ++revision;
                continue; // read-only query does not invalidate its route source
            }
            // Conservatively invalidate a route snapshot on any ordinary
            // owner command. Audition/targeted cancel cannot change source.
            ++auditionSourceRevision;
#endif
            // Stock has no physical take producer. The experimental RAM
            // probe uses distinct request tags and a one-entry ACK queue.
            if (command.isQueuedTake()) {
#ifdef SEED_RTOS_TAKE_PROBE
                const auto result=ramTakeOwner.serviceTimed(terminal,command,takeMicros,[&](seed::QueuedTakeAck ack) noexcept {
                    return xQueueSendToBack(ramTakeResults,&ack,0)==pdTRUE;
                });
                if (result==seed::QueuedTakeOwner::Result::AckFailed) reply=seed::Reply::QueueFull;
                else reply=seed::Reply::Empty;
                ++revision;
#endif
                continue;
            }
#ifdef SEED_RTOS_TAKE_PROBE
            if (command.isTakeInspect()) {
                const auto result=liveTakeOwner.serviceTimed(terminal,command,takeMicros,[&](seed::LiveTakeAck ack) noexcept {
                    return xQueueSendToBack(liveTakeResults,&ack,0)==pdTRUE;
                }
#ifdef SEED_ANCHOR_AUDITION
                ,auditionSourceRevision
#endif
                );
                if (result==seed::LiveTakeOwner::Result::AckFailed) reply=seed::Reply::QueueFull;
                else reply=seed::Reply::Empty;
                ++revision;
                continue;
            }
#else
            // Preserve the stock dispatcher exactly: route inspection has
            // no stock producer, handler or route metadata allocation.
            if (command.kind==Transfer::TakeInspect || command.kind==Transfer::TakeCutInspect) continue;
#endif
            if (command.kind == Transfer::Take) continue;
            if (command.isSession()) {
                const bool success = command.serviceSession(terminal, sessionSlot, player);
#ifdef SEED_BLE_MIDI_PROBE
                if(success && command.kind==Transfer::Load && !emulated && bleMidi.available())
                    bleMidi.ownerLocal(terminal,player,seed::Reply::SessionReset,millis());
#endif
#ifdef SEED_USB_MIDI_PROBE
                if(success && command.kind==Transfer::Load && !emulated && usbMidi.available())
                    usbMidi.ownerLocal(terminal,player,seed::Reply::SessionReset);
#endif
                xQueueOverwrite(slotResults, &success);
                reply = seed::Reply::Empty;
                ++revision;
                continue;
            }
            if (!emulated && !std::strcmp(command.line, "audio reset")) {
                stats = {};
                ++revision;
                xQueueOverwrite(audioReports, &stats);
                continue;
            }
#ifdef SEED_BLE_MIDI_PROBE
            if(!emulated && bleMidi.ownerFollowing() && !std::strncmp(command.line,"chain ",6)) reply=seed::Reply::StudioArguments;
            else
#endif
#ifdef SEED_USB_MIDI_PROBE
            if(!emulated && usbMidi.ownerFollowing() && !std::strncmp(command.line,"chain ",6)) reply=seed::Reply::StudioArguments;
            else
#endif
            reply = player.submit(terminal,command.line);
#ifdef SEED_BLE_MIDI_PROBE
            if(!emulated && bleMidi.available()) bleMidi.ownerLocal(terminal,player,reply,millis());
#endif
#ifdef SEED_USB_MIDI_PROBE
            if (!emulated && usbMidi.available()) usbMidi.ownerLocal(terminal,player,reply);
#endif
            if (reply == seed::Reply::Grooves) {
                recipes = terminal.grooveList();
                pendingRecipes = terminal.status().queued;
            }
            ++revision;
        }
        if (emulated && !terminal.status().running
#ifdef SEED_ANCHOR_AUDITION
            && !audition.active()
#endif
        ) {
            ScreenState state{terminal.status(), reply, revision, terminal.mixerStatus(), terminal.droneStatus(), terminal.keyStatus(), recipes};
            state.visual.update(terminal,player,state.mixer);
#ifdef SEED_ANCHOR_AUDITION
            state.auditionReady=!audition.active() && seed::SampleAnchorAudition::eligible(terminal,sampleRate);
            state.auditionSourceRevision=auditionSourceRevision;state.auditionTicket=auditionTicket;
#endif
            xQueueOverwrite(screenStates, &state);
            nextBlock = micros();
            vTaskDelay(1);
            continue;
        }
        if (emulated) {
            const uint32_t now = micros();
            if (static_cast<int32_t>(now - nextBlock) < 0) {
                vTaskDelay(1);
                continue;
            }
            if (now - nextBlock > blockMicros * 4) nextBlock = now;
            nextBlock += blockMicros;
        }
        auto& block = buffers[slot];
        const uint32_t renderStart = micros();
        const bool waiting = terminal.droneWaiting();
        const auto oldScene = player.current;
#ifdef SEED_ANCHOR_AUDITION
        const bool wasAudition=audition.active();
        const bool auditionBlock=audition.render(terminal,block,sampleRate);
        if (wasAudition && !auditionBlock) {reply=seed::Reply::AuditionRefused;++revision;}
        if (auditionBlock) {
            if (!audition.active()) {reply=seed::Reply::AuditionRendered;++revision;}
        } else {
#endif
        player.prepare(terminal);
#ifdef SEED_BLE_MIDI_PROBE
        if(!emulated && bleMidi.ownerActive()) {
            player.renderObserved(terminal,block,[&](seed::ble_midi::ClockState state,unsigned frame,bool restart) {
                const uint32_t timestamp=bleMidi.ownerTimestamp(frame);
                bleMidi.observe(state,timestamp,restart);
                bleMidi.collectLocal(terminal,timestamp);
            });
            bleMidi.ownerAdvance(blockSize);
            bleMidi.ownerFlush(terminal);
        } else
#endif
#ifdef SEED_USB_MIDI_PROBE
        if (!emulated && usbMidi.ownerLeading()) {
            player.renderObserved(terminal,block,[&](seed::ble_midi::ClockState state,unsigned frame,bool restart) {
                usbMidi.observe(state,frame,restart);
                usbMidi.collectLocal(terminal,frame);
            });
        } else
#endif
        player.render(terminal,block);
#ifdef SEED_ANCHOR_AUDITION
        }
#endif
#ifdef SEED_BLE_MIDI_PROBE
        if(!emulated && bleMidi.available()) bleMidi.mixRemote(block);
#endif
#ifdef SEED_USB_MIDI_PROBE
        if(!emulated && usbMidi.available()) usbMidi.mixRemote(block);
#endif
        const uint32_t renderMicros = micros() - renderStart;
        if (reply == seed::Reply::Grooves && (oldScene != player.current || (pendingRecipes && !terminal.status().queued))) {
            recipes = terminal.grooveList();
            pendingRecipes = false;
        }
        if (waiting && !terminal.droneWaiting()) {
            reply = seed::Reply::DroneStarted;
            ++revision;
        }
        unsigned depthAfter = 0;
        uint32_t waitMicros = 0;
        bool accepted = true;
        if (emulated) {
            seed::writeEmulatorAudio(block);
        } else {
            const uint32_t waitStart = micros();
            depthAfter = M5Cardputer.Speaker.isPlaying(speakerChannel);
            if (depthAfter >= 2) {
                stats.observeDepth(depthAfter);
                do {
                    vTaskDelay(1);
                    depthAfter = M5Cardputer.Speaker.isPlaying(speakerChannel);
                } while (depthAfter >= 2);
                waitMicros = micros() - waitStart;
            }
            accepted = M5Cardputer.Speaker.playRaw(block, blockSize, sampleRate, false, 1, speakerChannel);
            if (accepted) slot = (slot + 1) % 3;
        }
#ifdef SEED_USB_MIDI_PROBE
        if (!emulated && usbMidi.available()) usbMidi.ownerFinish(blockSize,accepted,terminal,player);
#endif
#ifdef SEED_ANCHOR_AUDITION
        // Rejected speaker submission disarms; never replay stale preview.
        if (auditionBlock && !accepted) {
            audition.cancel();reply=seed::Reply::AuditionRefused;++revision;
        }
#endif
        // The fastest live view draws at 20 Hz. Sample at ~29 Hz on the
        // board, but always publish commands and transport changes immediately.
        const uint32_t snapshotStart = micros();
        const auto status = terminal.status();
        if (emulated || !untilSnapshot || revision != lastRevision || status.running != stats.playing) {
            ScreenState state{status, reply, revision, terminal.mixerStatus(), terminal.droneStatus(), terminal.keyStatus(), recipes};
            state.visual.update(terminal,player,state.mixer);
#ifdef SEED_ANCHOR_AUDITION
            state.auditionReady=!audition.active() && seed::SampleAnchorAudition::eligible(terminal,sampleRate);
            state.auditionSourceRevision=auditionSourceRevision;state.auditionTicket=auditionTicket;
#endif
            xQueueOverwrite(screenStates, &state);
            lastRevision = revision;
            untilSnapshot = 2;
        } else --untilSnapshot;
        if (emulated) {
            // A slow QEMU host can miss every PCM deadline. Let the lower-priority
            // keyboard and LCD loop run even when there is no time left to wait.
            vTaskDelay(1);
        } else {
            const bool stopped = stats.playing && !status.running;
            const unsigned previousUnderruns = stats.queueUnderruns;
            const uint32_t finish = micros();
            stats.record(status.running, depthBefore, depthAfter, accepted, finish - serviceStart - waitMicros,
                         oldScene, renderStart - serviceStart, renderMicros, finish - snapshotStart, waitMicros);
            if (stopped || (stats.playing && (stats.blocks % 32 == 1 || stats.queueUnderruns != previousUnderruns))) {
                xQueueOverwrite(audioReports, &stats);
            }
            // Even a sustained overload must leave time for the idle task.
            consecutiveBusy = waitMicros ? 0 : consecutiveBusy + 1;
            if (!accepted || consecutiveBusy >= 16) {
                vTaskDelay(1);
                consecutiveBusy = 0;
            }
        }
    }
}

void reportAudio() {
    static unsigned lastReport = 0, lastBlocks = 0;
    const unsigned now = millis();
    if (now - lastReport < 5000) return;
    lastReport = now;
    seed::AudioStats stats;
    if (xQueuePeek(audioReports, &stats, 0) != pdTRUE || stats.blocks == lastBlocks) return;
    lastBlocks = stats.blocks;
    if (!stats.blocks) return;
    char text[512];
    const auto heap = static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    const int length = std::snprintf(text, sizeof(text),
        "littleseed audio blocks=%u mean_us=%u max_us=%u goal_us=%u block_us=%u primed=%u queue_underruns=%u rejected=%u late=%u empty=%u over_goal=%u min_internal_heap_bytes=%u p99_upper_us=%u peak_scene=%u commands_us=%u render_us=%u snapshot_us=%u wait_us=%u\n",
        stats.blocks, stats.mean(), stats.serviceMax, seed::audioGoalMicros,
        blockMicros, static_cast<unsigned>(stats.everPrimed), stats.queueUnderruns, stats.rejectedBlocks, stats.lateBlocks, stats.emptyBlocks, stats.overGoal, heap,
        stats.p99(), stats.peakScene, unsigned(stats.commandTime/stats.blocks), unsigned(stats.renderTime/stats.blocks),
        unsigned(stats.snapshotTime/stats.blocks), unsigned(stats.waitTime/stats.blocks));
    if (length > 0 && static_cast<unsigned>(length) < sizeof(text)) seed::writeHardwareReport(text, length);
}

#ifdef SEED_RTOS_TAKE_PROBE
bool enqueueRamTake(const Command& event) noexcept {
    const uint32_t start=takeMicros();
    const bool accepted=xQueueSendToBack(commands,&event,0)==pdTRUE;
    takeDiag.queue.attempt(event,accepted,start);
    if (accepted) takeFeedback.admit(FeedbackChannel::Ram,event.epoch);
    return accepted;
}
#endif

bool queue(const char* text, Transfer transfer = Transfer::None) {
    Command command{};
#ifdef SEED_SESSION_INSPECT_PROBE
    // Only the dedicated close retry may enqueue while this UI loan is active.
    if(pending==Transfer::SessionInspect || slotInfoStop.pending()) {
        if(transfer==Transfer::None && seed::SessionInfoStopIntent::plainStop(text)) {
            slotInfoExchange.dismiss();
            slotInfoStop.request();
        }
        return false;
    }
#endif
    if (transfer == Transfer::None) {
        if (!Command::console(command, text)) return false;
    } else if (transfer == Transfer::Save || transfer == Transfer::Load
#ifdef SEED_SESSION_INSPECT_PROBE
               || transfer==Transfer::SessionInspectReserve
#endif
    ) {
        command = Command::session(transfer);
    } else return false; // no physical take producer
    return xQueueSendToBack(commands, &command, 0) == pdTRUE;
}

#ifdef SEED_ANCHOR_AUDITION
bool queueRouteAuditionEvent(const Command& event) {
    return xQueueSendToBack(commands,&event,0)==pdTRUE;
}
seed::SampleRouteAuditionUi::State routeAuditionReply(seed::Reply reply) {
    using S=seed::SampleRouteAuditionUi::State;
    switch (reply) {
        case seed::Reply::AuditionArmed:return S::Rendering;
        case seed::Reply::AuditionRendered:return S::Rendered;
        case seed::Reply::AuditionRefused:return S::Refused;
        case seed::Reply::AuditionCancelled:return S::Cancelled;
        default:return S::Idle;
    }
}
const char* routeAuditionText() {
    using S=seed::SampleRouteAuditionUi::State;
    switch (routeAudition.state()) {
        case S::Pending:return "pending";
        case S::Rendering:return "rendering";
        case S::Rendered:return "rendered";
        case S::Refused:return "refused";
        case S::CancelQueued:return "cancel queued";
        case S::Cancelled:return "cancelled";
        default:return nullptr;
    }
}
bool queueAudition(seed::SampleAnchorAudition::Request request) {
    ScreenState last{};
    Command event{};
    // Bind explicit request to latest completed source/owner command revision.
    // Any command that reached the owner first invalidates this snapshot.
    if (uxQueueMessagesWaiting(commands) || xQueuePeek(screenStates,&last,0)!=pdTRUE ||
        !last.auditionReady || !seed::SampleAnchorAudition::event(request,last.revision,event)) return false;
    return xQueueSendToBack(commands,&event,0)==pdTRUE;
}
#endif

// Flash operations run on the UI task. The two queues pass ownership of
// the shared slot buffer to the renderer and back without copying it.
const char* requestSlot(const char* text) {
    if (pending != Transfer::None) return "Slot busy";
    const bool save = std::strncmp(text, "save ", 5) == 0;
    if (std::strlen(text) != 6 || text[5] < '1' || text[5] > '4') return "Use save 1-4 or load 1-4";
    slotName[3] = text[5];
    if (save) sessionSlot.packKeys(hotkeys);
    else {
        Preferences bank;
        if (!bank.begin("littleseed", true)) return "Slot empty or unavailable";
        const auto length = bank.getBytesLength(slotName);
        sessionSlot.size = length <= sizeof sessionSlot.bytes && length ? bank.getBytes(slotName, sessionSlot.bytes, length) : 0;
        bank.end();
        if (!sessionSlot.size || sessionSlot.size != length) return "Slot empty or unavailable";
    }
    const Transfer op = save ? Transfer::Save : Transfer::Load;
    if (!queue("", op)) return "Audio queue busy";
    pending = op;
#ifdef SEED_RTOS_TAKE_PROBE
    takeFeedback.admit(FeedbackChannel::Session,1); // existing session ACK is untagged and one-flight
#endif
    return save ? "Saving..." : "Loading...";
}

#ifdef SEED_SESSION_INSPECT_PROBE
const char* requestSlotInfo(const char* text) {
    if(pending!=Transfer::None) return "Slot busy";
    if(std::strlen(text)!=11 || text[10]<'1' || text[10]>'4') return "Use slot info 1-4";
    ScreenState last{};
    if(uxQueueMessagesWaiting(commands) || xQueuePeek(screenStates,&last,0)!=pdTRUE ||
       last.status.running || last.status.paused || !last.status.stopped) return "Stop before slot info";
    slotName[3]=text[10];
    if(!queue("",Transfer::SessionInspectReserve)) return "Audio queue busy";
    pending=Transfer::SessionInspect;
    slotInfoCancelMessage=nullptr;
    slotInfoExchange.admit();
    return "Reserving stopped slot...";
}

// UI task only, after owner ACK grant. Scope guarantees Preferences.end
// before the close event can release the owner transport gate.
bool readReservedSlot() {
    Preferences bank;
    if(!bank.begin("littleseed",true)) return false;
    const auto length=bank.getBytesLength(slotName);
    sessionSlot.size=length<=sizeof sessionSlot.bytes && length?bank.getBytes(slotName,sessionSlot.bytes,length):0;
    bank.end();
    return sessionSlot.size && sessionSlot.size==length;
}
#endif

const char* finishSlot(bool success) {
    const bool save = pending == Transfer::Save;
#ifdef SEED_SESSION_INSPECT_PROBE
    const bool inspect=pending==Transfer::SessionInspect;
#endif
    pending = Transfer::None;
#ifdef SEED_SESSION_INSPECT_PROBE
    if(inspect) {
        if(slotInfoCancelMessage) return slotInfoCancelMessage;
        if(!success) return sessionInfoResult==seed::Session::InfoResult::RequireStop?"Stop before slot info":"Invalid saved record";
        std::snprintf(slotInfoText,sizeof slotInfoText,"M%c %uB v%u %uBPM T%u %s",slotName[3],
                      unsigned(sessionInfo.bytes),unsigned(sessionInfo.version),unsigned(sessionInfo.bpm),unsigned(sessionInfo.tracks),
                      sessionInfo.sampleReference?"sample-ref":!sessionInfo.tracks?"no-clock":"layout-ok");
        return slotInfoText;
    }
#endif
    if (!success) return save ? "Wait for queued changes" : "Invalid session";
    if (!save) return sessionSlot.restoreKeys(hotkeys) ? "Loaded. Type play" : "Invalid bindings";
    Preferences bank;
    if (!bank.begin("littleseed", false)) return "Storage unavailable";
    const auto count = bank.putBytes(slotName, sessionSlot.bytes, sessionSlot.size);
    bank.end();
    return count == sessionSlot.size ? "Session saved" : "Save failed. Check NVS space";
}

char songPreview[seed::lineCapacity];
unsigned previewSlot = 0;
bool isSongPreview(const char* feedback) { return feedback == songPreview; }
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
seed::TakeBrowser takeBrowser;
const char takeBrowserTag[]="Take browser";
bool isTakeBrowser(const char* feedback) { return feedback==takeBrowserTag; }
const char takeDiagTag[]="Take diagnostics";
bool isTakeDiag(const char* feedback) { return feedback==takeDiagTag; }
#ifdef SEED_RTOS_TAKE_PROBE
constexpr bool sdDraftEnabled=true;
#else
constexpr bool sdDraftEnabled=false;
#endif
#endif
bool isListing(const char* feedback) {
#ifdef SEED_RTOS_TAKE_PROBE
    if (isLiveCut(feedback) || isTakeOutcomes(feedback) || isSampleRoutes(feedback)) return true;
#endif
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
    if (isTakeBrowser(feedback) || isTakeDiag(feedback)) return true;
#endif
    return isSongPreview(feedback) || hotkeys.isListing(feedback);
}

// Recipes use a separate namespace. Storage and validation stay on the UI
// task; only a validated ordinary chain command reaches the audio queue.
const char* requestSong(const char* text) {
    using Song = seed::SongRecipe;
    unsigned slot = 0;
    const char* recipe = nullptr;
    const auto op = Song::request(text, slot, recipe);
    if (op == Song::Operation::Invalid) return "Use song save/show/play 1-4";
    const bool save = op == Song::Operation::Save;
    uint8_t bytes[Song::recordCapacity];
    unsigned size = save ? Song::pack(recipe, bytes) : 0;
    if (save && !size) return "Invalid song recipe";
    Preferences bank;
    if (!bank.begin("seed-songs", !save)) return save ? "Song storage unavailable" : "Song slot empty or unavailable";
    char key[] = "song1";
    key[4] = static_cast<char>('0' + slot);
    if (save) {
        const auto written = bank.putBytes(key, bytes, size);
        bank.end();
        return written == size ? "Song saved" : "Song save failed. Check space";
    }
    const auto length = bank.getBytesLength(key);
    if (length && length <= sizeof bytes) size = bank.getBytes(key, bytes, length);
    bank.end();
    if (!length) return "Song slot empty or unavailable";
    char command[seed::lineCapacity];
    if (size != length || !Song::open(bytes, size, command)) return "Invalid song recipe";
    if (op == Song::Operation::Show) {
        std::strcpy(songPreview, command + Song::prefixSize);
        previewSlot = slot;
        return songPreview;
    }
    return queue(command) ? "Song queued" : "Audio queue busy";
}

void put(char character) {
    if (length + 1 == seed::lineCapacity) return;
    std::memmove(line + cursor + 1, line + cursor, length - cursor + 1);
    line[cursor++] = character;
    ++length;
}

void erase() {
    if (!cursor) return;
    std::memmove(line + cursor - 1, line + cursor, length - cursor + 1);
    --cursor;
    --length;
}

constexpr unsigned trackRows = 3, bindingRows = 5;
constexpr uint16_t mint = 0x77d8, grey = 0xad75, white = 0xffff, amber = 0xfe07;

// Each wrapped line counts towards the page, including long macro bindings.
unsigned bindingLines(const char* text, int page = -1) {
    unsigned row = 0;
    while (*text) {
        const bool visible = int(row / bindingRows) == page;
        if (visible) {
            canvas.setCursor(8, 73 + 11 * (row % bindingRows));
            canvas.setTextColor(white);
        }
        for (unsigned i = 0; i < 37 && *text && *text != '\n'; ++i, ++text)
            if (visible) canvas.write(*text);
        if (*text == '\n') ++text;
        ++row;
    }
    return row;
}

unsigned pageCount(const ScreenState& state, const char* feedback) {
#ifdef SEED_RTOS_TAKE_PROBE
    if (isLiveCut(feedback) || isTakeOutcomes(feedback) || isSampleRoutes(feedback)) return 1;
#endif
    if (showAudio || showHelp) return 1;
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
    if (isTakeBrowser(feedback)) return takeBrowser.count;
    if (isTakeDiag(feedback)) {
#ifdef SEED_RTOS_TAKE_PROBE
        return 4;
#else
        return 3;
#endif
    }
#endif
    if (isListing(feedback)) {
        const unsigned rows = bindingLines(feedback);
        return rows ? (rows + bindingRows - 1) / bindingRows : 1;
    }
    if (showMixer || state.reply == seed::Reply::Tracks) {
        const auto rows = seed::MixerRows(state.status, state.mixer, state.drone.active).count;
        return rows ? (rows + trackRows - 1) / trackRows : 1;
    }
    return state.reply == seed::Reply::Grooves ? 1 : 0;
}

void drawHelp() {
    if (guide.card == seed::helpIndex) {
        canvas.print("Help   1-8 Choose a topic");
        for (unsigned i = 0; i < 8; ++i) {
            canvas.setCursor(8 + 116 * (i % 2), 76 + 13 * (i / 2));
            canvas.setTextColor(white);
            canvas.printf("%u  %s", i + 1, seed::helpGroups[i]);
        }
        return;
    }
    const auto& card = seed::cards[guide.card];
    const int first = seed::firstCard(card.group);
    int end = first + 1;
    while (end < int(seed::cardCount) && seed::cards[end].group == card.group) ++end;
    canvas.printf("%u %s  %d/%d", card.group + 1, seed::helpGroups[card.group], guide.card-first+1, end-first);
    canvas.setTextColor(white);
    canvas.setCursor(8, 74);
    canvas.print(card.example);
    canvas.setTextColor(grey);
    const char* text = card.description;
    for (int y = 89; *text && y <= 121; y += 10) {
        unsigned n = 0, space = 0;
        while (text[n] && n < 37) { if (text[n] == ' ') space = n; ++n; }
        if (text[n] && space) n = space;
        canvas.setCursor(8, y);
        while (n--) canvas.write(*text++);
        while (*text == ' ') ++text;
    }
}

#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
void drawTakeDiag(unsigned page) {
#ifdef SEED_RTOS_TAKE_PROBE
    canvas.printf("Take diagnostics %u/4",page+1);
#else
    canvas.printf("Take diagnostics %u/3",page+1);
#endif
    canvas.setTextColor(white);
    if (page==0) {
#ifdef SEED_RTOS_TAKE_PROBE
        const auto& q=takeDiag.queue;
        canvas.setCursor(8,73); canvas.printf("Sent %u  ACK %u  Full %u",unsigned(q.sent),unsigned(q.acked),unsigned(q.full));
        canvas.setCursor(8,86); canvas.printf("Owner last/max %u/%u us",unsigned(q.lastOwnerUs),unsigned(q.maxOwnerUs));
        canvas.setCursor(8,99); canvas.printf("RTT last/max %u/%u us",unsigned(q.lastRoundtripUs),unsigned(q.maxRoundtripUs));
        canvas.setCursor(8,112); canvas.printf("Stale ACK %u",unsigned(q.stale));
        canvas.setCursor(8,125);
        if (q.pendingEpoch) canvas.printf("Pending %u  Age %u ms",unsigned(q.pendingEpoch),unsigned(q.pendingAge(takeDiag.capturedAt)/1000));
        else canvas.print("No take loan pending");
#else
        canvas.setCursor(8,73); canvas.print("RAM queue probe not enabled");
#endif
    } else if (page==1) {
#ifdef SEED_SD_READ_PROBE
        const auto& io=takeDiag.io;
        canvas.setCursor(8,73); canvas.printf("SD %s: %s",seed::TakeIoDiag::label(io.action),seed::TakeIoDiag::label(io.result));
        canvas.setCursor(8,86); canvas.printf("Ops %u  Last %u ms",unsigned(io.operations),unsigned(io.lastUs/1000));
        canvas.setCursor(8,99); canvas.printf("Max %u ms",unsigned(io.maxUs/1000));
        canvas.setCursor(8,112); canvas.printf("Free KB %u > %u",unsigned(io.before.free/1024),unsigned(io.after.free/1024));
        canvas.setCursor(8,125); canvas.printf("Largest KB %u > %u",unsigned(io.before.largest/1024),unsigned(io.after.largest/1024));
#else
        canvas.setCursor(8,73); canvas.print("SD probe not enabled");
#endif
#ifdef SEED_RTOS_TAKE_PROBE
    } else if (page==3) {
        const auto& d=liveInspectDiag;
        const auto& q=d.queue;
        canvas.setCursor(8,73);canvas.printf("V%u C%u Route%u Rej%u",unsigned(d.view.completed),unsigned(d.cut.completed),unsigned(d.route.completed),unsigned(d.rejected));
        canvas.setCursor(8,86);
        if (d.view.completed) canvas.printf("View last/max %u/%u us",unsigned(d.view.lastUs),unsigned(d.view.maxUs));
        else canvas.print("View not measured");
        canvas.setCursor(8,99);
        if (d.cut.completed) canvas.printf("Cut last/max %u/%u us",unsigned(d.cut.lastUs),unsigned(d.cut.maxUs));
        else canvas.print("Cut not measured");
        canvas.setCursor(8,112);
        if (q.acked) canvas.printf("RTT last/max %u/%u us",unsigned(q.lastRoundtripUs),unsigned(q.maxRoundtripUs));
        else canvas.print("RTT not measured");
        canvas.setCursor(8,125);
        if (q.pendingEpoch) canvas.printf("Pending %u age %u ms",unsigned(q.pendingEpoch),unsigned(q.pendingAge(takeDiag.capturedAt)/1000));
        else canvas.printf("Full %u  Stale %u",unsigned(q.full),unsigned(q.stale));
#endif
    } else {
        const auto& h=takeDiag.current;
        canvas.setCursor(8,73); canvas.printf("Internal free %u B",unsigned(h.free));
        canvas.setCursor(8,86); canvas.printf("Largest block %u B",unsigned(h.largest));
        canvas.setCursor(8,99); canvas.printf("Minimum free %u B",unsigned(h.minimum));
        canvas.setCursor(8,112); canvas.print("Snapshot at diag open");
        canvas.setCursor(8,125); canvas.print("No runtime guarantee");
    }
}

void drawTakeBrowser(unsigned page) {
#ifdef SEED_RTOS_TAKE_PROBE
    if (takeBrowser.source==seed::TakeBrowser::Source::RamCompare && page==2) {
        const auto& diff=takeBrowser.difference;
        canvas.print("A/B DIFF (PCM codes)");
        canvas.setTextColor(white);
        canvas.setCursor(8,73);canvas.printf("Changed %u/%u frames",unsigned(diff.changed),seed::Sampler::size);
        canvas.setCursor(8,86);canvas.printf("Peak abs delta %u",unsigned(diff.peak));
        canvas.setCursor(8,99);canvas.printf("Mean abs delta %u",diff.mean());
        canvas.setCursor(8,112);canvas.printf("Peak A/B %u/%u",unsigned(takeBrowser.rows[0].peak),unsigned(takeBrowser.rows[1].peak));
        canvas.setCursor(8,125);canvas.print("Read-only; not loudness");
        return;
    }
#endif
    const auto& row=takeBrowser.rows[page];
    const bool sd=takeBrowser.source==seed::TakeBrowser::Source::Sd;
#ifdef SEED_RTOS_TAKE_PROBE
    if (takeBrowser.source==seed::TakeBrowser::Source::RamCompare) {
        const auto& plan=takeBrowser.comparisonPlan;
        canvas.printf("A/B %s %u/3",page==0?"A original":plan.loop()?"B loop":plan.normalize()?"B gain":"B crop",page+1);
    } else if (takeBrowser.source==seed::TakeBrowser::Source::RamSelect)
        canvas.printf("SEL %uf  L/R Start U/D End",ramCutSelection.step());
    else
#endif
    canvas.printf("%s %u/%u  %s",sd?"SD":takeBrowser.source==seed::TakeBrowser::Source::RamCrop?"CUT":takeBrowser.source==seed::TakeBrowser::Source::RamLoop?"LOOP":takeBrowser.source==seed::TakeBrowser::Source::RamNormalize?"GAIN":takeBrowser.source==seed::TakeBrowser::Source::Live?"LIVE":takeBrowser.source==seed::TakeBrowser::Source::RamSelect?"SEL":"RAM",page+1,takeBrowser.count,seed::TakeBrowser::label(row.result));
    canvas.setCursor(8,73);
    canvas.setTextColor(white);
    if (row.result!=seed::TakeStorage::Result::Ok) {
        canvas.print("No waveform for this slot");
        return;
    }
#ifdef SEED_RTOS_TAKE_PROBE
    if (takeBrowser.source==seed::TakeBrowser::Source::RamSelect) {
        const auto& cut=ramCutSelection.cuts();
        canvas.printf("%u%s - %u%s  (Z=cross)",cut.start.frame,cut.start.crossing?"Z":"",
                      cut.end.frame,cut.end.crossing?"Z":"");
    } else
#endif
    canvas.printf("Peak %u%%   Nonzero %u",unsigned(row.peak)*100/32768,unsigned(row.nonzero));
    // Fixed signed envelope: overview 16 bins, detail/fine 32 actual bins
    // of selected original-WAV window. Markers project exact frames.
    canvas.drawFastHLine(8,109,224,grey);
#ifdef SEED_RTOS_TAKE_PROBE
    if (takeBrowser.source==seed::TakeBrowser::Source::RamSelect &&
        ramCutSelection.resolution()!=seed::RamCutSelection::Resolution::Overview) {
        const auto& waveform=ramCutSelection.window();
        if (waveform.count && waveform.start<waveform.end) {
            for (unsigned i=0;i<waveform.count;++i) {
                const auto& bin=waveform.bins[i];
                const int x=8+int((2*i+1)*224/(2*waveform.count));
                const int top=109-int(bin.maximum)*16/32768;
                const int bottom=109-int(bin.minimum)*16/32768;
                canvas.drawFastVLine(x,top,bottom-top+1,mint);
            }
            const auto& cut=ramCutSelection.cuts();
            const auto mark=[&](unsigned frame,uint16_t color) {
                if (frame>=waveform.start && frame<=waveform.end)
                    canvas.drawFastVLine(8+int((frame-waveform.start)*224/(waveform.end-waveform.start)),91,36,color);
            };
            mark(cut.start.frame,0xffe0);mark(cut.end.frame,0x07ff);
            return;
        }
    }
#endif
    for (unsigned i=0;i<seed::TakePreview::bins;++i) {
        const auto& bin=row.waveform[i];
        const int top=109-int(bin.maximum)*16/32768;
        const int bottom=109-int(bin.minimum)*16/32768;
        canvas.drawFastVLine(14+14*i,top,bottom-top+1,mint);
    }
#ifdef SEED_RTOS_TAKE_PROBE
    if (takeBrowser.source==seed::TakeBrowser::Source::RamSelect) {
        const auto& cut=ramCutSelection.cuts();
        canvas.drawFastVLine(8+int(cut.start.frame*224/seed::Sampler::size),91,36,0xffe0);
        canvas.drawFastVLine(8+int(cut.end.frame*224/seed::Sampler::size),91,36,0x07ff);
    }
#endif
}
#endif

void drawPage(const ScreenState& state, const char* feedback, unsigned page, unsigned count) {
#ifdef SEED_RTOS_TAKE_PROBE
    if (isSampleRoutes(feedback)) {
        const auto r=sampleRouteView.row();
        const auto source=sampleRouteView.source();
        canvas.setTextColor(mint);canvas.setCursor(8,59);
        if (sampleRouteView.reviewing()) {
            canvas.printf("MAP Ch%u %u/%u (%u)",sampleRouteView.channel(),
                          sampleRouteView.reviewPage()+1,sampleRouteView.reviewPages(),sampleRouteView.stagedCount());
            canvas.setTextColor(white);
            for (unsigned i=0;i<seed::SampleRouteView::reviewRows;++i) {
                unsigned step=0,width=0;
                if (!sampleRouteView.reviewEntry(i,step,width)) break;
                canvas.setCursor(8,73+13*i);
                if (step) canvas.printf("%u S%02u W%03u F%04u",i+1,step,width,seed::SampleRouteView::anchor(r.osc,width));
                else canvas.printf("%u Base W%03u F%04u",i+1,width,seed::SampleRouteView::anchor(r.osc,width));
            }
            canvas.setCursor(8,112);canvas.print("1-3 Edit; U/D Page");
            canvas.setCursor(8,125);canvas.print("Bksp Back; Enter Draft");
            return;
        }
        if (sampleRouteView.positioning()) {
            canvas.printf("SAMPLE POS Ch%u %s",sampleRouteView.channel(),r.osc==6?"Grain":"Slice");
            canvas.setTextColor(white);canvas.setCursor(8,73);
            canvas.printf("Width %u -> frame %u",sampleRouteView.position(),sampleRouteView.frame());
            canvas.setCursor(8,86);
            const bool current=sampleRouteView.routeCurrent(state.mixer);
            if (current) canvas.printf("0 %s: %u free hits",sampleRouteView.hitsOnly()?"HITS":"ALL",sampleRouteView.freeHitCount(state.mixer));
            else canvas.print("Route changed; refresh");
            canvas.setCursor(8,99);
            if (sampleRouteView.step()) {
                const auto step=sampleRouteView.step();
                const char* hint=!current?"?":sampleRouteView.programmed(state.mixer,step)?"Hit":"Rest";
                canvas.printf("Step %u/%u %s%s",step,unsigned(r.cycle),hint,sampleRouteView.stepBlocked()?" Lock":"");
            } else canvas.print("Base patch");
            canvas.setCursor(8,112);
            canvas.printf("Map %u/9 %s%s",sampleRouteView.stagedCount(),sampleRouteView.stagedHere()?"Staged ":"",sampleRouteView.canUndoStage()?"u Undo":sampleRouteView.canRedoStage()?"y Redo":"");
            canvas.setCursor(8,125);
#ifdef SEED_ANCHOR_AUDITION
            using SnapState=seed::SampleAnchorSnapUi::State;
            const auto snapState=routeSnap.state();
            if (snapState==SnapState::Pending) canvas.print("Snap pending");
            else if (snapState==SnapState::Found) canvas.printf("Snap W%u; Tab stage",sampleRouteView.position());
            else if (snapState==SnapState::NoCrossing) canvas.print("No near-zero grid point");
            else if (snapState==SnapState::Refused) canvas.print("Snap refused; refresh");
            else if (const char* auditionText=routeAuditionText()) {
                const char* side=routeAudition.side()==seed::SampleRouteAuditionUi::Side::Draft?"A Draft":"B Original";
                if (routeAudition.width()<=100) canvas.printf("%s W%u %s",side,routeAudition.width(),auditionText);
                else canvas.printf("%s %s",side,auditionText);
            } else if (source==seed::Terminal::SampleRoutes::Source::Take && state.auditionReady &&
                     routeAudition.sourceMatches(state.auditionSourceRevision)) {
                unsigned original=0;
                if (sampleRouteView.originalAnchorWidth(original)) canvas.printf("a A / b B W%u / z Snap",original);
                else canvas.print("a Draft; b locked/unknown");
            }
            else
#endif
                canvas.print(sampleRouteView.stagedCount()?"Tab stage; Enter review":sampleRouteView.stepBlocked()?"Locked; no stage":"Tab stage; Enter draft");
            return;
        }
        canvas.printf("SAMPLE ROUTE  Ch%u",sampleRouteView.channel());
        canvas.setTextColor(white);canvas.setCursor(8,73);
        if (r.instrument) canvas.printf("%s%u  %s",seed::instrumentName(r.instrument),unsigned(r.id),r.melodic()?"Melodic":"Drum");
        else canvas.print("Empty channel");
        canvas.setCursor(8,86);
        canvas.printf("Shared source: %s",source==seed::Terminal::SampleRoutes::Source::Take?"Take":source==seed::Terminal::SampleRoutes::Source::Capture?"Capture":"Builtin");
        canvas.setCursor(8,99);
        canvas.printf("Osc %u %s  Width %u",unsigned(r.osc),r.osc==6?"Grain":r.osc==7?"Slice":"",unsigned(r.width));
        canvas.setCursor(8,112);canvas.printf("Osc locks %u  Pos %u",unsigned(r.oscLocks),unsigned(r.positionLocks));
        canvas.setCursor(8,125);canvas.print(r.melodic()?"L/R Position; no sample load":"Melodic channels only");
        return;
    }
    if (isTakeOutcomes(feedback)) {
        canvas.setTextColor(mint); canvas.setCursor(8,59); canvas.print("TAKE / SESSION OUTCOMES");
        const FeedbackChannel channels[]={FeedbackChannel::Ram,FeedbackChannel::Live,FeedbackChannel::Session};
        const char* names[]={"RAM","LIVE","SESSION"};
        for (unsigned i=0;i<3;++i) {
            const auto state=takeFeedback.outcome(channels[i]);
            canvas.setCursor(8,73+i*20);canvas.setTextColor(mint);
            canvas.printf("%s%s",names[i],state.ticket?" pending":"");
            canvas.setCursor(8,83+i*20);canvas.setTextColor(white);
            canvas.print(state.last?state.last:"No completed result");
        }
        return;
    }
    if (isLiveCut(feedback)) {
        const auto& cut=liveCutSnapshot;
        canvas.setTextColor(mint);canvas.setCursor(8,59);
        canvas.printf("LIVE CUT  radius %u",unsigned(cut.query.radius));
        canvas.setTextColor(white);canvas.setCursor(8,73);
        canvas.printf("Start %u > %u %s",unsigned(cut.query.start),unsigned(cut.start),cut.flags&1?"Z":"-");
        canvas.setCursor(8,86);canvas.printf("PCM %d / %d",int(cut.startBefore),int(cut.startAfter));
        canvas.setCursor(8,99);canvas.printf("End   %u > %u %s",unsigned(cut.query.end),unsigned(cut.end),cut.flags&2?"Z":"-");
        canvas.setCursor(8,112);canvas.printf("PCM %d / %d",int(cut.endBefore),int(cut.endAfter));
        canvas.setCursor(8,125);canvas.print("Z=cross   No edit applied");
        return;
    }
#endif
    canvas.setTextColor(mint);
    canvas.setCursor(8, 59);
    if (showHelp) { drawHelp(); return; }
    if (showAudio) {
        if (emulated) { canvas.print("Speaker timing needs a physical ADV"); return; }
        seed::AudioStats stats;
        xQueuePeek(audioReports, &stats, 0);
        canvas.print("Audio 0.9.0 / ");
        const unsigned id = state.visual.current;
        if (id == seed::noScene) canvas.print("22050 Hz");
        else for (const auto& bank : seed::collections) {
            if (id < bank.offset || id >= bank.offset + bank.count) continue;
            const unsigned pos = id - bank.offset;
            canvas.printf("%s %c%u", bank.command, 'A' + pos / 8, 1 + pos % 8);
            break;
        }
        canvas.setTextColor(white);
        canvas.setCursor(8, 73);
        canvas.printf("Blocks %u   Budget %u us", stats.blocks, blockMicros);
        canvas.setCursor(8, 86);
        canvas.printf("Mean %u us   Max %u us", stats.mean(), stats.serviceMax);
        canvas.setCursor(8, 99);
        canvas.setTextColor(stats.lateBlocks || stats.emptyBlocks || stats.rejectedBlocks ? amber : mint);
        canvas.printf("Late %u   Empty %u", stats.lateBlocks, stats.emptyBlocks);
        canvas.setCursor(8, 112);
        canvas.printf("Underruns %u   Rejected %u", stats.queueUnderruns, stats.rejectedBlocks);
        canvas.setCursor(8, 125);
        canvas.setTextColor(grey);
        if (!stats.everPrimed && stats.blocks >= 32 && stats.emptyBlocks >= stats.blocks - 1) {
            canvas.setTextColor(amber);
            canvas.print("Queue inactive. Check speaker");
        } else {
            canvas.printf("Queue %s  ", stats.everPrimed ? "primed" : "waiting");
            canvas.setTextColor(stats.overGoal ? amber : mint);
            canvas.printf(">=%u us %u", seed::audioGoalMicros, stats.overGoal);
        }
        return;
    }
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
    if (isTakeBrowser(feedback)) { drawTakeBrowser(page); return; }
    if (isTakeDiag(feedback)) { drawTakeDiag(page); return; }
#endif
    canvas.printf("%u/%u  ", page + 1, count);
    if (isListing(feedback)) {
        if (isSongPreview(feedback)) canvas.printf("Song %u  Factory recipe", previewSlot);
        else canvas.print(*feedback ? "Hotkeys" : "No hotkeys assigned");
        bindingLines(feedback, page);
    } else if (showMixer || state.reply == seed::Reply::Tracks) {
        const seed::MixerRows rows(state.status, state.mixer, state.drone.active);
        canvas.print("MIX");
        canvas.setCursor(65, 59);
        canvas.setTextColor(white);
        canvas.printf("%u BPM", state.status.bpm);
        canvas.setCursor(119, 59);
        canvas.printf("Master %u%%", state.mixer.masterLevel);
        canvas.setCursor(187, 59);
        canvas.setTextColor(state.status.paused ? amber : grey);
        if (state.status.paused) canvas.print("Paused");
        else if (state.status.running) {
            if (state.status.bar <= 99999) canvas.printf("%u.%u", state.status.bar, state.status.beat);
            else canvas.printf("Beat %u", state.status.beat);
        }
        else canvas.print("Stopped");
        for (unsigned i = page * trackRows; i < rows.count && i < (page + 1) * trackRows; ++i) {
            const auto& row = rows.rows[i];
            const unsigned y = 72 + i % trackRows * 21;
            const bool selected = selectedKey == row.key();
            const auto ink = selected ? mint : white;
            if (selected) canvas.fillRect(7, y, 11, 8, mint);
            canvas.setCursor(10, y);
            canvas.setTextColor(selected ? 0x0861 : grey);
            canvas.write(row.key());
            canvas.setCursor(24, y);
            canvas.setTextColor(ink);
            for (const char* c = row.name; *c; ++c) canvas.write(*c == '_' ? ' ' : *c);
            if (row.id) canvas.printf("%u", row.id);
            canvas.setCursor(105, y);
            canvas.setTextColor(white);
            if (row.drone()) canvas.print("Additive");
            else {
                const auto& ch = state.mixer.channels[row.slot];
                char detail[23];
                const int width = std::snprintf(detail, sizeof detail, "%s %s",
                                                seed::soundName(ch.sound), seed::patternName(ch.pattern));
                if (width >= int(sizeof detail)) std::memcpy(detail + sizeof detail - 4, "...", 4);
                for (const char* c = detail; *c; ++c) canvas.write(*c == '_' ? ' ' : *c);
            }
            canvas.setTextColor(grey);
            canvas.setCursor(24, y + 9);
            canvas.printf("Level %3u%%", row.level);
            if (!row.drone()) {
                canvas.setCursor(105, y + 9);
                canvas.printf("Send %3u%%", state.mixer.channels[row.slot].send);
            }
            canvas.setCursor(170, y + 9);
            canvas.setTextColor(*row.label ? amber : grey);
            canvas.print(*row.label ? row.label : "On");
        }
        if (!rows.count) {
            canvas.setCursor(8, 76);
            canvas.setTextColor(white);
            canvas.print("No tracks yet.");
            canvas.setCursor(8, 89);
            canvas.setTextColor(grey);
            canvas.print("Try kick1 808 house1");
        }
    } else {
        canvas.print(state.status.queued ? "Grooves (changes pending)" : "Groove recipes");
        canvas.setTextColor(white);
        for (unsigned row = 0; row < seed::grooveCount; ++row) {
            canvas.setCursor(8, 76 + row * 14);
            canvas.print(state.grooves.rows[row]);
        }
    }
}

void drawMixer(const ScreenState& state) {
    const auto& status = state.status;
    unsigned row = 0;
    const auto cell = [&](const char* name, unsigned id, const char* label, unsigned level) {
        const unsigned x = 8 + (row % 2) * 116, y = 86 + (row / 2) * 10;
        canvas.setCursor(x, y);
        canvas.setTextColor(white);
        canvas.print(name);
        if (id) canvas.printf("%u", id);
        if (*label) {
            canvas.setTextColor(amber);
            canvas.printf(" %s", label);
        } else {
            canvas.setTextColor(mint);
            canvas.setCursor(x + 84, y);
            canvas.printf("%3u%%", level);
        }
        ++row;
    };
    if (status.running || status.paused || state.mixer.waiting) {
        const seed::MixerRows rows(status, state.mixer, state.drone.active);
        for (unsigned i = 0; i < rows.count; ++i) {
            const auto& item = rows.rows[i];
            cell(item.name, item.id, item.label, item.level);
        }
    }
    canvas.setCursor(8, 59);
    canvas.setTextColor(grey);
    if (state.visual.capture) canvas.print("Recording post-mix...");
    else if (state.visual.take) canvas.print("Sampler: captured mix");
    else if (state.visual.current != seed::noScene)
        canvas.printf(row < 9 ? "%s %c" : "%.20s %c", seed::scenes[state.visual.current].title, 'A'+state.visual.current%2);
    else if (!status.running && !status.paused) canvas.print("Enter: Library    help: Commands");
    if (row < 9) canvas.setCursor(8, 126);
    else canvas.setCursor(146, 59);
    canvas.setTextColor(status.paused ? amber : mint);
    if (status.paused) canvas.print("Paused");
    else if (status.running) {
        if (row >= 9) canvas.printf("Bar %u.%u", status.bar, status.beat);
        else canvas.printf("Bar %u Beat %u", status.bar, status.beat);
    }

    canvas.setCursor(8, 72);
    canvas.setTextColor(white);
    canvas.printf("%u BPM  Master %u%%  %s", status.bpm, state.mixer.masterLevel, status.softClip ? "Soft" : "Hard");
    if (status.chord) canvas.printf("  %s%s %u/%u", seed::pitchName((status.chord - 1) % 12),
                                    status.chord > 12 ? "m" : "", status.chordIndex + 1, status.chordCount);
}

void drawTutorial() {
    if (!tutorial.active()) return;
    canvas.fillRect(0, 57, 240, 12, 0x0861);
    canvas.setCursor(8, 59);
    canvas.setTextColor(mint);
    canvas.print(tutorial.hint());
}

void draw(const ScreenState& state, bool busy, const char* padFeedback, unsigned helpPage, bool partial) {
    if (partial) canvas.fillRect(0, 57, 240, 78, 0x0861);
    else canvas.fillScreen(0x0861);
    canvas.setTextSize(1);
    auto* display = emulated ? static_cast<lgfx::LGFX_Device*>(&nativePanel) : &M5Cardputer.Display;
    if (visuals.page != seed::Visuals::Console) {
        visuals.draw(canvas,state.visual,state.status,state.mixer,millis());
        if (busy) {
            canvas.fillRect(0, 122, 240, 13, 0x0861);
            canvas.setTextColor(amber);
            canvas.setCursor(8, 124);
            canvas.print("Not applied: Queue busy");
        }
        canvas.pushSprite(display,0,0);
        return;
    }
    if (partial) {
        const auto pages = pageCount(state, padFeedback);
        if (pages) drawPage(state, padFeedback, helpPage % pages, pages);
        else { drawMixer(state); drawTutorial(); }
        display->setClipRect(0, 57, 240, 78);
        canvas.pushSprite(display, 0, 0);
        display->clearClipRect();
        return;
    }
    canvas.setTextColor(0xbfed);
    canvas.setCursor(8, promptY);
    canvas.print(">");
    canvas.setTextColor(0xffff);
    const unsigned cursorRow = cursor / columns;
    const unsigned firstRow = cursorRow > 2 ? cursorRow - 2 : 0;
    const unsigned first = firstRow * columns;
    for (unsigned i = first; i < length && i < first + 3 * columns; ++i) {
        canvas.setCursor(inputX + 6 * (i % columns), promptY + 11 * (i / columns - firstRow));
        canvas.write(line[i]);
    }
    canvas.drawFastHLine(inputX + 6 * (cursor % columns), promptY + 9 + 11 * (cursorRow - firstRow), 5, 0xbfed);

    const unsigned pages = pageCount(state, padFeedback);
    canvas.setTextColor(grey);
    canvas.setCursor(8, promptY + 38);
    if (busy) canvas.print("Not applied: Queue busy");
    else if (padFeedback && !isListing(padFeedback)) canvas.print(padFeedback);
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
    else if (isTakeBrowser(padFeedback)) canvas.print(takeBrowser.source==seed::TakeBrowser::Source::RamCompare ? "1=A 2=B 3=Diff Bksp Exit" : takeBrowser.source==seed::TakeBrowser::Source::RamSelect ? "1/2/3 Zoom EnterCut TabLoop" : takeBrowser.source==seed::TakeBrowser::Source::Live ? "Snapshot only   Bksp Exit" : "1-4 Fn+;/.  Tab draft  Bksp Exit");
    else if (isTakeDiag(padFeedback)) canvas.print("Fn+;/. Page  Bksp Exit");
#endif
#ifdef SEED_RTOS_TAKE_PROBE
    else if (isLiveCut(padFeedback)) canvas.print("Read-only cut points Bksp Exit");
    else if (isTakeOutcomes(padFeedback)) canvas.print("Last completed result Bksp Exit");
    else if (isSampleRoutes(padFeedback)) canvas.print(sampleRouteView.reviewing()?"1-3 Edit U/D Page EnterDraft":sampleRouteView.positioning()?"L/R Pos U/D Step 0 Filter":"1-8 Ch TabG EnterS L/R Pos");
#endif
    else if (isSongPreview(padFeedback)) canvas.print("Fn+;/. Page  Bksp Exit");
    else if (showHelp && guide.card >= 0) canvas.print("Fn+;/. Browse  Tab Copy  Bksp Up");
    else if (showMixer) {
        const seed::MixerRows rows(state.status, state.mixer, state.drone.active);
        const auto sel = rows.find(selectedKey);
        if (sel >= 0 && rows.rows[sel].id) {
            canvas.printf("0-9 Select  M %s  Bksp Exit", rows.rows[sel].muted ? "Unmute" : "Mute");
        } else if (rows.count) {
            canvas.print(pages > 1 ? "0-9 Select  Fn+;/. Page  Bksp Exit" : "0-9 Select  Bksp Exit");
        } else canvas.print("Bksp Exit");
    }
    else if (pages) canvas.print(pages > 1 ? "Fn+; / Fn+.  Page      Backspace Exit" : "Backspace Exit");
    else if (state.reply != seed::Reply::Empty && state.reply != seed::Reply::Stopped) {
        const auto result = seed::consoleFeedback(state.reply);
        const auto prefix = std::strlen(result.prefix);
        canvas.print(result.prefix);
        canvas.printf("%.*s", int(38 - prefix), result.detail);
    }
    else if (state.key.listening || (state.status.running && state.key.note < 128)) {
        if (state.key.note >= 128) canvas.print("Waiting for bass, lead or pad");
        else {
            canvas.printf("%s %s%d", state.key.listening ? "Note" : "Held", seed::pitchName(state.key.note % 12),
                          int(state.key.note / 12) - 1);
            if (state.key.mode) canvas.printf("  %s %s  %u%% confidence", seed::pitchName(state.key.tonic),
                        state.key.mode == seed::KeyMajor ? "major" : "minor", state.key.confidence);
            else canvas.print("  Scale unclear");
        }
    }
    if (pages) drawPage(state, padFeedback, helpPage % pages, pages);
    else if (startup.ready()) { drawMixer(state); drawTutorial(); }
    else {
        canvas.setCursor(8, 72);
        canvas.setTextColor(mint);
        canvas.print("Enter: Console    Tab: Play demo");
        canvas.setCursor(8, 87);
        canvas.setTextColor(white);
        canvas.print("Demo: mix, undo, swap a rhythm");
    }
    canvas.pushSprite(display, 0, 0);
}

void submitLine(const char* text, bool& busy, const char*& feedback) {
#ifdef SEED_SESSION_INSPECT_PROBE
    slotInfoExchange.dismiss();
    slotInfoStop.dismiss();
#endif
#ifdef SEED_RTOS_TAKE_PROBE
    takeFeedback.dismiss();
#endif
    if (!startup.ready()) {
        const auto reply = startup.submit(text);
        feedback = startup.ready() ? nullptr : seed::message(reply);
        setLine(startup.ready() ? "" : seed::startCommand);
        return;
    }
    // Tab adds a trailing space. UI commands and slot names should work
    // identically whether entered manually, recalled or completed.
    while (seed::blank(*text)) ++text;
    char trimmed[seed::lineCapacity];
    unsigned end = std::strlen(text);
    while (end && seed::blank(text[end-1])) --end;
    if (text[end]) {
        std::memcpy(trimmed, text, end);
        trimmed[end] = 0;
        text = trimmed;
    }
#ifdef SEED_ANCHOR_AUDITION
    seed::SampleAnchorAudition::Request previewRequest{};
    const auto previewParse=seed::SampleAnchorAudition::parse(text,previewRequest);
    if (previewParse!=seed::SampleAnchorAudition::Parse::Pass) {
        const bool ready=previewParse==seed::SampleAnchorAudition::Parse::Ready;
        if (!ready) feedback="Use sample audition grain/slice WIDTH";
        else feedback=queueAudition(previewRequest)?nullptr:"Stop; completed live take required";
        busy=false;showHelp=false;showMixer=false;selectedKey=0;tutorial.leave();setLine("");return;
    }
#endif
#ifdef SEED_BLE_MIDI_PROBE
    if(const char* ble=bleMidi.command(text)) {feedback=ble;busy=false;return;}
#endif
#ifdef SEED_USB_MIDI_PROBE
    if (const char* usb=usbMidi.command(text)) {feedback=usb;busy=false;return;}
#endif
#ifdef SEED_SESSION_INSPECT_PROBE
    if((pending==Transfer::SessionInspect || slotInfoStop.pending()) && seed::SessionInfoStopIntent::plainStop(text)) {
        slotInfoStop.request();
        feedback=seed::SessionInfoStopIntent::pendingMessage;
        busy=false;setLine("");return;
    }
#endif
    const int topic = seed::lookupHelp(text);
    showHelp = topic != seed::noHelp;
    if (showHelp) guide.card = topic;
    showMixer = seed::matches(text, "mix") || seed::matches(text, "tracks");
    selectedKey = 0;
    const bool reset = !emulated && seed::matches(text, "audio reset");
    if (reset && !queue("audio reset")) {
        busy = true;
        return;
    }
    showAudio = seed::matches(text, seed::audioCommand) || seed::matches(text, "audio reset");
    if (showAudio || showHelp || visuals.open(text, currentScene)) {
        tutorial.leave();
        historyOffset = 0;
        feedback = nullptr;
        busy = false;
        setLine("");
        return;
    }
#ifdef SEED_RTOS_TAKE_PROBE
    const auto ramCode=ramTakeUi.submit(text,enqueueRamTake);
    const auto liveCode=liveTakeUi.submit(text,[](const Command& event) noexcept {
        const uint32_t start=takeMicros();
        const bool accepted=xQueueSendToBack(commands,&event,0)==pdTRUE;
        liveInspectDiag.attempt(event,accepted,start);
        if (accepted) takeFeedback.admit(FeedbackChannel::Live,event.epoch);
        return accepted;
    });
#endif
#ifdef SEED_SD_READ_PROBE
    const auto sdRequest=seed::SdProbeRequest::parse(text);
#endif
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
    if (!std::strcmp(text,"sample diag")) {
        takeDiag.current=takeHeap();
        takeDiag.capturedAt=takeMicros();
        feedback=takeDiagTag;
        tutorial.leave();
    } else
#endif
#ifdef SEED_SD_READ_PROBE
    if (sdRequest.kind!=seed::SdProbeRequest::Kind::Pass) {
        if (sdRequest.kind==seed::SdProbeRequest::Kind::Usage) feedback="Use SD list/check/load/plan";
#ifndef SEED_RTOS_TAKE_PROBE
        else if (sdRequest.kind==seed::SdProbeRequest::Kind::Load) feedback="SD load requires RAM probe";
#endif
        else if (emulated || M5.getBoard()!=m5gfx::board_t::board_M5CardputerADV) feedback="SD: ADV only";
#ifdef SEED_RTOS_TAKE_PROBE
        else if (ramTakeUi.active()) feedback="RAM take busy";
#endif
        else {
            ScreenState last{};
            if (uxQueueMessagesWaiting(commands) || xQueuePeek(screenStates,&last,0)!=pdTRUE ||
                last.status.running || last.status.paused || !last.status.stopped)
                feedback="Stop before SD check";
            else {
                if (sdRequest.kind==seed::SdProbeRequest::Kind::Plan) {
                    takeDiag.io.measure(seed::TakeIoDiag::Action::Plan,takeMicros,takeHeap,[&] {
                        const auto plan=seed::planAdvTakeSave(sdRequest.slot);
                        feedback=seed::takeSavePlanMessage(plan);
                        using R=seed::TakeStorage::Result;
                        using P=seed::TakeSavePlan;
                        switch (plan) {
                            case P::Clear: return R::Ok;
                            case P::Occupied: return R::Conflict;
                            case P::Recovery: return R::Pending;
                            case P::NoDirectory: return R::Missing;
                            case P::Invalid: return R::Invalid;
                            default: return R::Unavailable;
                        }
                    });
                } else if (sdRequest.kind==seed::SdProbeRequest::Kind::List) {
                    const auto result=takeDiag.io.measure(seed::TakeIoDiag::Action::List,takeMicros,takeHeap,[&]{
                        return seed::listAdvTakes(takeBrowser) ? seed::TakeStorage::Result::Ok : seed::TakeStorage::Result::Unavailable;
                    });
                    if (result==seed::TakeStorage::Result::Ok) {
                        feedback=takeBrowserTag;
                        tutorial.leave();
                    } else feedback="SD list unavailable";
                } else
#ifdef SEED_RTOS_TAKE_PROBE
                if (sdRequest.kind==seed::SdProbeRequest::Kind::Load) {
                    const auto code=ramTakeUi.loadReadOnly(sdRequest.slot,
                        [&](unsigned slot,seed::TakeBuffer& bytes) {
                            return takeDiag.io.measure(seed::TakeIoDiag::Action::Load,takeMicros,takeHeap,
                                [&]{return seed::readAdvTake(slot,bytes);});
                        },enqueueRamTake);
                    feedback=seed::QueuedTakeUi::message(code);
                } else
#endif
                {
                    takeDiag.io.measure(seed::TakeIoDiag::Action::Check,takeMicros,takeHeap,[&]{
                        seed::TakeStorage::Result result=seed::TakeStorage::Result::Unavailable;
                        feedback=seed::probeAdvTake(sdRequest.slot,&result);
                        return result;
                    });
                }
            }
        }
    } else
#endif
#ifdef SEED_RTOS_TAKE_PROBE
    if (!std::strcmp(text,"sample outcomes")) {
        feedback=takeOutcomesTag;
        tutorial.leave();
    } else if (liveCode!=seed::LiveTakeUi::Code::Pass) {
        using Code=seed::LiveTakeUi::Code;
        feedback=liveCode==Code::Queued ? liveViewWaiting :
                 liveCode==Code::Pending ? "Inspection pending; retry later" : seed::LiveTakeUi::message(liveCode);
    } else if (ramCode!=seed::QueuedTakeUi::Code::Pass) {
        using Code=seed::QueuedTakeUi::Code;
        if (ramCode==Code::Waiting || ramCode==Code::CancelPending || ramCode==Code::CancelTooLate)
            takeFeedback.adopt(FeedbackChannel::Ram);
        if (ramCode==seed::QueuedTakeUi::Code::Compare) {
            seed::TakeComparison comparison{};
            const auto code=ramTakeUi.compare(comparison);
            if (code==seed::QueuedTakeUi::Code::Compare && takeBrowser.compare(comparison)) {
                feedback=takeBrowserTag;
                tutorial.leave();
            } else feedback=seed::QueuedTakeUi::message(code);
        } else if (ramCode==seed::QueuedTakeUi::Code::Select) {
            seed::TakePreview summary{};
            if (ramCutSelection.open(ramTakeUi,summary) && takeBrowser.ram(summary,seed::TakeBrowser::Source::RamSelect)) {
                feedback=takeBrowserTag;
                tutorial.leave();
            } else feedback="RAM selection unavailable";
        } else if (ramCode==seed::QueuedTakeUi::Code::View) {
            seed::TakePreview summary;
            const auto result=ramTakeUi.preview(summary);
            if (result==seed::QueuedTakeUi::Code::View && takeBrowser.ram(summary,ramTakeUi.previewSource())) {
                feedback=takeBrowserTag;
                tutorial.leave();
            } else feedback=seed::QueuedTakeUi::message(result);
        } else feedback=seed::QueuedTakeUi::message(ramCode);
    } else
#endif
#ifdef SEED_SESSION_INSPECT_PROBE
    if(!std::strcmp(text,"slot cancel")) {
        feedback=pending==Transfer::SessionInspect?"Slot inspection closing":"No slot inspection";
    } else
    if(!std::strcmp(text,"slot info") || !std::strncmp(text,"slot info ",10)) {
        feedback=requestSlotInfo(text);
    } else
#endif
    if (!std::strncmp(text, "save ", 5) || !std::strncmp(text, "load ", 5)) {
        feedback = requestSlot(text);
    } else if (!std::strcmp(text, "song") || !std::strncmp(text, "song ", 5)) {
        feedback = requestSong(text);
    } else feedback = hotkeys.configure(text);
    busy = !feedback && !queue(text);
    if (busy) return;
    if (!feedback) tutorial.submitted(text);
    if (!historyCount || std::strcmp(text, history[(historyNext + historySize - 1) % historySize]) != 0) {
        std::strcpy(history[historyNext], text);
        historyNext = (historyNext + 1) % historySize;
        if (historyCount < historySize) ++historyCount;
    }
    historyOffset = 0;
    setLine("");
}

} // namespace

void setup() {
    const auto emulator = seed::connectEmulator();
    if (emulator == seed::Emulator::Uart) seed::runEmulator(terminal);
    emulated = emulator == seed::Emulator::Cardputer;
    if (emulated) {
        if (!nativePanel.begin()) {
            while (true) delay(1000);
        }
        m5::In_I2C.begin(I2C_NUM_0, 8, 9);
        M5Cardputer.Keyboard.begin(std::make_unique<seed::EmulatedKeyboard>());
        pinMode(0, INPUT_PULLUP);
    } else {
        auto config = M5.config();
        config.internal_mic = false;
        M5Cardputer.begin(config, true);
        // Keep the I2S feeder above the display loop on core 1. The DSP
        // producer runs independently on core 0. Two output frames per sample.
        auto speaker = M5Cardputer.Speaker.config();
        speaker.sample_rate = sampleRate * 2;
        speaker.task_pinned_core = 1;
        speaker.task_priority = 5;
        M5Cardputer.Speaker.config(speaker);
        M5Cardputer.Speaker.setVolume(100);
    }
    canvas.setPsram(!emulated);
    canvas.createSprite(240, 135);
#ifdef SEED_BLE_MIDI_PROBE
    if(!emulated) bleMidi.begin(); // queues only; radio starts on explicit scan/connect
#endif
#ifdef SEED_USB_MIDI_PROBE
    if (!emulated) usbMidi.begin(); // queues only, explicit local arm still required
#endif
    commands = xQueueCreate(8, sizeof(Command));
    slotResults = xQueueCreate(1, sizeof(bool));
#ifdef SEED_RTOS_TAKE_PROBE
    ramTakeResults=xQueueCreate(1,sizeof(seed::QueuedTakeAck));
    liveTakeResults=xQueueCreate(1,sizeof(seed::LiveTakeAck));
#ifdef SEED_ANCHOR_AUDITION
    anchorSnapResults=xQueueCreate(1,sizeof(seed::SampleAnchorSnap::Ack));
#endif
#endif
    screenStates = xQueueCreate(1, sizeof(ScreenState));
    if (!emulated) audioReports = xQueueCreate(1, sizeof(seed::AudioStats));
    if (
#ifdef SEED_RTOS_TAKE_PROBE
        !ramTakeResults || !liveTakeResults ||
#ifdef SEED_ANCHOR_AUDITION
        !anchorSnapResults ||
#endif
#endif
        !slotResults || !commands || !screenStates || (!emulated && (!audioReports || !M5Cardputer.Speaker.begin())) ||
        xTaskCreatePinnedToCore(play, "Audio", 16384, nullptr, 3, nullptr, emulated ? 1 : 0) != pdPASS) {
        if (emulated) nativePanel.println("Audio initialization failed");
        else M5Cardputer.Display.println("Audio initialization failed");
        while (true) delay(1000);
    }
}

void loop() {
#ifdef SEED_BLE_MIDI_PROBE
    if(!emulated) bleMidi.service();
#endif
#ifdef SEED_USB_MIDI_PROBE
    if (!emulated) usbMidi.service(millis(),[]{return uint32_t(millis());});
#endif
    static uint64_t previousKeys = 0;
    static bool previousEnter = false, previousBackspace = false, previousTab = false;
    static bool previousUp = false, previousDown = false, previousLeft = false, previousRight = false;
    static bool queueBusy = false, closedPage = false;
    static bool padHeld = false;
    static bool redraw = true, displayedLive = false;
    static unsigned helpPage = 0, feedbackSince = 0;
    static const char* padFeedback = nullptr;
    static ScreenState screen{{130, 1, 1, 40, 40, false, false, false, 0}, seed::Reply::Empty, 0, {}, {}, {}};

#ifdef SEED_RTOS_TAKE_PROBE
    seed::LiveTakeAck liveAck{};
    if (xQueueReceive(liveTakeResults,&liveAck,0)==pdTRUE) {
        seed::Sampler::TakeEnvelope envelope{};
        seed::LiveCutInfo cut{};
        seed::Terminal::SampleRoutes routes{};
        const bool wasActive=liveTakeUi.active();
        const auto code=liveTakeUi.collect(liveAck,envelope,cut,routes);
        const bool released=wasActive && !liveTakeUi.active();
        liveInspectDiag.acknowledge(liveAck,released,takeMicros());
        const char* message=seed::LiveTakeUi::message(code);
        if (takeFeedback.complete(FeedbackChannel::Live,liveAck.epoch,released,message)) {
            if (code==seed::LiveTakeUi::Code::RoutesReady && sampleRouteView.open(routes)) {
#ifdef SEED_ANCHOR_AUDITION
                routeAudition.open(liveAck.ownerSourceRevision);routeSnap.dismiss();
#endif
                padFeedback=sampleRoutesTag;
                tutorial.leave();
                helpPage=0;
            } else if (code==seed::LiveTakeUi::Code::CutReady) {
                liveCutSnapshot=cut;
                padFeedback=liveCutTag;
                tutorial.leave();
                helpPage=0;
            } else if (code==seed::LiveTakeUi::Code::Ready && takeBrowser.live(envelope)) {
                padFeedback=takeBrowserTag;
                tutorial.leave();
                helpPage=0;
            } else padFeedback=message;
            feedbackSince=millis();
            redraw=true;
        } else if (released && isTakeOutcomes(padFeedback)) redraw=true;
    }
    seed::QueuedTakeAck ramAck{};
    if (xQueueReceive(ramTakeResults,&ramAck,0)==pdTRUE) {
        const bool wasActive=ramTakeUi.active();
        const auto code=ramTakeUi.collect(ramAck);
        const bool released=wasActive && !ramTakeUi.active();
        takeDiag.queue.acknowledge(ramAck,released,takeMicros());
        const char* message=seed::QueuedTakeUi::message(code);
        if (takeFeedback.complete(FeedbackChannel::Ram,ramAck.epoch,released,message)) {
            padFeedback=message;
            queueBusy=false;
            feedbackSince=millis();
            redraw=true;
        } else if (released && isTakeOutcomes(padFeedback)) redraw=true;
    }
#endif
    bool result;
    if (xQueueReceive(slotResults, &result, 0) == pdTRUE) {
#ifdef SEED_RTOS_TAKE_PROBE
        if (pending!=Transfer::None) {
            const char* finished=finishSlot(result);
            if (takeFeedback.complete(FeedbackChannel::Session,1,true,finished)) {
                padFeedback=finished;
                queueBusy=false;
                feedbackSince=millis();
                redraw=true;
            } else if (isTakeOutcomes(padFeedback)) redraw=true;
        }
#elif defined(SEED_SESSION_INSPECT_PROBE)
        if(pending==Transfer::SessionInspect && slotInfoExchange.awaitingGrant()) {
            using Grant=seed::SessionInfoExchange::Grant;
            const auto grant=slotInfoExchange.grant(result);
            if(grant==Grant::Refused) {
                slotInfoCancelMessage="Stop before slot info";
                const char* finished=finishSlot(false);
                if(slotInfoExchange.complete(finished,queueBusy,padFeedback)) {
                    feedbackSince=millis();redraw=true;
                }
            } else if(grant==Grant::Read || grant==Grant::Cancel) {
                const bool valid=grant==Grant::Read && readReservedSlot();
                if(!valid) slotInfoCancelMessage=grant==Grant::Cancel?"Slot inspection cancelled":"Slot empty or unavailable";
                slotInfoExchange.close(valid);
            }
        } else if(pending==Transfer::SessionInspect && slotInfoExchange.awaitingClose()) {
            const char* finished=finishSlot(result);
            if(slotInfoExchange.complete(finished,queueBusy,padFeedback)) {
                feedbackSince=millis();redraw=true;
            }
        } else if(pending!=Transfer::None && pending!=Transfer::SessionInspect) {
            padFeedback=finishSlot(result);
            queueBusy=false;feedbackSince=millis();redraw=true;
        }
#else
        padFeedback=finishSlot(result);
        queueBusy=false;
        feedbackSince=millis();
        redraw=true;
#endif
    }
#ifdef SEED_SESSION_INSPECT_PROBE
    // Retry only the close event; retain lease on a full queue and never
    // return the slot or allow Play before its owner close ACK.
    slotInfoExchange.retryClose([](const Command& event) noexcept {
        return xQueueSendToBack(commands,&event,0)==pdTRUE;
    });
    // Stop is never lost even if the reservation was refused because the
    // owner was already running. Deliver it only after returning the loan.
    if(slotInfoStop.pending() && pending==Transfer::None) {
        Command event{};
        if(Command::console(event,"stop") && xQueueSendToBack(commands,&event,0)==pdTRUE) {
            if(slotInfoStop.queued(queueBusy,padFeedback)) {
                feedbackSince=millis();redraw=true;
            }
        }
    }
#endif
#ifdef SEED_ANCHOR_AUDITION
    auto stopEditor=[&]() {
        takeFeedback.dismiss();
        const bool accepted=seed::stopSampleEditor(routeSnap,routeAudition,[]{return queue("stop");});
        queueBusy=!accepted;
        if (accepted) {
            tutorial.leave();
            showMixer = showHelp = showAudio = false;
            padFeedback = nullptr;
        }
    };
#endif
    bool stopPressed = false, receivedCommand = false;
    if (emulated) {
        auto& keyboard = M5Cardputer.Keyboard;
        keyboard.updateKeyList();
        keyboard.updateKeysState();
        static bool g0Held = false;
        const bool pressed = digitalRead(0) == LOW;
        stopPressed = pressed && !g0Held;
        g0Held = pressed;
        bool tooLong;
        if (const char* command = seed::readEmulatorCommand(tooLong)) {
            receivedCommand = true;
#ifdef SEED_SESSION_INSPECT_PROBE
            slotInfoExchange.dismiss();
            slotInfoStop.dismiss();
#endif
#ifdef SEED_ANCHOR_AUDITION
            const char* trimmed=command;
            while (seed::blank(*trimmed))++trimmed;
            // UART Stop has the same real owner event as the physical
            // button. Other deliberate UART input follows the same edit
            // cancellation guard as keyboard input before changing pages.
            if (!tooLong && startup.ready() && seed::matches(trimmed,"stop")) stopEditor();
            else if ((tooLong || *trimmed) &&
                     !seed::leaveSampleEditorForCommand(routeSnap,routeAudition,queueRouteAuditionEvent)) {
                queueBusy=true; // do not apply the incoming command if cancel could not queue
            } else
#endif
            if (tooLong) {
#ifdef SEED_RTOS_TAKE_PROBE
                takeFeedback.dismiss();
#endif
                queueBusy = false;
                padFeedback = seed::message(startup.ready() ? seed::Reply::LineTooLong : seed::Reply::StartRequired);
            } else if (*command) submitLine(command, queueBusy, padFeedback);
            if (isListing(padFeedback)) helpPage = 0;
            feedbackSince = millis();
            redraw = true;
        }
    } else {
        M5Cardputer.update();
        stopPressed = M5Cardputer.BtnA.wasPressed();
    }
    if (stopPressed && startup.ready()) {
#ifdef SEED_SESSION_INSPECT_PROBE
        slotInfoExchange.dismiss();
        slotInfoStop.dismiss();
#endif
#ifdef SEED_ANCHOR_AUDITION
        stopEditor();
#else
#ifdef SEED_RTOS_TAKE_PROBE
        takeFeedback.dismiss();
#endif
        tutorial.leave();
        showMixer = showHelp = showAudio = false;
#ifdef SEED_SESSION_INSPECT_PROBE
        if(pending==Transfer::SessionInspect || slotInfoStop.pending()) {
            slotInfoStop.request();
            queueBusy=false;padFeedback=seed::SessionInfoStopIntent::pendingMessage;
        } else
#endif
        {
            queueBusy = !queue("stop");
            padFeedback = nullptr;
        }
#endif
        feedbackSince = millis();
        redraw = true;
    }
    const auto& keys = M5Cardputer.Keyboard.keysState();
    // The library's isChange() only compares counts. Track positions so
    // swapping keys in one scan works, and releasing Fn never types its chord.
    const auto positionBit = [](const auto& pos) { return uint64_t{1} << (14 * pos.y + pos.x); };
    uint64_t held = 0;
    for (const auto& position : M5Cardputer.Keyboard.keyList()) held |= positionBit(position);
    static seed::Splash splash;
    const int frame = splash.advance(millis(), held || stopPressed || receivedCommand);
    if (frame != seed::Splash::finished) {
        if (frame >= 0) {
            seed::Splash::draw(canvas, frame);
            auto* display = emulated ? static_cast<lgfx::LGFX_Device*>(&nativePanel) : &M5Cardputer.Display;
            canvas.pushSprite(display, 0, 0);
        }
        delay(2);
        return;
    }
    if (held != previousKeys) {
        const auto pressed = held & ~previousKeys;
#ifdef SEED_SESSION_INSPECT_PROBE
        if(pressed) {slotInfoExchange.dismiss();slotInfoStop.dismiss();} // not a mere key release
#endif
#ifdef SEED_RTOS_TAKE_PROBE
        // A new deliberate key press/draft supersedes older ACK feedback;
        // mere key release does not dismiss an admitted command.
        if (pressed) takeFeedback.dismiss();
#endif
        previousKeys = held;
        redraw = true;
        unsigned modifiers = (keys.fn ? seed::Hotkeys::Function : 0) | (keys.ctrl ? seed::Hotkeys::Control : 0)
            | (keys.shift ? seed::Hotkeys::Shift : 0) | (keys.alt ? seed::Hotkeys::Alternate : 0)
            | (keys.opt ? seed::Hotkeys::Option : 0);
        char chord[2]{};
        unsigned keyCount = 0;
        // The Fn layer returns before M5Cardputer populates word and space.
        bool toggle = false;
        char typed[14 * 4]{};
        unsigned count = 0;
        for (const auto& position : M5Cardputer.Keyboard.keyList()) {
            const auto raw = M5Cardputer.Keyboard.getKeyValue(position).value_first;
            if (pressed & positionBit(position)) {
                if (keys.fn) toggle |= startup.ready() && raw == ' ';
                // These three HID codes overlap printable ASCII.
                else if (raw != KEY_BACKSPACE && raw != KEY_ENTER && raw != KEY_TAB) {
                    const auto value = M5Cardputer.Keyboard.getKey(position);
                    if (value >= 32 && value <= 126) typed[count++] = value;
                }
            }
            if ((raw >= 'a' && raw <= 'z') || (raw >= '0' && raw <= '9') || (keys.fn && (raw == '=' || raw == '-'))) {
                if (keyCount < 2) chord[keyCount] = raw;
                ++keyCount;
            }
        }
        const auto match = startup.ready() && keyCount <= 2 ? hotkeys.match(modifiers, chord[0], chord[1]) : seed::Hotkeys::Match{nullptr, false};
        const bool triggerPad = match.command && !padHeld;
#ifdef SEED_ANCHOR_AUDITION
        const bool previewKey=!length && !toggle && !triggerPad && !modifiers && count==1 && (typed[0]=='a' || typed[0]=='b') &&
            isSampleRoutes(padFeedback) && sampleRouteView.positioning() && !sampleRouteView.reviewing();
        const bool snapKey=!length && !toggle && !triggerPad && !modifiers && count==1 && typed[0]=='z' &&
            isSampleRoutes(padFeedback) && sampleRouteView.positioning() && !sampleRouteView.reviewing();
        if (pressed && !snapKey) routeSnap.dismiss();
        bool previewBlocked=false;
        if (pressed && !previewKey && routeAudition.pending()) {
            previewBlocked=!routeAudition.cancel(queueRouteAuditionEvent);
            queueBusy=previewBlocked;
            if (previewBlocked) feedbackSince=millis();
        } else if (pressed && !previewKey) routeAudition.dismiss();
        if (toggle && !previewBlocked) {
#else
        if (toggle) {
#endif
            queueBusy = !queue(screen.status.running ? "pause" : "play");
            feedbackSince = millis();
            padFeedback = nullptr;
        }
        const bool enter = keys.enter && !previousEnter;
#ifdef SEED_ANCHOR_AUDITION
        if (previewBlocked) {
            // Keep the current edit untouched until cancellation is queued.
        } else if (snapKey) {
            if (routeAudition.pending() || routeSnap.pending()) queueBusy=true;
            else {
                queueBusy=false;
                ScreenState latest{};
                if (xQueuePeek(screenStates,&latest,0)!=pdTRUE) latest=screen;
                routeSnap.request(sampleRouteView,latest.mixer,latest.auditionReady,
                    routeAudition.sourceMatches(latest.auditionSourceRevision),latest.revision,
                    latest.auditionSourceRevision,queueRouteAuditionEvent);
            }
            feedbackSince=millis();
        } else if (previewKey && routeSnap.pending()) {
            queueBusy=true;feedbackSince=millis(); // wait for dismissed read-only ACK
        } else if (previewKey) {
            queueBusy=false;
            ScreenState latest{};
            if (xQueuePeek(screenStates,&latest,0)!=pdTRUE) latest=screen;
            routeAudition.request(sampleRouteView,latest.mixer,latest.auditionReady,
                latest.revision,latest.auditionSourceRevision,queueRouteAuditionEvent,
                typed[0]=='a'?seed::SampleRouteAuditionUi::Side::Draft:seed::SampleRouteAuditionUi::Side::Original);
            feedbackSince=millis();
        } else
#endif
        if (!startup.ready() && keys.tab && !previousTab && !modifiers && !count) {
            queueBusy = !queue(seed::ConsoleGuide::demo);
            if (!queueBusy) {
                startup.submit(seed::startCommand);
                tutorial.begin();
                setLine("");
                padFeedback = nullptr;
            }
            feedbackSince = millis();
        } else if (visuals.page != seed::Visuals::Console) {
            char key = enter ? '\n' : 0;
            if (keys.backspace && !previousBackspace) key = 'q';
            if (!toggle && !modifiers) {
                if (count) key = typed[count - 1];
                if (key) {
                    const char* action = visuals.key(key,screen.status,screen.mixer,currentScene);
                    if (action) queueBusy = !queue(action);
                    padFeedback = nullptr;
                    feedbackSince = millis();
                }
            } else if (triggerPad && match.execute && (chord[0] == '=' || chord[0] == '-')) {
                queueBusy = !queue(match.command);
                feedbackSince = millis();
                padHeld = true;
            }
#ifdef SEED_RTOS_TAKE_PROBE
        } else if (!length && !toggle && !triggerPad && isSampleRoutes(padFeedback) &&
                   (enter || keys.backspace || keys.tab || keys.up || keys.down || keys.left || keys.right ||
                    (!modifiers && count && ((typed[0]>='1' && typed[0]<='8') ||
                     (sampleRouteView.positioning() && (typed[0]=='0' || typed[0]=='u' || typed[0]=='y')))))) {
            if (sampleRouteView.reviewing()) {
                if (keys.backspace && !previousBackspace) sampleRouteView.leaveReview();
                else if ((keys.up && !previousUp) || (keys.left && !previousLeft)) sampleRouteView.moveReview(false);
                else if ((keys.down && !previousDown) || (keys.right && !previousRight)) sampleRouteView.moveReview(true);
                else if (!modifiers && count && typed[0]>='1' && typed[0]<='3') sampleRouteView.editReviewEntry(unsigned(typed[0]-'1'));
                else if (enter) {
                    ScreenState latest{};
                    char command[seed::lineCapacity]{};
                    if (xQueuePeek(screenStates,&latest,0)!=pdTRUE) latest=screen;
                    if (sampleRouteView.draftMap(latest.mixer,command)) {
                        setLine(command);padFeedback=nullptr;closedPage=true;
                    } else {padFeedback="Route changed; refresh";feedbackSince=millis();closedPage=true;}
                }
            } else if (sampleRouteView.positioning()) {
                if (keys.backspace && !previousBackspace) sampleRouteView.leavePosition();
                else if (keys.left && !previousLeft) sampleRouteView.nudgePosition(false);
                else if (keys.right && !previousRight) sampleRouteView.nudgePosition(true);
                else if ((keys.up && !previousUp) || (keys.down && !previousDown)) {
                    ScreenState latest{};
                    if (xQueuePeek(screenStates,&latest,0)!=pdTRUE) latest=screen;
                    sampleRouteView.navigateStep(keys.up,latest.mixer);
                }
                else if (!modifiers && count && typed[0]=='0') sampleRouteView.toggleHitsOnly();
                else if (!modifiers && count && typed[0]=='u') sampleRouteView.undoStage();
                else if (!modifiers && count && typed[0]=='y') sampleRouteView.redoStage();
                else if (keys.tab && !previousTab) sampleRouteView.stagePosition();
                else if (enter && sampleRouteView.stagedCount()) sampleRouteView.beginReview();
                else if (enter && !sampleRouteView.stepBlocked()) {
                    ScreenState latest{};
                    char command[seed::lineCapacity]{};
                    if (xQueuePeek(screenStates,&latest,0)!=pdTRUE) latest=screen;
                    if (sampleRouteView.draftPosition(latest.mixer,command)) {
                        setLine(command);padFeedback=nullptr;closedPage=true;
                    } else {padFeedback="Route changed; refresh";feedbackSince=millis();closedPage=true;}
                }
            } else if (keys.backspace && !previousBackspace) {padFeedback=nullptr;closedPage=true;}
            else if (((keys.left && !previousLeft) || (keys.right && !previousRight)) && sampleRouteView.beginPosition()) {
                sampleRouteView.nudgePosition(keys.right);
            }
            else if (!modifiers && count && typed[0]>='1' && typed[0]<='8') sampleRouteView.select(unsigned(typed[0]-'0'));
            else if (keys.up && !previousUp) sampleRouteView.move(false);
            else if (keys.down && !previousDown) sampleRouteView.move(true);
            else if (enter || (keys.tab && !previousTab)) {
                ScreenState latest{};
                char command[seed::lineCapacity]{};
                if (xQueuePeek(screenStates,&latest,0)!=pdTRUE) latest=screen;
                if (sampleRouteView.draft(latest.mixer,keys.tab?seed::SampleRouteView::Mode::Grain:seed::SampleRouteView::Mode::Slice,command)) {
                    setLine(command);padFeedback=nullptr;closedPage=true;
                } else {
                    padFeedback="Route unavailable; refresh";
                    feedbackSince=millis();
                    closedPage=true;
                }
            }
        } else if (!length && !toggle && !triggerPad && (isLiveCut(padFeedback) || isTakeOutcomes(padFeedback)) &&
                   (enter || keys.backspace || keys.tab)) {
            if (keys.backspace && !previousBackspace) {padFeedback=nullptr; closedPage=true;}
#endif
#if defined(SEED_SD_READ_PROBE) || defined(SEED_RTOS_TAKE_PROBE)
        } else if (!length && !toggle && !triggerPad && isTakeBrowser(padFeedback) &&
                   (enter || keys.backspace || keys.tab || keys.up || keys.down ||
                    keys.left || keys.right || (!modifiers && count && typed[0]>='1' && typed[0]<='4'))) {
            const unsigned pages=takeBrowser.count;
            if (keys.backspace && !previousBackspace) {
                padFeedback=nullptr;
                closedPage=true;
            }
#ifdef SEED_RTOS_TAKE_PROBE
            else if (takeBrowser.source==seed::TakeBrowser::Source::RamSelect) {
                using Move=seed::RamCutSelection::Move;
                bool valid=ramCutSelection.current(ramTakeUi);
                if (valid && keys.left && !previousLeft) valid=ramCutSelection.move(ramTakeUi,Move::StartLeft);
                else if (valid && keys.right && !previousRight) valid=ramCutSelection.move(ramTakeUi,Move::StartRight);
                else if (valid && keys.up && !previousUp) valid=ramCutSelection.move(ramTakeUi,Move::EndRight);
                else if (valid && keys.down && !previousDown) valid=ramCutSelection.move(ramTakeUi,Move::EndLeft);
                else if (valid && !modifiers && count && typed[0]>='1' && typed[0]<='3') {
                    using Resolution=seed::RamCutSelection::Resolution;
                    valid=ramCutSelection.setResolution(ramTakeUi,typed[0]=='1'?Resolution::Overview:
                                                        typed[0]=='2'?Resolution::Detail:Resolution::Exact);
                } else if (valid && ((enter && !previousEnter) || (keys.tab && !previousTab))) {
                    char command[seed::lineCapacity]{};
                    valid=ramCutSelection.draft(ramTakeUi,command,keys.tab?seed::RamCutSelection::Draft::Loop:
                                                                seed::RamCutSelection::Draft::Crop);
                    if (valid) { setLine(command); padFeedback=nullptr; closedPage=true; }
                }
                if (!valid) { padFeedback="RAM selection expired"; feedbackSince=millis(); closedPage=true; }
            }
#endif
            else if (keys.tab && !previousTab) {
                char command[seed::lineCapacity]{};
                if (takeBrowser.loadCommand(helpPage%pages,sdDraftEnabled,command)) {
                    setLine(command); // draft only: separate Enter submits
                    padFeedback=nullptr;
                    closedPage=true;
                }
            } else if (keys.up && !previousUp) helpPage=(helpPage+pages-1)%pages;
            else if (keys.down && !previousDown) helpPage=(helpPage+1)%pages;
            else if (!modifiers && count && typed[0]>='1' && unsigned(typed[0]-'1')<pages)
                helpPage=unsigned(typed[0]-'1');
#endif
        } else if (!length && !toggle && !triggerPad && showHelp &&
                   (enter || keys.backspace || keys.tab || keys.up || keys.down ||
                    (!modifiers && count && typed[0] >= '1' && typed[0] <= '8'))) {
            if (keys.backspace && !previousBackspace) {
                if (guide.card >= 0) guide.card = seed::helpIndex;
                else { showHelp = false; closedPage = true; }
            } else if (keys.tab && !previousTab && guide.card >= 0) {
                setLine(seed::cards[guide.card].example);
                showHelp = false;
                closedPage = true;
            } else if (keys.up && !previousUp) guide.move(true);
            else if (keys.down && !previousDown) guide.move(false);
            else if (!modifiers && count && typed[0] >= '1' && typed[0] <= '8')
                guide.card = seed::firstCard(typed[0]-'1');
        } else if (!length && !modifiers && count == 1 && showMixer && !triggerPad &&
                   ((typed[0] >= '0' && typed[0] <= '9') || (typed[0] == 'm' && selectedKey))) {
            const seed::MixerRows rows(screen.status, screen.mixer, screen.drone.active);
            const int index = rows.find(typed[0] == 'm' ? selectedKey : typed[0]);
            if (index >= 0) {
                selectedKey = rows.rows[index].key();
                helpPage = unsigned(index) / trackRows;
                char action[32];
                if (typed[0] == 'm' && seed::MixerRows::toggle(rows.rows[index],action)) {
                    queueBusy = !queue(action);
                    feedbackSince = millis();
                }
            }
        } else if (enter && startup.ready() && !length) {
            tutorial.leave();
            showAudio = showMixer = false;
            closedPage = true;
            visuals.browse(currentScene);
        } else {
            if (triggerPad) {
                feedbackSince = millis();
                queueBusy = false;
                if (match.execute && keyCount == 1 && (chord[0] == '=' || chord[0] == '-')) {
                    queueBusy = !queue(match.command);
                    padFeedback = nullptr;
                } else {
                    setLine(match.command);
                    padFeedback = "Hotkey loaded";
                }
                padHeld = true;
            } else if (!padHeld && !toggle) {
                if (count && (showHelp || showMixer)) {
                    showHelp = showMixer = false;
                    closedPage = true;
                }
                for (unsigned i = 0; i < count; ++i) put(typed[i]);
            }
            const unsigned pages = !length && (!closedPage || showAudio || showMixer || isListing(padFeedback))
                ? pageCount(screen, padFeedback) : 0;
            if (keys.backspace && !previousBackspace) {
                if (pages) {
                    padFeedback = nullptr;
                    showAudio = showMixer = false;
                    closedPage = true;
                } else if (!length && tutorial.active()) tutorial.leave();
                else erase();
            }
            if (keys.tab && !previousTab && startup.ready() && cursor == length) {
                const char* example = !length ? tutorial.example() : nullptr;
                if (example) setLine(example);
                else if (seed::completeCommand(line)) length = cursor = std::strlen(line);
            }
            const bool up = keys.up && !previousUp, down = keys.down && !previousDown;
            if (up || down) {
                if (pages) { helpPage = (helpPage + (up ? pages - 1 : 1)) % pages; selectedKey = 0; }
                else recall(up);
            }
            if (keys.left && !previousLeft && cursor) --cursor;
            if (keys.right && !previousRight && cursor < length) ++cursor;
            if (((keys.enter && !previousEnter) || (triggerPad && match.execute && chord[0] != '=' && chord[0] != '-')) && length) {
                submitLine(line, queueBusy, padFeedback);
                feedbackSince = millis();
                if (isListing(padFeedback)) helpPage = 0;
            }
        }
        if (!keyCount) padHeld = false;
        previousTab = keys.tab;
        previousEnter = keys.enter;
        previousBackspace = keys.backspace;
        previousUp = keys.up;
        previousDown = keys.down;
        previousLeft = keys.left;
        previousRight = keys.right;
    }

    const unsigned previousRevision = screen.revision;
    xQueueReceive(screenStates, &screen, 0);
#ifdef SEED_ANCHOR_AUDITION
    const auto oldAuditionState=routeAudition.state();
    routeAudition.observe(screen.auditionSourceRevision,screen.auditionTicket,routeAuditionReply(screen.reply));
    redraw |= oldAuditionState!=routeAudition.state();
    // The ACK can arrive before its corresponding display snapshot. Never
    // apply a suggestion against that older snapshot or a newer owner command.
    seed::SampleAnchorSnap::Ack snapAck{};
    if (xQueuePeek(anchorSnapResults,&snapAck,0)==pdTRUE &&
        int32_t(screen.revision-snapAck.completedRevision)>=0 &&
        xQueueReceive(anchorSnapResults,&snapAck,0)==pdTRUE) {
        const bool activeEditor=visuals.page==seed::Visuals::Console && !length && !closedPage &&
            isSampleRoutes(padFeedback) && sampleRouteView.positioning() && !sampleRouteView.reviewing();
        const auto oldSnapState=routeSnap.state();
        if (routeSnap.collect(snapAck,sampleRouteView,screen.revision,screen.auditionSourceRevision,activeEditor)) {
            queueBusy=false;feedbackSince=millis();redraw=true;
        } else if (activeEditor && oldSnapState!=routeSnap.state()) redraw=true;
    }
#endif
    currentScene = screen.visual.current;
    if (screen.revision != previousRevision) {
        tutorial.observe(screen.reply);
        if (!isListing(padFeedback) && !selectedKey) helpPage = 0;
        if (screen.reply == seed::Reply::Help && !showHelp) { showHelp = true; guide.card = seed::helpIndex; }
        closedPage = false;
        feedbackSince = millis();
    }
    const bool feedbackExpired = millis() - feedbackSince >= 2800;
    const bool visible = !feedbackExpired || isListing(padFeedback);
    static bool lastFeedbackVisible = false;
    redraw |= screen.revision != previousRevision || visible != lastFeedbackVisible;
    lastFeedbackVisible = visible;
    const bool live = !showHelp && (screen.status.running || screen.key.listening);
    static unsigned lastDraw = 0;
    const unsigned interval = redraw || emulated ? 33 : showAudio ? 250 :
                              visuals.page == seed::Visuals::Console ? 100 : 50;
    if ((redraw || live || displayedLive) && millis() - lastDraw >= interval) {
        lastDraw = millis();
        auto displayState = screen;
        if (closedPage || (!visible && !pageCount(screen, padFeedback))) displayState.reply = seed::Reply::Empty;
        const bool partial = !redraw && !emulated && visuals.page == seed::Visuals::Console &&
                             !screen.key.listening && screen.key.note >= 128 && !showHelp && startup.ready();
        draw(displayState, queueBusy && visible, visible ? padFeedback : nullptr, helpPage, partial);
        redraw = false;
        displayedLive = live;
    }
    if (!emulated) reportAudio();
    delay(2);
}
