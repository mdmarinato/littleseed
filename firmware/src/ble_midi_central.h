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
    struct Link {uint32_t epoch=0;bool follower=false,audible=false,transmit=false;};
    struct Rx {uint32_t epoch=0,arrived=0;uint8_t size=0,bytes[64]{};};
    struct Tx {uint32_t epoch=0;ClockEvent event{};};
    struct Status {uint32_t epoch=0;unsigned keys=0,voices=0,dropped=0,bpm=0;uint8_t phase=0;bool txArmed=false;};
    class Callbacks:public BLEClientCallbacks {
        void onConnect(BLEClient*) override {}
        void onDisconnect(BLEClient*) override {if(instance_) instance_->callbackLost();}
    };
public:
    bool begin() {
        instance_=this;
        link_=xQueueCreate(1,sizeof(Link));fault_=xQueueCreate(1,sizeof(Link));
        rx_=xQueueCreate(8,sizeof(Rx));tx_=xQueueCreate(96,sizeof(Tx));status_=xQueueCreate(1,sizeof(Status));
        if(!available()) return false;
        Link zero{};xQueueOverwrite(link_,&zero);xQueueOverwrite(fault_,&zero);
        Status idle{};xQueueOverwrite(status_,&idle);
        return true;
    }
    bool available() const {return link_ && fault_ && rx_ && tx_ && status_;}
    const char* command(const char* text) {
        if(std::strncmp(text,"ble ",4)) return nullptr;
        if(!available()) return "BLE unavailable";
        if(!std::strcmp(text,"ble status")) {
            if(!epoch_) {std::snprintf(feedback_,sizeof feedback_,"BLE off %s RX%s TX%s",roleFollower_?"follow":"lead",audible_?"on":"off",transmit_?"on":"off");return feedback_;}
            Status status{};xQueuePeek(status_,&status,0);
            if(status.epoch!=epoch_) status={};
            const char phases[]="IARPC";
            const char phase=status.phase<sizeof phases-1?phases[status.phase]:'?';
            if(roleFollower_) std::snprintf(feedback_,sizeof feedback_,"Follow%c K%u V%u D%u %u BPM",phase,status.keys,status.voices,status.dropped,status.bpm);
            else std::snprintf(feedback_,sizeof feedback_,"Lead TX%s K%u V%u D%u",status.txArmed?"on":transmit_?"wait":"off",status.keys,status.voices,status.dropped);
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
        if(!std::strcmp(text,"ble disconnect")) {disconnect();return "BLE disconnected";}
        if(epoch_) return "BLE: disconnect first";
        if(!std::strcmp(text,"ble leader")) {roleFollower_=false;return "BLE leader selected";}
        if(!std::strcmp(text,"ble follower")) {roleFollower_=true;transmit_=false;return "BLE follower selected";}
        if(!std::strcmp(text,"ble notes on")) {audible_=true;return "BLE notes monitor on";}
        if(!std::strcmp(text,"ble notes off")) {audible_=false;return "BLE notes monitor off";}
        if(!std::strcmp(text,"ble tx notes on")) {if(roleFollower_) return "TX notes require leader";transmit_=true;return "BLE local notes TX on";}
        if(!std::strcmp(text,"ble tx notes off")) {transmit_=false;return "BLE local notes TX off";}
        if(!std::strcmp(text,"ble scan")) return scan(nullptr);
        if(!std::strncmp(text,"ble connect ",12) && peerName(text+12)) return scan(text+12);
        return "ble scan / connect / status";
    }
    void service() {
        if(!available()) return;
        if(!epoch_) {Tx stale{};for(unsigned i=0;i<96 && xQueueReceive(tx_,&stale,0)==pdTRUE;++i) {}return;}
        Link bad{};xQueuePeek(fault_,&bad,0);
        if(bad.epoch==epoch_ || !client_ || !client_->isConnected() || !characteristic_) {due_.linkFault();disconnect();return;}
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
            if(!characteristic_->writeValue(packet.bytes,packet.size,false)) {due_.writeFault();disconnect();return;}
            if(!due_.sent(event.event.milliseconds,events,realtime,hasClock,hasStart,millis())) {disconnect();return;}
        }
    }
    // Owner boundary only. Link role cannot change within one epoch.
    void ownerBegin(Terminal& engine,Player& player,uint32_t ms) {
        Link current{},bad{};xQueuePeek(link_,&current,0);xQueuePeek(fault_,&bad,0);
        const uint32_t next=bad.epoch==current.epoch?0:current.epoch;
        bool changed=next!=ownerEpoch_;
        if(changed) {
            if(ownerFollower_) {follower_.disconnect(engine);player.clear();}
            engine.midiLocalNotesSet(false);
            ownerEpoch_=next;ownerFollower_=next && current.follower;
            timeline_.reset(ms);
            ownerAudible_=next && current.audible;
            ownerTransmit_=next && !current.follower && current.transmit;
            const auto state=engine.midiClockState();
            ownerTxArmed_=ownerTransmit_ && !state.active && !state.paused;
            localFault_=false;engine.midiLocalNotesSet(ownerTxArmed_);
            notes_.reset(ownerAudible_);
            leader_.setLink(ownerFollower_?0:next,engine.midiClockState());
            if(ownerFollower_) {follower_.connect(engine);player.clear();}
        }
        stagedCount_=0;
        if(ownerActive() && !timeline_.aligned(ms)) {ownerFail(engine);return;}
        if(ownerFollower_ && follower_.timeout(ms,engine)) {notes_.reset(ownerAudible_);changed=true;}
        Rx packet{};
        for(unsigned count=0;count<8 && xQueueReceive(rx_,&packet,0)==pdTRUE;++count) {
            if(!ownerEpoch_ || packet.epoch!=ownerEpoch_) continue;
            ble_midi::Batch batch{};
            if(int32_t(ms-packet.arrived)>100 || !ble_midi::decode(packet.bytes,packet.size,batch)) {
                ownerFail(engine);break;
            }
            for(unsigned i=0;i<batch.count;++i) {
                const auto message=batch.events[i];
                notes_.apply(message,22050);
                if(ownerFollower_) follower_.receive(message,packet.arrived,engine);
            }
            changed=true;
        }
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
                follower_.localStop(engine);player.clear();notes_.reset(ownerAudible_);publishStatus();
            }
        } else {
            const auto state=engine.midiClockState();
            const auto due=ownerActive()?ownerTimestamp(0):ms;
            observe(state,due,reply==Reply::PresetStarted);
            engine.midiLocalNotesReconcile();collectLocal(engine,due);
            if(ownerTransmit_ && !ownerTxArmed_ && !state.active && !state.paused) {
                ownerTxArmed_=true;engine.midiLocalNotesSet(true);publishStatus();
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
    bool neverInitialized_=true,roleFollower_=false,audible_=false,transmit_=false;
    bool ownerFollower_=false,ownerAudible_=false,ownerTransmit_=false,ownerTxArmed_=false,localFault_=false;
    QueueHandle_t link_{},fault_{},rx_{},tx_{},status_{};
    BLEClient* client_=nullptr;
    BLERemoteCharacteristic* characteristic_=nullptr;
    Callbacks callbacks_;
    uint32_t epoch_=0,nextEpoch_=0,ownerEpoch_=0;
    ble_midi::RemoteNotes notes_;
    ble_midi::Leader leader_;
    ble_midi::Follower follower_;
    ble_midi::RenderTimeline timeline_;
    ble_midi::DuePolicy due_;
    ClockEvent staged_[96]{};
    unsigned stagedCount_=0,publishedVoiceCount_=0;
    char feedback_[64]{};
    inline static BleMidiCentral* instance_=nullptr;
    static bool peerName(const char* name) {
        if(std::strlen(name)!=9 || std::strncmp(name,"MDMA-",5)) return false;
        for(unsigned i=5;i<9;++i)
            if(!((name[i]>='0'&&name[i]<='9')||(name[i]>='A'&&name[i]<='F')||(name[i]>='a'&&name[i]<='f'))) return false;
        return true;
    }
    static void notify(BLERemoteCharacteristic*,uint8_t* data,size_t size,bool notification) {
        if(!instance_ || !notification) return;
        auto& self=*instance_;
        Link current{};xQueuePeek(self.link_,&current,0);
        if(!current.epoch) return;
        if(!data || size<3 || size>64) {xQueueOverwrite(self.fault_,&current);return;}
        Rx packet{};packet.epoch=current.epoch;packet.arrived=millis();packet.size=uint8_t(size);std::memcpy(packet.bytes,data,size);
        if(xQueueSendToBack(self.rx_,&packet,0)!=pdTRUE) xQueueOverwrite(self.fault_,&current);
    }
    void callbackLost() {
        Link current{};xQueuePeek(link_,&current,0);
        if(current.epoch) xQueueOverwrite(fault_,&current);
    }
    void ownerFail(Terminal& engine) {
        Link failed{ownerEpoch_};xQueueOverwrite(fault_,&failed);
        if(ownerFollower_) follower_.disconnect(engine);
        engine.midiLocalNotesSet(false);
        notes_.reset(false);ownerFollower_=ownerAudible_=ownerTransmit_=ownerTxArmed_=localFault_=false;
        ownerEpoch_=0;leader_.setLink(0,{});stagedCount_=0;publishStatus();
    }
    void publishStatus() {
        const Status snapshot{ownerEpoch_,notes_.keys(),notes_.voices(),notes_.dropped(),ownerFollower_?follower_.estimatedBpm():0,
                              uint8_t(follower_.state()),ownerTxArmed_};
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
            if(transmit_) for(uint8_t channel:channels) send({now,uint8_t(0xb0|channel),123,0});
            send({now,ble_midi::stop,0,0});
        }
        epoch_=0;characteristic_=nullptr;
        if(client_ && client_->isConnected()) client_->disconnect();
        // Client retained for sequential explicit reconnect, never auto reconnect.
    }
    const char* scan(const char* exact) {
        if(neverInitialized_) {
            if(!BLEDevice::init("LittleSeed")) return "BLE init failed";
            neverInitialized_=false;
        }
        auto* scanner=BLEDevice::getScan();
        scanner->setActiveScan(true);
        auto* results=scanner->start(3,false);
        if(!results) return "BLE scan failed";
        BLEAdvertisedDevice selected;
        unsigned matches=0;
        for(unsigned i=0;i<results->getCount();++i) {
            auto peer=results->getDevice(i);const auto name=peer.getName();
            if(!peerName(name.c_str()) || !peer.isAdvertisingService(BLEUUID(ble_midi::serviceUuid)) ||
               (exact && std::strcmp(name.c_str(),exact))) continue;
            if(!matches) selected=peer;
            ++matches;
        }
        if(!exact) {
            if(matches) std::snprintf(feedback_,sizeof feedback_,"%u MDMA: %s",matches,selected.getName().c_str());
            scanner->clearResults();return matches?feedback_:"No MDMA MIDI peer";
        }
        scanner->clearResults();
        if(matches!=1) return "BLE exact peer not unique";
        if(!client_) {client_=BLEDevice::createClient();if(!client_) return "BLE client failed";client_->setClientCallbacks(&callbacks_);}
        if(!client_->connect(selected.getAddress(),selected.getAddressType(),3000)) return "BLE connect failed";
        auto* service=client_->getService(ble_midi::serviceUuid);
        characteristic_=service?service->getCharacteristic(ble_midi::characteristicUuid):nullptr;
        if(!characteristic_ || !characteristic_->canNotify() || !characteristic_->canWriteNoResponse()) {disconnect();return "BLE MIDI incompatible";}
        auto* ccc=characteristic_->getDescriptor(BLEUUID(uint16_t(0x2902)));
        if(!ccc) {disconnect();return "BLE MIDI CCC missing";}
        characteristic_->registerForNotify(notify,true,false);
        uint8_t enabled[2]{1,0};
        if(!ccc->writeValue(enabled,2,true) || !client_->isConnected()) {disconnect();return "BLE subscribe failed";}
        if(++nextEpoch_==0) ++nextEpoch_;
        epoch_=nextEpoch_;due_.reset();Link current{epoch_,roleFollower_,audible_,transmit_};xQueueOverwrite(link_,&current);
        return roleFollower_?"BLE follower: wait Start":"BLE leader: stop/play";
    }
};
} // namespace seed
#endif
