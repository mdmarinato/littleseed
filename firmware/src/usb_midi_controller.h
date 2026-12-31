// SPDX-License-Identifier: MIT
#pragma once
#ifdef SEED_USB_MIDI_PROBE
#include "usb_midi_device.h"
#include "usb_midi_owner.h"
#include "usb_midi_sent.h"
#include "library.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <cstdio>
#include <cstring>

namespace seed::usb_midi {
// Transport/command on UI task, musical state on audio task. Each queue is
// fixed-capacity and nonblocking; USB I/O never runs on the audio task.
class Controller {
public:
    explicit Controller(unsigned sampleRate) : owner_(sampleRate) {}
    static constexpr unsigned rxCapacity=16, ignoredCapacity=8, txCapacity=96;
    static constexpr unsigned sendBudget=8;
    static constexpr uint32_t releaseDeadline=100;
    bool begin() {
        link_=xQueueCreate(1,sizeof(Link));
        fault_=xQueueCreate(1,sizeof(FaultInfo));
        rx_=xQueueCreate(rxCapacity,sizeof(TimedInput));
        ignored_=xQueueCreate(ignoredCapacity,sizeof(TimedInput));
        tx_=xQueueCreate(txCapacity,sizeof(TimedOutput));
        status_=xQueueCreate(1,sizeof(OwnerStatus));
        rxReport_=xQueueCreate(1,sizeof(RxSnapshot));
        monitorControl_=xQueueCreate(1,sizeof(ble_midi::MonitorRequest));
        if (!available()) return false;
        Link idle{};FaultInfo zero{};OwnerStatus snapshot{};
        xQueueOverwrite(link_,&idle);xQueueOverwrite(fault_,&zero);
        xQueueOverwrite(status_,&snapshot);publishRx();
        return true;
    }
    bool available() const {return link_ && fault_ && rx_ && ignored_ && tx_ && status_ && rxReport_ && monitorControl_;}
    const char* command(const char* text) {
        if (std::strncmp(text,"usb ",4)) return nullptr;
        if (!available()) return "USB MIDI unavailable";
        if (!std::strcmp(text,"usb tx lanes")) {
            char lanes[5]{};ble_midi::formatMdmaLanes(transmitLanes_,lanes);
            std::snprintf(feedback_,sizeof feedback_,"TX lanes %s; usb help lanes",lanes);return feedback_;
        }
        if (!std::strcmp(text,"usb help lanes")) return "1 drums 2 bass 4 lead 5 pad";
        if (!std::strcmp(text,"usb monitor") || !std::strcmp(text,"usb monitor on") ||
            !std::strcmp(text,"usb monitor off")) return monitorCommand(text);
        if (!std::strcmp(text,"usb status")) {
            char lanes[5]{};ble_midi::formatMdmaLanes(transmitLanes_,lanes);
            OwnerStatus snapshot{};xQueuePeek(status_,&snapshot,0);syncMonitor(snapshot);
            if (closing_) {
                std::snprintf(feedback_,sizeof feedback_,"USB releasing %u notes",sentNotes_.count());
            } else if (epoch_) {
                const bool known=snapshot.epoch==epoch_;
                if (!known) snapshot={};
                const char* monitor=pendingMonitorTicket_?"RXwait":!known?"RXawait":snapshot.monitor?"RXon":"RXoff";
                const char phases[]="IARPC";
                const char phase=snapshot.phase<sizeof phases-1?phases[snapshot.phase]:'?';
                const char* role=role_==ClockRole::Local?"leader":role_==ClockRole::Remote?"follower":"monitor";
                if (role_==ClockRole::Local)
                    std::snprintf(feedback_,sizeof feedback_,"USB leader TX%s L%s %s keys %u v%u sent %u",
                        snapshot.txArmed?"on":transmit_?"wait":"off",lanes,monitor,snapshot.keys,snapshot.voices,sentNotes_.count());
                else {char bpm[4];ble_midi::formatFollowerBpm(snapshot.bpm,bpm);
                    std::snprintf(feedback_,sizeof feedback_,"USB %s%c %s; keys %u v%u d%u %s BPM",
                        role,role_==ClockRole::Remote?phase:' ',monitor,snapshot.keys,snapshot.voices,snapshot.dropped,bpm);}
            } else if (peerConflict_!=PeerClockConflict::None) {
                std::snprintf(feedback_,sizeof feedback_,"USB fault clock conflict %s; %s",conflictName(peerConflict_),
                    unconfirmed_?"peer release unconfirmed":"explicit rearm");
            } else std::snprintf(feedback_,sizeof feedback_,"USB %s; %s RX%s TX%s L%s",
                device().ready()?"ready":"unmounted",unconfirmed_?"fault; peer release unconfirmed":faulted_?"fault, rearm":"off",
                audible_?"on":"off",transmit_?"on":"off",lanes);
            return feedback_;
        }
        if (!std::strcmp(text,"usb diag")) {
            const auto& d=due_.stats;
            std::snprintf(feedback_,sizeof feedback_,"Q%u/%u L%u/%u G%lu P%lu E%lu",d.depth,d.depthMax,d.late,d.lateMax,
                          (unsigned long)d.groups,(unsigned long)d.packets,(unsigned long)d.events);
            return feedback_;
        }
        if (!std::strcmp(text,"usb diag fault")) {
            const auto& d=due_.stats;
            std::snprintf(feedback_,sizeof feedback_,"W%lu S%lu B%lu R%lu T%lu F%lu",(unsigned long)d.waits,
                          (unsigned long)d.stale,(unsigned long)d.bunched,(unsigned long)d.reversed,
                          (unsigned long)d.writeFaults,(unsigned long)d.linkFaults);
            return feedback_;
        }
        if (!std::strcmp(text,"usb diag release")) {
            std::snprintf(feedback_,sizeof feedback_,"A%u R%u F%u U%u S%u",releaseStats_.attempted,
                          releaseStats_.released,releaseStats_.failed,releaseStats_.unresolved,releaseStats_.stopFailed);
            return feedback_;
        }
        if(!std::strncmp(text,"usb diag rx",11) && (!text[11] || text[11]==' ')) return rxDiagnostic(text+11);
        if (!std::strcmp(text,"usb off")) {
            const auto state=off(false);
            return state==Close::Done?"USB MIDI off":state==Close::Pending?"USB releasing notes":
                unconfirmedNotes_?"USB off; peer notes unconfirmed":"USB off; peer stop unconfirmed";
        }
        if (closing_) return "USB releasing notes";
        if (epoch_) return "USB: off first";
        if (!std::strcmp(text,"usb notes on")) {audible_=true;return "USB notes monitor on";}
        if (!std::strcmp(text,"usb notes off")) {audible_=false;return "USB notes monitor off";}
        if (!std::strcmp(text,"usb tx notes on")) {transmit_=true;return "USB local notes TX on";}
        if (!std::strcmp(text,"usb tx notes off")) {transmit_=false;return "USB local notes TX off";}
        if (!std::strncmp(text,"usb tx lanes ",13)) {
            uint16_t mask=0;
            if (!ble_midi::parseMdmaLanes(text+13,mask)) return "TX lanes: unique digits 1245";
            transmitLanes_=mask;
            char lanes[5]{};ble_midi::formatMdmaLanes(mask,lanes);
            std::snprintf(feedback_,sizeof feedback_,"TX lanes %s selected",lanes);return feedback_;
        }
        ClockRole role{};
        if (!std::strcmp(text,"usb arm leader")) role=ClockRole::Local;
        else if (!std::strcmp(text,"usb arm follower")) role=ClockRole::Remote;
        else if (!std::strcmp(text,"usb arm monitor")) role=ClockRole::None;
        else return "usb arm leader/follower/monitor";
        if (role!=ClockRole::Local && transmit_) return "TX notes require leader (off first)";
        // Require a host MIDI mount and bounded drain before local opt-in.
        const uint32_t candidate=device().epoch();
        if (!device().arm(candidate,role)) return "USB MIDI not ready";
        role_=role;epoch_=candidate;faulted_=false;runningSent_=false;
        unconfirmed_=unconfirmedNotes_=false;sentNotes_.clear();
        clockSeen_=false;clockArrival_=0;due_.reset();releaseStats_={};rejectedPackets_=diagnosticDrops_=0;
        collision_.reset();peerConflict_=PeerClockConflict::None;pendingMonitorTicket_=0;
        Link next{epoch_,role_,audible_,transmit_,transmitLanes_};xQueueOverwrite(link_,&next);
        return role==ClockRole::Local?"USB leader: stop/play":
            role==ClockRole::Remote?"USB follower: await Start":"USB MIDI monitoring";
    }

    void service(uint32_t now) {service(now,[now]{return now;});} // deterministic host clock
    template<class Wall> void service(uint32_t now,Wall wall) {
        if (!available()) return;
        serviceNow_=now;
        if (closing_) {cleanup();return;}
        FaultInfo fault{};xQueuePeek(fault_,&fault,0);
        if (epoch_ && fault.epoch==epoch_) {due_.linkFault();off(true,fault.reason,fault.conflict);return;}
        RxFault rxFault=RxFault::None;
        // USB MIDI carries no sender timestamps. An exhausted endpoint
        // budget (including its final subsequent drain) cannot prove fresh
        // F8 arrivals. Tentatively observe the eligible poll, committing
        // evidence only once the transport establishes a complete drain.
        const bool wasDrained=device().drained();
        auto provisional=collision_;
        PeerClockConflict provisionalReason=PeerClockConflict::None;
        const auto queueInput=[&](Input event,bool ignored) {
            if (event.epoch!=epoch_) return;
            // Explicit peer FA/FB remains immediate even on a saturated
            // poll or after musical RX overflow; FC clears the candidate.
            // Only F8 cadence is provisional until clean drain is known.
            if (ignored && role_==ClockRole::Local) {
                const auto m=event.message;
                const ble_midi::Message observation{0,m.status,m.data1,m.data2};
                if(m.status==0xF8) {
                    if(wasDrained) provisionalReason=provisional.observe(observation,now,false);
                } else {
                    const auto reason=collision_.observe(observation,now,false);
                    if(reason!=PeerClockConflict::None) {peerConflict_=reason;return;}
                    provisionalReason=provisional.observe(observation,now,false);
                }
            }
            if (rxFault!=RxFault::None || peerConflict_!=PeerClockConflict::None) return;
            if (!ignored && role_==ClockRole::Remote) {
                const auto status=event.message.status;
                if (status==0xFA || status==0xFB || status==0xFC) clockSeen_=false;
                if (status==0xF8) {
                    // No packet timestamps in USB MIDI 1.0. Do not advance
                    // a sequencer in a burst when UI/host has batched clocks.
                    if (clockSeen_ && now-clockArrival_<8) {rxFault=RxFault::Other;return;}
                    clockArrival_=now;clockSeen_=true;
                }
            }
            const TimedInput rx{event,now,ignored};
            if (ignored) {
                // Do not let telemetry-only clock traffic starve real notes
                // or follower events. Missed diagnostics are counted, not fatal.
                if(xQueueSendToBack(ignored_,&rx,0)!=pdTRUE && diagnosticDrops_!=UINT32_MAX) ++diagnosticDrops_;
            } else if (xQueueSendToBack(rx_,&rx,0)!=pdTRUE) rxFault=RxFault::Overflow;
        };
        const auto polled=device().poll([&](Input event){queueInput(event,false);},
                                        [&](Input ignored){queueInput(ignored,true);});
        if(epoch_ && role_==ClockRole::Local && peerConflict_==PeerClockConflict::None) {
            if(wasDrained && device().drained()) {
                collision_=provisional;
                peerConflict_=provisionalReason;
            } else collision_.reset();
        }
        if (epoch_) {
            if(UINT32_MAX-rejectedPackets_<polled.rejected) rejectedPackets_=UINT32_MAX;
            else rejectedPackets_+=polled.rejected;
        }
        if (epoch_ && peerConflict_!=PeerClockConflict::None) {
            due_.linkFault();off(true,RxFault::Conflict,peerConflict_);return;
        }
        if (epoch_ && (!device().armed() || device().epoch()!=epoch_ || rxFault!=RxFault::None)) {
            due_.linkFault();off(true,rxFault==RxFault::None?RxFault::Loss:rxFault);return;
        }
        if (!epoch_) {
            TimedOutput stale{};
            for (unsigned i=0;i<txCapacity && xQueueReceive(tx_,&stale,0)==pdTRUE;++i) {}
            return;
        }
        due_.begin(now,uxQueueMessagesWaiting(tx_));
        TimedOutput out{};
        for (unsigned i=0;i<sendBudget && xQueuePeek(tx_,&out,0)==pdTRUE;++i) {
            if(out.epoch!=epoch_) {xQueueReceive(tx_,&out,0);continue;}
            const auto status=out.message.status;
            const auto decision=due_.check(out.due,status,wall());
            if (decision==ble_midi::DuePolicy::Decision::Wait) break;
            if (decision==ble_midi::DuePolicy::Decision::Fault) {serviceNow_=wall();off(true);return;}
            // A malformed/stale producer must not bypass the explicit musical
            // role or lane allowlist, even if its raw packet would be legal MIDI.
            if (!clock(status) && (role_!=ClockRole::Local || !transmit_ ||
                    (status>>4!=8 && status>>4!=9) || !(transmitLanes_&(1u<<(status&15))))) {
                due_.writeFault();off(true);return;
            }
            if (!sentNotes_.permits(out.message)) {due_.writeFault();off(true);return;}
            if (xQueueReceive(tx_,&out,0)!=pdTRUE) {due_.linkFault();off(true);return;}
            if (!device().sendLocal(epoch_,out.message)) {due_.writeFault();serviceNow_=wall();off(true);return;}
            // Ledger and accepted transport state precede the post-write age
            // check: a slow but accepted write may still require scoped panic.
            sentNotes_.committed(out.message);
            if (status==0xFA || status==0xFB) runningSent_=true;
            else if (status==0xFC) runningSent_=false;
            const uint32_t finished=wall();
            if (!due_.sent(out.due,1,clock(status),status==0xF8,status==0xFA,finished)) {
                serviceNow_=finished;off(true);return;
            }
        }
    }

    // Audio owner API. Bounds mirror UI, queue failures invalidate epoch.
    void ownerBegin(Terminal& engine,Player& player,uint32_t now) {
        ownerBegin(engine,player,now,[now]{return now;}); // deterministic host clock
    }
    template<class Wall> void ownerBegin(Terminal& engine,Player& player,uint32_t now,Wall wall) {
        Link link{};FaultInfo fault{};
        xQueuePeek(link_,&link,0);xQueuePeek(fault_,&fault,0);
        const bool previous=fault.epoch && fault.epoch==owner_.connectionEpoch();
        const RxFault previousFault=previous?fault.reason:RxFault::Loss;
        const PeerClockConflict previousConflict=previous?fault.conflict:PeerClockConflict::None;
        if (link.epoch==fault.epoch) link={};
        owner_.beginBlock(link,engine,player,now,previousFault,previousConflict);
        ble_midi::MonitorRequest request{};
        if(xQueueReceive(monitorControl_,&request,0)==pdTRUE) owner_.applyMonitor(request);
        owner_.receiveDepth(uxQueueMessagesWaiting(rx_)+uxQueueMessagesWaiting(ignored_));
        TimedInput input{};unsigned clocks=0;
        for (unsigned i=0;i<rxCapacity && xQueueReceive(rx_,&input,0)==pdTRUE;++i) {
            // At most two F8 can fall within one 256-frame, 22.05 kHz
            // audio block at 240 BPM. A larger backlog is not recoverable
            // sample timing and must not be burst-applied.
            if (owner_.following() && input.input.epoch==owner_.connectionEpoch() &&
                input.input.message.status==0xF8 && ++clocks>2) owner_.reject(engine,player);
            owner_.receive(input,engine,player,wall());
        }
        for (unsigned i=0;i<ignoredCapacity && xQueueReceive(ignored_,&input,0)==pdTRUE;++i)
            owner_.receive(input,engine,player,wall());
        publish();publishRx();
    }
    bool ownerActive() const {return owner_.active();}
    bool ownerLeading() const {return owner_.leading();}
    bool ownerFollowing() const {return owner_.following();}
    void ownerLocal(Terminal& engine,Player& player,Reply reply) {
        if (ownerFollowing()) {
            if (reply==Reply::PresetStarted || reply==Reply::Paused || reply==Reply::Resumed ||
                reply==Reply::Stopped || reply==Reply::SessionReset) {
                owner_.localStop(engine,player);publish();publishRx();
            }
        } else {
            observe(engine.midiClockState(),0,reply==Reply::PresetStarted);
            owner_.collectAfterCommand(engine);publish();
        }
    }
    void collectLocal(Terminal& engine,unsigned frame) {owner_.collectLocal(engine,frame);}
    template<unsigned N> void mixRemote(int16_t (&block)[N]) {owner_.mixRemote(block);}
    void observe(ble_midi::ClockState state,unsigned frame,bool restart) {
        owner_.observe(state,frame,restart);
    }
    void ownerFinish(unsigned frames,bool accepted,Terminal& engine,Player& player) {
        if (!owner_.finishBlock(frames,accepted,engine,player,[&](TimedOutput out) {
            return xQueueSendToBack(tx_,&out,0)==pdTRUE;
        }) && owner_.connectionEpoch()) {
            signalFault(owner_.connectionEpoch(),owner_.faultReason());
            publish();publishRx();
        }
    }

private:
    QueueHandle_t link_{},fault_{},rx_{},ignored_{},tx_{},status_{},rxReport_{},monitorControl_{};
    Owner owner_;
    struct RxSnapshot {uint32_t epoch=0;ble_midi::RxDiagnostics::Stats stats{};};
    SentNotes sentNotes_;
    ble_midi::DuePolicy due_;
    ble_midi::LeaderCollision collision_;
    PeerClockConflict peerConflict_=PeerClockConflict::None;
    struct ReleaseStats {unsigned attempted=0,released=0,failed=0,unresolved=0,stopFailed=0;} releaseStats_;
    uint32_t epoch_=0,serviceNow_=0,closingSince_=0,rejectedPackets_=0,diagnosticDrops_=0;
    ClockRole role_=ClockRole::None;
    uint16_t transmitLanes_=ble_midi::mdmaLaneMask;
    bool faulted_=false,runningSent_=false,audible_=false,transmit_=false,clockSeen_=false;
    bool closing_=false,closingFault_=false,unconfirmed_=false,unconfirmedNotes_=false;
    uint32_t clockArrival_=0,nextMonitorTicket_=0,pendingMonitorTicket_=0;
    bool pendingMonitorValue_=false;
    enum class Close:uint8_t {Done,Pending,Unconfirmed};
    char feedback_[96]{};

    void publish() {
        const auto snapshot=owner_.status();
        xQueueOverwrite(status_,&snapshot);
    }
    void publishRx() {const RxSnapshot snapshot{owner_.receiveEpoch(),owner_.receiveStats()};xQueueOverwrite(rxReport_,&snapshot);}
    void signalFault(uint32_t epoch,RxFault reason,PeerClockConflict conflict=PeerClockConflict::None) {
        if (!epoch) return;
        FaultInfo prior{};xQueuePeek(fault_,&prior,0);
        if (prior.epoch==epoch) return;
        FaultInfo next{epoch,reason,conflict};xQueueOverwrite(fault_,&next);
    }
    void syncMonitor(const OwnerStatus& status) {
        if (pendingMonitorTicket_ && status.epoch==epoch_ && status.monitorAck==pendingMonitorTicket_)
            pendingMonitorTicket_=0;
    }
    const char* monitorCommand(const char* text) {
        if (closing_) return "USB releasing notes";
        if (!epoch_) return "USB off; usb notes on/off";
        OwnerStatus status{};xQueuePeek(status_,&status,0);syncMonitor(status);
        const bool known=status.epoch==epoch_;
        if (!std::strcmp(text,"usb monitor")) {
            if (pendingMonitorTicket_) return pendingMonitorValue_?"Monitor ON pending":"Monitor OFF pending";
            if (!known) return "Monitor awaiting owner";
            std::snprintf(feedback_,sizeof feedback_,"Monitor %s K%u V%u",status.monitor?"ON":"OFF",status.keys,status.voices);
            return feedback_;
        }
        if (pendingMonitorTicket_) return "Monitor pending; query status";
        const bool enabled=!std::strcmp(text,"usb monitor on");
        uint32_t ticket=nextMonitorTicket_+1;if (!ticket) ++ticket;
        const ble_midi::MonitorRequest request{epoch_,ticket,enabled};
        if (xQueueSendToBack(monitorControl_,&request,0)!=pdTRUE) return "Monitor queue busy";
        nextMonitorTicket_=pendingMonitorTicket_=ticket;pendingMonitorValue_=enabled;
        return enabled?"Monitor ON queued":"Monitor OFF queued";
    }
    static const char* conflictName(PeerClockConflict reason) {
        switch(reason) {
            case PeerClockConflict::Start:return "FA";
            case PeerClockConflict::Continue:return "FB";
            case PeerClockConflict::Clocks:return "F8";
            default:return "none";
        }
    }
    const char* rxDiagnostic(const char* suffix) {
        RxSnapshot snapshot{};xQueuePeek(rxReport_,&snapshot,0);
        if (epoch_ && snapshot.epoch!=epoch_) snapshot={};
        const auto& d=snapshot.stats;
        if(!*suffix) std::snprintf(feedback_,sizeof feedback_,"P%lu M%lu Q%u/%u A%u/%u",(unsigned long)d.packets,(unsigned long)d.messages,
            unsigned(d.depth.last),unsigned(d.depth.max),unsigned(d.age.last),unsigned(d.age.max));
        else if(!std::strcmp(suffix," clock")) std::snprintf(feedback_,sizeof feedback_,"F8%lu A%lu I%lu FA%lu FB%lu FC%lu",
            (unsigned long)d.clocks,(unsigned long)d.accepted,(unsigned long)d.ignored,(unsigned long)d.starts,(unsigned long)d.continues,(unsigned long)d.stops);
        else if(!std::strcmp(suffix," jitter")) std::snprintf(feedback_,sizeof feedback_,"USB no wire A%u-%u N%lu",
            unsigned(d.arrival.min),unsigned(d.arrival.max),(unsigned long)d.arrival.count);
        else if(!std::strcmp(suffix," notes")) std::snprintf(feedback_,sizeof feedback_,"On%lu Off%lu CC%lu Drop%lu",
            (unsigned long)d.noteOn,(unsigned long)d.noteOff,(unsigned long)d.cc123,(unsigned long)d.drops);
        else if(!std::strcmp(suffix," fault")) std::snprintf(feedback_,sizeof feedback_,"Reject%lu Ov%lu Old%lu GapA%lu F%lu Dx%lu",
            (unsigned long)rejectedPackets_,(unsigned long)d.overflow,(unsigned long)d.stale,(unsigned long)d.arrivalGaps,(unsigned long)d.otherFaults,(unsigned long)diagnosticDrops_);
        else if(!std::strcmp(suffix," conflict")) std::snprintf(feedback_,sizeof feedback_,"USB peer %s; owner C%lu",
            conflictName(peerConflict_!=PeerClockConflict::None?peerConflict_:d.lastConflict),(unsigned long)d.conflicts);
        else if(!std::strcmp(suffix," monitor")) std::snprintf(feedback_,sizeof feedback_,"M%lu V%lu",
            (unsigned long)d.monitorChanges,(unsigned long)d.monitorMutedVoices);
        else if(!std::strcmp(suffix," state")) std::snprintf(feedback_,sizeof feedback_,"Tout%lu Loss%lu Loc%lu P%lu K%lu V%lu",
            (unsigned long)d.timeouts,(unsigned long)d.losses,(unsigned long)d.localStops,(unsigned long)d.panics,(unsigned long)d.clearedKeys,(unsigned long)d.clearedVoices);
        else return "usb diag rx clock/jitter/notes";
        return feedback_;
    }
    Close off(bool faulted,RxFault reason=RxFault::Other,PeerClockConflict conflict=PeerClockConflict::None) {
        if (closing_) return Close::Pending;
        if (!epoch_) return unconfirmed_?Close::Unconfirmed:Close::Done; // retain previous fault status
        // Disable the producer and RX owner first. USB stays armed solely for
        // targeted cleanup of already accepted notes; no queued music escapes.
        closingFault_=faulted;closing_=true;closingSince_=serviceNow_;pendingMonitorTicket_=0;
        signalFault(epoch_,faulted?reason:RxFault::Loss,conflict);
        Link idle{};xQueueOverwrite(link_,&idle);
        return cleanup();
    }
    Close cleanup() {
        if (!closing_) return Close::Done;
        if (sentNotes_.count() && (!device().armed() || serviceNow_-closingSince_>=releaseDeadline))
            return finishClose(false);
        Message release{};
        for (unsigned i=0;i<sendBudget && sentNotes_.nextRelease(release);++i) {
            ++releaseStats_.attempted;
            if (!device().sendLocal(epoch_,release)) {
                ++releaseStats_.failed;
                if (!device().armed()) return finishClose(false);
                return Close::Pending; // possible FIFO backpressure, retry until bounded deadline
            }
            sentNotes_.committed(release);++releaseStats_.released;
        }
        return sentNotes_.count()?Close::Pending:finishClose(true);
    }
    Close finishClose(bool notesReleased) {
        // Attempt a single Stop only after an accepted Start/Continue.
        bool stopped=!runningSent_;
        if (runningSent_ && device().armed()) stopped=device().sendLocal(epoch_,{0xFC,0,0});
        releaseStats_.unresolved=sentNotes_.count();
        releaseStats_.stopFailed=stopped?0:1;
        unconfirmedNotes_=!notesReleased;unconfirmed_=!notesReleased || !stopped;
        device().disarm();sentNotes_.clear();
        epoch_=0;role_=ClockRole::None;faulted_=closingFault_ || unconfirmed_;runningSent_=false;
        closing_=false;
        return unconfirmed_?Close::Unconfirmed:Close::Done;
    }
};
}
#endif
