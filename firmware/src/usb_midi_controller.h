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
    static constexpr unsigned rxCapacity=16, txCapacity=96;
    static constexpr unsigned sendBudget=8;
    static constexpr uint32_t releaseDeadline=100;
    bool begin() {
        link_=xQueueCreate(1,sizeof(Link));
        fault_=xQueueCreate(1,sizeof(uint32_t));
        rx_=xQueueCreate(rxCapacity,sizeof(TimedInput));
        tx_=xQueueCreate(txCapacity,sizeof(TimedOutput));
        status_=xQueueCreate(1,sizeof(OwnerStatus));
        if (!available()) return false;
        Link idle{};uint32_t zero=0;OwnerStatus snapshot{};
        xQueueOverwrite(link_,&idle);xQueueOverwrite(fault_,&zero);
        xQueueOverwrite(status_,&snapshot);
        return true;
    }
    bool available() const {return link_ && fault_ && rx_ && tx_ && status_;}
    const char* command(const char* text) {
        if (std::strncmp(text,"usb ",4)) return nullptr;
        if (!available()) return "USB MIDI unavailable";
        if (!std::strcmp(text,"usb status")) {
            OwnerStatus snapshot{};xQueuePeek(status_,&snapshot,0);
            if (closing_) {
                std::snprintf(feedback_,sizeof feedback_,"USB releasing %u notes",sentNotes_.count());
            } else if (epoch_) {
                if (snapshot.epoch!=epoch_) snapshot={};
                const char phases[]="IARPC";
                const char phase=snapshot.phase<sizeof phases-1?phases[snapshot.phase]:'?';
                const char* role=role_==ClockRole::Local?"leader":role_==ClockRole::Remote?"follower":"monitor";
                if (role_==ClockRole::Local)
                    std::snprintf(feedback_,sizeof feedback_,"USB leader TX%s keys %u v%u sent %u",
                        snapshot.txArmed?"on":transmit_?"wait":"off",snapshot.keys,snapshot.voices,sentNotes_.count());
                else std::snprintf(feedback_,sizeof feedback_,"USB %s%c; keys %u v%u d%u %u BPM",
                    role,role_==ClockRole::Remote?phase:' ',snapshot.keys,snapshot.voices,snapshot.dropped,snapshot.bpm);
            } else std::snprintf(feedback_,sizeof feedback_,"USB %s; %s RX%s TX%s",
                device().ready()?"ready":"unmounted",unconfirmed_?"fault; peer release unconfirmed":faulted_?"fault, rearm":"off",
                audible_?"on":"off",transmit_?"on":"off");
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
        clockSeen_=false;clockArrival_=0;due_.reset();releaseStats_={};
        Link next{epoch_,role_,audible_,transmit_};xQueueOverwrite(link_,&next);
        return role==ClockRole::Local?"USB leader: stop/play":
            role==ClockRole::Remote?"USB follower: await Start":"USB MIDI monitoring";
    }

    void service(uint32_t now) {service(now,[now]{return now;});} // deterministic host clock
    template<class Wall> void service(uint32_t now,Wall wall) {
        if (!available()) return;
        serviceNow_=now;
        if (closing_) {cleanup();return;}
        uint32_t fault{};xQueuePeek(fault_,&fault,0);
        if (epoch_ && fault==epoch_) {due_.linkFault();off(true);return;}
        bool faulted=false;
        device().poll([&](Input event) {
            if (faulted || event.epoch!=epoch_) return;
            if (role_==ClockRole::Remote) {
                const auto status=event.message.status;
                if (status==0xFA || status==0xFB || status==0xFC) clockSeen_=false;
                if (status==0xF8) {
                    // No packet timestamps in USB MIDI 1.0. Do not advance
                    // a sequencer in a burst when UI/host has batched clocks.
                    if (clockSeen_ && now-clockArrival_<8) {faulted=true;return;}
                    clockArrival_=now;clockSeen_=true;
                }
            }
            const TimedInput rx{event,now};
            if (xQueueSendToBack(rx_,&rx,0)!=pdTRUE) faulted=true;
        });
        if (epoch_ && (!device().armed() || device().epoch()!=epoch_ || faulted)) {
            due_.linkFault();off(true);return;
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
        Link link{};uint32_t fault=0;
        xQueuePeek(link_,&link,0);xQueuePeek(fault_,&fault,0);
        if (link.epoch==fault) link={};
        owner_.beginBlock(link,engine,player,now);
        TimedInput input{};unsigned clocks=0;
        for (unsigned i=0;i<rxCapacity && xQueueReceive(rx_,&input,0)==pdTRUE;++i) {
            // At most two F8 can fall within one 256-frame, 22.05 kHz
            // audio block at 240 BPM. A larger backlog is not recoverable
            // sample timing and must not be burst-applied.
            if (owner_.following() && input.input.epoch==owner_.connectionEpoch() &&
                input.input.message.status==0xF8 && ++clocks>2) owner_.reject(engine,player);
            owner_.receive(input,engine,player,now);
        }
        publish();
    }
    bool ownerActive() const {return owner_.active();}
    bool ownerLeading() const {return owner_.leading();}
    bool ownerFollowing() const {return owner_.following();}
    void ownerLocal(Terminal& engine,Player& player,Reply reply) {
        if (ownerFollowing()) {
            if (reply==Reply::PresetStarted || reply==Reply::Paused || reply==Reply::Resumed ||
                reply==Reply::Stopped || reply==Reply::SessionReset) {
                owner_.localStop(engine,player);publish();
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
            const uint32_t epoch=owner_.connectionEpoch();
            xQueueOverwrite(fault_,&epoch);
            publish();
        }
    }

private:
    QueueHandle_t link_{},fault_{},rx_{},tx_{},status_{};
    Owner owner_;
    SentNotes sentNotes_;
    ble_midi::DuePolicy due_;
    struct ReleaseStats {unsigned attempted=0,released=0,failed=0,unresolved=0,stopFailed=0;} releaseStats_;
    uint32_t epoch_=0,serviceNow_=0,closingSince_=0;
    ClockRole role_=ClockRole::None;
    bool faulted_=false,runningSent_=false,audible_=false,transmit_=false,clockSeen_=false;
    bool closing_=false,closingFault_=false,unconfirmed_=false,unconfirmedNotes_=false;
    uint32_t clockArrival_=0;
    enum class Close:uint8_t {Done,Pending,Unconfirmed};
    char feedback_[96]{};

    void publish() {
        const auto snapshot=owner_.status();
        xQueueOverwrite(status_,&snapshot);
    }
    Close off(bool faulted) {
        if (closing_) return Close::Pending;
        if (!epoch_) return unconfirmed_?Close::Unconfirmed:Close::Done; // retain previous fault status
        // Disable the producer and RX owner first. USB stays armed solely for
        // targeted cleanup of already accepted notes; no queued music escapes.
        closingFault_=faulted;closing_=true;closingSince_=serviceNow_;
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
