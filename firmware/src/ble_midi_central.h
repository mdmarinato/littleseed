#pragma once
#ifdef SEED_BLE_MIDI_PROBE
#include "ble_midi.h"
#include "library.h"
#include <BLEDevice.h>
#include <BLERemoteDescriptor.h>
#include <freertos/queue.h>
#include <cstdio>
#include <cstring>

namespace seed {
// Arduino UI owns connection/discovery/write. BT callbacks copy bounded
// packets to a queue; audio owner alone owns source-local MIDI state.
class BleMidiCentral {
    using ClockState=ble_midi::ClockState;
    using ClockEvent=ble_midi::ClockEvent;
    using RxFault=ble_midi::RxFault;
    struct Fault {uint32_t epoch=0;RxFault reason=RxFault::None;};
    struct Link {uint32_t epoch=0;bool follower=false,audible=false,transmit=false;uint16_t transmitLanes=ble_midi::mdmaLaneMask;};
    struct Rx {uint32_t epoch=0,arrived=0;uint8_t size=0,bytes[64]{};};
    struct Tx {uint32_t epoch=0;ClockEvent event{};};
    struct Status {uint32_t epoch=0;unsigned keys=0,voices=0,dropped=0,bpm=0;uint8_t phase=0;bool txArmed=false,monitor=false;uint32_t monitorAck=0;};
    class Callbacks:public BLEClientCallbacks {
        void onConnect(BLEClient*) override {}
        void onDisconnect(BLEClient*) override {if(instance_) instance_->callbackLost();}
    };
public:
    bool begin() {
        instance_=this;
        link_=xQueueCreate(1,sizeof(Link));fault_=xQueueCreate(1,sizeof(Fault));
        rx_=xQueueCreate(8,sizeof(Rx));tx_=xQueueCreate(96,sizeof(Tx));status_=xQueueCreate(1,sizeof(Status));
        rxReport_=xQueueCreate(1,sizeof(ble_midi::RxDiagnostics::Stats));
        monitorControl_=xQueueCreate(1,sizeof(ble_midi::MonitorRequest));
        if(!available()) return false;
        Link zero{};xQueueOverwrite(link_,&zero);Fault noFault{};xQueueOverwrite(fault_,&noFault);
        Status idle{};xQueueOverwrite(status_,&idle);publishRx();
        return true;
    }
    bool available() const {return link_ && fault_ && rx_ && tx_ && status_ && rxReport_ && monitorControl_;}
    const char* command(const char* text) {
        if(std::strncmp(text,"ble ",4)) return nullptr;
        if(!std::strcmp(text,"ble help")) return "ble help pair/role/notes/diag/rx";
        if(!std::strcmp(text,"ble help pair")) return "ble scan / peer N / connect NAME";
        if(!std::strcmp(text,"ble help role")) return "ble leader / follower / status";
        if(!std::strcmp(text,"ble help notes")) return "ble notes on/off; monitor on/off";
        if(!std::strcmp(text,"ble help monitor")) return "ble monitor / monitor on/off";
        if(!std::strcmp(text,"ble help tx")) return "ble tx notes on/off; tx lanes N";
        if(!std::strcmp(text,"ble help lanes")) return "1 drums 2 bass 4 lead 5 pad";
        if(!std::strcmp(text,"ble help diag")) return "ble diag / diag rx / disconnect";
        if(!std::strcmp(text,"ble help rx")) return "ble diag rx clock/jitter/notes";
        if(!std::strcmp(text,"ble help faults")) return "ble diag rx fault/state/conflict";
        if(!available()) return "BLE unavailable";
        if(!std::strcmp(text,"ble peer")) {
            if(epoch_) {std::snprintf(feedback_,sizeof feedback_,"Connected %s",connectedName_);return feedback_;}
            std::snprintf(feedback_,sizeof feedback_,"%u cached names; ble peer N",peers_.count());return feedback_;
        }
        if(!std::strncmp(text,"ble peer ",9)) {
            const char* number=text+9;
            if(number[0]<'1' || number[0]>'8' || number[1]) return "ble peer 1..8";
            return showPeer(unsigned(number[0]-'0'));
        }
        if(!std::strcmp(text,"ble monitor") || !std::strcmp(text,"ble monitor on") || !std::strcmp(text,"ble monitor off"))
            return monitorCommand(text);
        if(!std::strcmp(text,"ble tx lanes")) {
            char lanes[5]{};ble_midi::formatMdmaLanes(transmitLanes_,lanes);
            std::snprintf(feedback_,sizeof feedback_,"TX lanes %s; ble help lanes",lanes);return feedback_;
        }
        if(!std::strcmp(text,"ble status")) {
            char lanes[5]{};ble_midi::formatMdmaLanes(transmitLanes_,lanes);
            if(!epoch_) {
                if(conflictNotice_) return "BLE conflict; choose one leader";
                std::snprintf(feedback_,sizeof feedback_,"BLE off %s RX%s TX%s L%s",roleFollower_?"follow":"lead",audible_?"on":"off",transmit_?"on":"off",lanes);return feedback_;
            }
            Status status{};xQueuePeek(status_,&status,0);
            if(status.epoch!=epoch_) status={};
            const char phases[]="IARPC";
            const char phase=status.phase<sizeof phases-1?phases[status.phase]:'?';
            const char monitor=status.epoch!=epoch_?'?':status.monitor?'+':'-';
            if(roleFollower_) {char bpm[4];ble_midi::formatFollowerBpm(status.bpm,bpm);
                std::snprintf(feedback_,sizeof feedback_,"Follow%c M%c K%u V%u D%u %s BPM",phase,monitor,status.keys,status.voices,status.dropped,bpm);}
            else std::snprintf(feedback_,sizeof feedback_,"Lead TX%s L%s M%c K%u V%u D%u",status.txArmed?"on":transmit_?"wait":"off",lanes,monitor,status.keys,status.voices,status.dropped);
            return feedback_;
        }
        if(!std::strcmp(text,"ble diag")) {
            const auto& d=due_.stats;
            std::snprintf(feedback_,sizeof feedback_,"Q%u/%u L%u/%u G%lu P%lu E%lu",d.depth,d.depthMax,d.late,d.lateMax,
                          (unsigned long)d.groups,(unsigned long)d.packets,(unsigned long)d.events);
            return feedback_;
        }
        if(!std::strcmp(text,"ble diag fault")) {
            const auto& d=due_.stats;
            std::snprintf(feedback_,sizeof feedback_,"W%lu S%lu B%lu R%lu T%lu F%lu",(unsigned long)d.waits,(unsigned long)d.stale,
                          (unsigned long)d.bunched,(unsigned long)d.reversed,(unsigned long)d.writeFaults,(unsigned long)d.linkFaults);
            return feedback_;
        }
        if(!std::strncmp(text,"ble diag rx",11) && (!text[11] || text[11]==' ')) return rxDiagnostic(text+11);
        if(!std::strcmp(text,"ble disconnect")) {disconnect();return "BLE disconnected";}
        if(epoch_) return "BLE: disconnect first";
        if(!std::strcmp(text,"ble leader")) {roleFollower_=false;conflictNotice_=false;return "BLE leader selected";}
        if(!std::strcmp(text,"ble follower")) {roleFollower_=true;transmit_=false;conflictNotice_=false;return "BLE follower selected";}
        if(!std::strcmp(text,"ble notes on")) {audible_=true;return "BLE notes monitor on";}
        if(!std::strcmp(text,"ble notes off")) {audible_=false;return "BLE notes monitor off";}
        if(!std::strcmp(text,"ble tx notes on")) {if(roleFollower_) return "TX notes require leader";transmit_=true;return "BLE local notes TX on";}
        if(!std::strcmp(text,"ble tx notes off")) {transmit_=false;return "BLE local notes TX off";}
        if(!std::strncmp(text,"ble tx lanes ",13)) {
            if(roleFollower_) return "TX lanes require leader";
            uint16_t lanes=0;
            if(!ble_midi::parseMdmaLanes(text+13,lanes)) return "TX lanes: unique digits 1245";
            transmitLanes_=lanes;
            char labels[5]{};ble_midi::formatMdmaLanes(lanes,labels);
            std::snprintf(feedback_,sizeof feedback_,"TX lanes %s selected",labels);return feedback_;
        }
        if(!std::strcmp(text,"ble scan")) return scan(nullptr);
        if(!std::strncmp(text,"ble connect ",12) && ble_midi::PeerRoster::validName(text+12)) return scan(text+12);
        return "ble scan / connect / status";
    }
    void service() {
        if(!available()) return;
        if(!epoch_) {Tx stale{};for(unsigned i=0;i<96 && xQueueReceive(tx_,&stale,0)==pdTRUE;++i) {}return;}
        if(pollFault()) return;
        if(!client_ || !client_->isConnected() || !characteristic_) {due_.linkFault();disconnect();return;}
        // A single poll time for backlog detection. Never send future
        // events early; one simultaneous realtime group may span ATT
        // packets. Nearby note-only groups remain due-only and bounded.
        due_.begin(millis(),uxQueueMessagesWaiting(tx_));
        Tx event{};
        for(unsigned count=0;count<32 && xQueuePeek(tx_,&event,0)==pdTRUE;) {
            if(event.epoch!=epoch_ || roleFollower_) {xQueueReceive(tx_,&event,0);++count;continue;}
            const auto decision=due_.check(event.event.milliseconds,event.event.status,millis());
            if(decision==ble_midi::DuePolicy::Decision::Wait) return;
            if(decision==ble_midi::DuePolicy::Decision::Fault) {disconnect();return;}
            if(xQueueReceive(tx_,&event,0)!=pdTRUE) {due_.linkFault();disconnect();return;}
            ++count;unsigned events=1;
            bool hasStart=event.event.status==ble_midi::start,hasClock=event.event.status==ble_midi::clock,
                 realtime=hasStart || hasClock || event.event.status==ble_midi::resume || event.event.status==ble_midi::stop;
            ble_midi::Packet packet{};
            if(!packet.append(message(event.event))) {due_.writeFault();disconnect();return;}
            Tx next{};
            while(count<32 && xQueuePeek(tx_,&next,0)==pdTRUE && next.epoch==epoch_ &&
                  next.event.milliseconds==event.event.milliseconds) {
                if(!packet.append(message(next.event))) break;
                const auto nextDecision=due_.check(next.event.milliseconds,next.event.status,millis(),hasStart);
                if(nextDecision!=ble_midi::DuePolicy::Decision::Send) {disconnect();return;}
                if(xQueueReceive(tx_,&next,0)!=pdTRUE) {due_.linkFault();disconnect();return;}
                if(next.event.status==ble_midi::start) {hasStart=true;hasClock=false;}
                else if(next.event.status==ble_midi::clock) hasClock=true;
                realtime|=hasStart || hasClock || next.event.status==ble_midi::resume || next.event.status==ble_midi::stop;
                ++count;++events;
            }
            // Recheck the owner fault before each pending radio write.
            // An already in-flight library call cannot be cancelled.
            if(pollFault()) return;
            if(!characteristic_->writeValue(packet.bytes,packet.size,false)) {due_.writeFault();disconnect();return;}
            if(!due_.sent(event.event.milliseconds,events,realtime,hasClock,hasStart,millis())) {disconnect();return;}
        }
    }
    // Owner boundary only. Link role cannot change within one epoch.
    void ownerBegin(Terminal& engine,Player& player,uint32_t ms) {
        Link current{};Fault bad{};xQueuePeek(link_,&current,0);xQueuePeek(fault_,&bad,0);
        const uint32_t next=bad.epoch==current.epoch?0:current.epoch;
        bool changed=next!=ownerEpoch_;
        if(changed) {
            if(ownerEpoch_) {
                rxStats_.lost(bad.epoch==ownerEpoch_?bad.reason:RxFault::Loss);
                rxStats_.panic(notes_.keys(),notes_.voices());publishRx();
            }
            if(next) rxStats_.reset();
            collision_.reset();
            if(ownerFollower_) {follower_.disconnect(engine);player.clear();}
            engine.midiLocalNotesSet(false);
            ownerEpoch_=next;ownerFollower_=next && current.follower;
            monitorOwner_.bind(next);
            timeline_.reset(ms);
            ownerAudible_=next && current.audible;
            ownerTransmit_=next && !current.follower && current.transmit;
            ownerTransmitLanes_=current.transmitLanes;
            const auto state=engine.midiClockState();
            ownerTxArmed_=ownerTransmit_ && !state.active && !state.paused;
            localFault_=false;
            if(!engine.midiLocalNotesSet(ownerTxArmed_,ownerTransmitLanes_)) {ownerFail(engine);return;}
            notes_.reset(ownerAudible_);
            leader_.setLink(ownerFollower_?0:next,engine.midiClockState());
            if(ownerFollower_) {follower_.connect(engine);player.clear();}
        }
        // One explicit pending UI request, scoped to this link. A stale
        // request after disconnect/reconnect cannot unmute a new source.
        ble_midi::MonitorRequest request{};
        if(xQueueReceive(monitorControl_,&request,0)==pdTRUE) {
            const bool before=notes_.audible();const unsigned voices=notes_.voices();
            if(monitorOwner_.apply(request,notes_)) {
                ownerAudible_=notes_.audible();
                if(before!=ownerAudible_) rxStats_.monitorChange(voices-notes_.voices());
                changed=true;
            }
        }
        stagedCount_=0;
        if(ownerActive() && !timeline_.aligned(ms)) {ownerFail(engine);return;}
        if(ownerFollower_ && follower_.timeout(ms,engine)) {
            rxStats_.timeout();rxStats_.panic(notes_.keys(),notes_.voices());notes_.reset(ownerAudible_);changed=true;
        }
        if(ownerEpoch_) {
            const unsigned depth=uxQueueMessagesWaiting(rx_);
            changed|=depth!=rxStats_.stats.depth.last;rxStats_.depth(depth);
        }
        Rx packet{};
        for(unsigned count=0;count<8 && xQueueReceive(rx_,&packet,0)==pdTRUE;++count) {
            if(!ownerEpoch_ || packet.epoch!=ownerEpoch_) continue;
            const auto age=int32_t(uint32_t(millis())-packet.arrived);
            rxStats_.packet(packet.size,age>0?unsigned(age):0);
            ble_midi::Batch batch{};
            if(age>100) {ownerFail(engine,RxFault::Stale);break;}
            if(!ble_midi::decode(packet.bytes,packet.size,batch)) {ownerFail(engine,RxFault::Malformed);break;}
            for(unsigned i=0;i<batch.count;++i) {
                const auto message=batch.events[i];
                const unsigned previousDropped=notes_.dropped();
                notes_.apply(message,22050);
                const auto prior=follower_.state();
                using S=ble_midi::Follower::State;
                const bool accepted=ownerFollower_ && (prior==S::Armed || prior==S::Running || prior==S::Resume);
                if(ownerFollower_) follower_.receive(message,packet.arrived,engine);
                rxStats_.message(message,packet.arrived,accepted,notes_.dropped()-previousDropped);
                if(!ownerFollower_) {
                    const auto conflict=collision_.observe(message,packet.arrived);
                    if(conflict!=ble_midi::PeerClockConflict::None) {
                        rxStats_.conflict(conflict);
                        ownerFail(engine,RxFault::Conflict);break;
                    }
                }
            }
            if(!ownerEpoch_) break;
            changed=true;
        }
        if(changed) publishRx();
        if(changed || notes_.voices()!=publishedVoiceCount_) publishStatus();
        const uint32_t due=ownerTimestamp(0);
        observe(engine.midiClockState(),due,false);
        collectLocal(engine,due);
    }
    bool ownerActive() const {return ownerEpoch_!=0 && !ownerFollower_;}
    bool ownerFollowing() const {return ownerFollower_;}
    uint32_t ownerTimestamp(unsigned frame) const {return timeline_.stamp(frame,22050);}
    void ownerAdvance(unsigned frames) {if(ownerActive()) timeline_.advance(frames,22050);}
    void ownerLocal(Terminal& engine,Player& player,Reply reply,uint32_t ms) {
        if(ownerFollower_) {
            if(reply==Reply::PresetStarted || reply==Reply::Paused || reply==Reply::Resumed ||
               reply==Reply::Stopped || reply==Reply::SessionReset) {
                follower_.localStop(engine);player.clear();
                rxStats_.localStop();rxStats_.panic(notes_.keys(),notes_.voices());notes_.reset(ownerAudible_);
                publishRx();publishStatus();
            }
        } else {
            const auto state=engine.midiClockState();
            const auto due=ownerActive()?ownerTimestamp(0):ms;
            observe(state,due,reply==Reply::PresetStarted);
            engine.midiLocalNotesReconcile();collectLocal(engine,due);
            if(ownerTransmit_ && !ownerTxArmed_ && !state.active && !state.paused) {
                ownerTxArmed_=true;
                if(!engine.midiLocalNotesSet(true,ownerTransmitLanes_)) {ownerFail(engine);return;}
                publishStatus();
            }
        }
    }
    // Owner RAM-only stage. Can be called inside sample observation; no
    // queue or radio call here. Fault is handled after the block.
    void collectLocal(Terminal& engine,uint32_t ms) {
        if(!ownerTxArmed_ || localFault_) return;
        localFault_=!engine.midiLocalNotesDrain([&](ble_midi::Message m) {
            if(stagedCount_==sizeof(staged_)/sizeof(staged_[0])) return false;
            staged_[stagedCount_++]={ms,m.status,m.a,m.b};return true;
        });
    }
    template<unsigned N> void mixRemote(int16_t (&block)[N]) {notes_.mix(block,22050);}
    void observe(ClockState state,uint32_t ms,bool restart) {
        if(!ownerEpoch_ || ownerFollower_) return;
        leader_.observe(state,ms,restart,[&](ClockEvent event) {
            if(stagedCount_==sizeof(staged_)/sizeof(staged_[0])) return false;
            staged_[stagedCount_++]=event;return true;
        });
    }
    // After rendering, nonblocking queue send only. On any loss, stop
    // producing the whole epoch and signal the UI out-of-band to disconnect.
    void ownerFlush(Terminal& engine) {
        if(!ownerEpoch_ || ownerFollower_) return;
        if(leader_.fault() || localFault_) {ownerFail(engine);return;}
        for(unsigned i=0;i<stagedCount_;++i) {
            const Tx event{ownerEpoch_,staged_[i]};
            if(xQueueSendToBack(tx_,&event,0)!=pdTRUE) {ownerFail(engine);return;}
        }
        stagedCount_=0;
    }
private:
    bool neverInitialized_=true,roleFollower_=false,audible_=false,transmit_=false,conflictNotice_=false;
    bool ownerFollower_=false,ownerAudible_=false,ownerTransmit_=false,ownerTxArmed_=false,localFault_=false;
    uint16_t transmitLanes_=ble_midi::mdmaLaneMask,ownerTransmitLanes_=ble_midi::mdmaLaneMask;
    QueueHandle_t link_{},fault_{},rx_{},tx_{},status_{},rxReport_{},monitorControl_{};
    BLEClient* client_=nullptr;
    BLERemoteCharacteristic* characteristic_=nullptr;
    Callbacks callbacks_;
    uint32_t epoch_=0,nextEpoch_=0,ownerEpoch_=0,nextMonitorTicket_=0,pendingMonitorTicket_=0;
    bool pendingMonitorValue_=false;
    ble_midi::RemoteNotes notes_;
    ble_midi::MonitorOwner monitorOwner_;
    ble_midi::Leader leader_;
    ble_midi::Follower follower_;
    ble_midi::RenderTimeline timeline_;
    ble_midi::DuePolicy due_;
    ble_midi::RxDiagnostics rxStats_;
    ble_midi::LeaderCollision collision_;
    ble_midi::PeerRoster peers_;
    char connectedName_[ble_midi::PeerRoster::nameLength+1]{};
    ClockEvent staged_[96]{};
    unsigned stagedCount_=0,publishedVoiceCount_=0;
    char feedback_[64]{};
    inline static BleMidiCentral* instance_=nullptr;
    const char* monitorCommand(const char* text) {
        if(!epoch_) return "BLE off; ble notes on/off";
        Status status{};xQueuePeek(status_,&status,0);
        const bool known=status.epoch==epoch_;
        if(pendingMonitorTicket_ && known && status.monitorAck==pendingMonitorTicket_) pendingMonitorTicket_=0;
        if(!std::strcmp(text,"ble monitor")) {
            if(pendingMonitorTicket_) return pendingMonitorValue_?"Monitor ON pending":"Monitor OFF pending";
            if(!known) return "Monitor awaiting owner";
            std::snprintf(feedback_,sizeof feedback_,"Monitor %s K%u V%u",status.monitor?"ON":"OFF",status.keys,status.voices);
            return feedback_;
        }
        if(pendingMonitorTicket_) return "Monitor pending; query status";
        const bool enable=!std::strcmp(text,"ble monitor on");
        uint32_t ticket=nextMonitorTicket_+1;if(!ticket) ++ticket;
        const ble_midi::MonitorRequest request{epoch_,ticket,enable};
        if(xQueueSendToBack(monitorControl_,&request,0)!=pdTRUE) return "Monitor queue busy";
        nextMonitorTicket_=pendingMonitorTicket_=ticket;pendingMonitorValue_=enable;
        return enable?"Monitor ON queued":"Monitor OFF queued";
    }
    const char* showPeer(unsigned index) {
        const auto* peer=peers_.peer(index);
        if(!peer) return "No cached peer; ble scan";
        char signal[16]{};
        if(peer->rssi==ble_midi::PeerRoster::unknownRssi) std::snprintf(signal,sizeof signal,"RSSI ?");
        else std::snprintf(signal,sizeof signal,"%d dBm",int(peer->rssi));
        if(peer->candidates>1) std::snprintf(feedback_,sizeof feedback_,"%u %s %s DUPx%u",index,peer->name,signal,unsigned(peer->candidates));
        else std::snprintf(feedback_,sizeof feedback_,"%u %s %s cached",index,peer->name,signal);
        return feedback_;
    }
    static void notify(BLERemoteCharacteristic*,uint8_t* data,size_t size,bool notification) {
        if(!instance_ || !notification) return;
        auto& self=*instance_;
        Link current{};xQueuePeek(self.link_,&current,0);
        if(!current.epoch) return;
        if(!data || size<3 || size>64) {self.signalFault(current.epoch,RxFault::Malformed);return;}
        Rx packet{};packet.epoch=current.epoch;packet.arrived=millis();packet.size=uint8_t(size);std::memcpy(packet.bytes,data,size);
        if(xQueueSendToBack(self.rx_,&packet,0)!=pdTRUE) self.signalFault(current.epoch,RxFault::Overflow);
    }
    void callbackLost() {
        Link current{};xQueuePeek(link_,&current,0);
        signalFault(current.epoch,RxFault::Loss);
    }
    // Best effort first observed fault reason for this epoch. Multiple
    // callback/owner failures may race; report only the observed cause,
    // not a count of every callback, and always fail closed.
    void signalFault(uint32_t epoch,RxFault reason) {
        if(!epoch) return;
        Fault prior{};xQueuePeek(fault_,&prior,0);
        if(prior.epoch==epoch) return;
        Fault failed{epoch,reason};xQueueOverwrite(fault_,&failed);
    }
    bool pollFault() {
        Fault bad{};xQueuePeek(fault_,&bad,0);
        if(bad.epoch!=epoch_) return false;
        if(bad.reason==RxFault::Conflict) conflictNotice_=true;
        due_.linkFault();disconnect();return true;
    }
    void ownerFail(Terminal& engine,RxFault reason=RxFault::Other) {
        signalFault(ownerEpoch_,reason);
        rxStats_.lost(reason);rxStats_.panic(notes_.keys(),notes_.voices());publishRx();
        if(ownerFollower_) follower_.disconnect(engine);
        engine.midiLocalNotesSet(false);
        collision_.reset();
        notes_.reset(false);ownerFollower_=ownerAudible_=ownerTransmit_=ownerTxArmed_=localFault_=false;
        monitorOwner_.bind(0);ownerEpoch_=0;leader_.setLink(0,{});stagedCount_=0;publishStatus();
    }
    void publishRx() {xQueueOverwrite(rxReport_,&rxStats_.stats);}
    const char* rxDiagnostic(const char* suffix) {
        ble_midi::RxDiagnostics::Stats d{};xQueuePeek(rxReport_,&d,0);
        if(!*suffix) std::snprintf(feedback_,sizeof feedback_,"P%lu M%lu Q%u/%u A%u/%u",(unsigned long)d.packets,(unsigned long)d.messages,
            unsigned(d.depth.last),unsigned(d.depth.max),unsigned(d.age.last),unsigned(d.age.max));
        else if(!std::strcmp(suffix," clock")) std::snprintf(feedback_,sizeof feedback_,"F8%lu A%lu I%lu FA%lu FB%lu FC%lu",
            (unsigned long)d.clocks,(unsigned long)d.accepted,(unsigned long)d.ignored,(unsigned long)d.starts,(unsigned long)d.continues,(unsigned long)d.stops);
        else if(!std::strcmp(suffix," jitter")) std::snprintf(feedback_,sizeof feedback_,"W%u-%u A%u-%u D%u N%lu",
            unsigned(d.wire.min),unsigned(d.wire.max),unsigned(d.arrival.min),unsigned(d.arrival.max),unsigned(d.deviation.max),(unsigned long)d.deviation.count);
        else if(!std::strcmp(suffix," notes")) std::snprintf(feedback_,sizeof feedback_,"On%lu Off%lu CC%lu Drop%lu",
            (unsigned long)d.noteOn,(unsigned long)d.noteOff,(unsigned long)d.cc123,(unsigned long)d.drops);
        else if(!std::strcmp(suffix," fault")) std::snprintf(feedback_,sizeof feedback_,"Bad%lu Ov%lu Old%lu Gap%lu/%lu F%lu",
            (unsigned long)d.malformed,(unsigned long)d.overflow,(unsigned long)d.stale,(unsigned long)d.wireGaps,(unsigned long)d.arrivalGaps,(unsigned long)d.otherFaults);
        else if(!std::strcmp(suffix," state")) std::snprintf(feedback_,sizeof feedback_,"Tout%lu Loss%lu Loc%lu P%lu K%lu V%lu",
            (unsigned long)d.timeouts,(unsigned long)d.losses,(unsigned long)d.localStops,(unsigned long)d.panics,(unsigned long)d.clearedKeys,(unsigned long)d.clearedVoices);
        else if(!std::strcmp(suffix," monitor")) std::snprintf(feedback_,sizeof feedback_,"Monitor changes%lu clearedV%lu",
            (unsigned long)d.monitorChanges,(unsigned long)d.monitorMutedVoices);
        else if(!std::strcmp(suffix," conflict")) {
            using C=ble_midi::PeerClockConflict;
            const char* reason=d.lastConflict==C::Start?"FA":d.lastConflict==C::Continue?"FB":d.lastConflict==C::Clocks?"F8 train":"none";
            std::snprintf(feedback_,sizeof feedback_,"Peer conflict %lu last %s",(unsigned long)d.conflicts,reason);
        }
        else return "ble diag rx clock/jitter/notes";
        return feedback_;
    }
    void publishStatus() {
        const Status snapshot{ownerEpoch_,notes_.keys(),notes_.voices(),notes_.dropped(),ownerFollower_?follower_.estimatedBpm():0,
                              uint8_t(follower_.state()),ownerTxArmed_,notes_.audible(),monitorOwner_.ack()};
        publishedVoiceCount_=snapshot.voices;xQueueOverwrite(status_,&snapshot);
    }
    static ble_midi::Message message(ClockEvent event) {
        return {uint16_t(event.milliseconds&8191),event.status,event.a,event.b};
    }
    bool send(ClockEvent event) {
        uint8_t packet[5]{};const unsigned size=ble_midi::encode(message(event),packet);
        return size && characteristic_ && characteristic_->writeValue(packet,size,false);
    }
    void disconnect() {
        Link zero{};xQueueOverwrite(link_,&zero);
        if(epoch_ && !roleFollower_ && client_ && client_->isConnected() && characteristic_) {
            const uint32_t now=millis();
            constexpr uint8_t channels[]={0,1,3,4};
            if(transmit_) for(uint8_t channel:channels) if(transmitLanes_&(1u<<channel)) send({now,uint8_t(0xb0|channel),123,0});
            send({now,ble_midi::stop,0,0});
        }
        epoch_=0;characteristic_=nullptr;connectedName_[0]=0;pendingMonitorTicket_=0;
        if(client_ && client_->isConnected()) client_->disconnect();
        // Client retained for sequential explicit reconnect, never auto reconnect.
    }
    const char* scan(const char* exact) {
        peers_.clear();
        if(neverInitialized_) {
            if(!BLEDevice::init("LittleSeed")) return "BLE init failed";
            neverInitialized_=false;
        }
        auto* scanner=BLEDevice::getScan();
        scanner->setActiveScan(true);
        auto* results=scanner->start(3,false);
        if(!results) return "BLE scan failed";
        // Keep only the owning address and its type before clearing scan results.
        // Copying a whole advertisement duplicates its payload and vectors.
        BLEAddress selected;
        const BLEUUID serviceUuid(ble_midi::serviceUuid);
        ble_midi::PeerRoster::Exact match(exact);
        for(unsigned i=0;i<results->getCount();++i) {
            auto peer=results->getDevice(i);const auto name=peer.getName();
            if(!ble_midi::PeerRoster::validName(name.c_str()) || !peer.isAdvertisingService(serviceUuid)) continue;
            peers_.add(name.c_str(),peer.getRSSI(),peer.haveRSSI());
            if(match.consider(name.c_str())) selected=peer.getAddress();
        }
        peers_.sort();
        scanner->clearResults();
        if(!exact) {
            if(!peers_.count()) return "No MDMA MIDI peer";
            if(peers_.count()==1) return showPeer(1);
            std::snprintf(feedback_,sizeof feedback_,"%u MDMA; peer 1..%u%s",peers_.total(),peers_.count(),peers_.truncated()?" (more)":"");
            return feedback_;
        }
        if(!match.unique()) return match.matches()?"Duplicate MDMA name; refused":"MDMA name not found";
        if(!client_) {client_=BLEDevice::createClient();if(!client_) return "BLE client failed";client_->setClientCallbacks(&callbacks_);}
        if(!client_->connect(selected,selected.getType(),3000)) return "BLE connect failed";
        auto* service=client_->getService(serviceUuid);
        characteristic_=service?service->getCharacteristic(ble_midi::characteristicUuid):nullptr;
        if(!characteristic_ || !characteristic_->canNotify() || !characteristic_->canWriteNoResponse()) {disconnect();return "BLE MIDI incompatible";}
        auto* ccc=characteristic_->getDescriptor(BLEUUID(uint16_t(0x2902)));
        if(!ccc) {disconnect();return "BLE MIDI CCC missing";}
        characteristic_->registerForNotify(notify,true,false);
        uint8_t enabled[2]{1,0};
        if(!ccc->writeValue(enabled,2,true) || !client_->isConnected()) {disconnect();return "BLE subscribe failed";}
        if(++nextEpoch_==0) ++nextEpoch_;
        std::memcpy(connectedName_,exact,ble_midi::PeerRoster::nameLength+1);
        epoch_=nextEpoch_;due_.reset();conflictNotice_=false;pendingMonitorTicket_=0;Link current{epoch_,roleFollower_,audible_,transmit_,transmitLanes_};xQueueOverwrite(link_,&current);
        return roleFollower_?"BLE follower: wait Start":"BLE leader: stop/play";
    }
};
} // namespace seed
#endif
