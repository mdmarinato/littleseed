// SPDX-License-Identifier: MIT
#pragma once
#ifdef SEED_USB_MIDI_PROBE
#include "usb_midi_device.h"
#include "usb_midi_owner.h"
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
    static constexpr unsigned rxCapacity=16, txCapacity=32;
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
            if (epoch_) {
                if (snapshot.epoch!=epoch_) snapshot={};
                const char phases[]="IARPC";
                const char phase=snapshot.phase<sizeof phases-1?phases[snapshot.phase]:'?';
                const char* role=role_==ClockRole::Local?"leader":role_==ClockRole::Remote?"follower":"monitor";
                std::snprintf(feedback_,sizeof feedback_,"USB %s%c; keys %u v%u d%u %u BPM",
                    role,role_==ClockRole::Remote?phase:' ',snapshot.keys,snapshot.voices,snapshot.dropped,snapshot.bpm);
            } else std::snprintf(feedback_,sizeof feedback_,"USB %s; %s notes %s",
                device().ready()?"ready":"unmounted",faulted_?"fault, rearm":"off",audible_?"on":"off");
            return feedback_;
        }
        if (!std::strcmp(text,"usb off")) return off(false)?"USB MIDI off":"USB off; peer stop unconfirmed";
        if (epoch_) return "USB: off first";
        if (!std::strcmp(text,"usb notes on")) {audible_=true;return "USB notes monitor on";}
        if (!std::strcmp(text,"usb notes off")) {audible_=false;return "USB notes monitor off";}
        ClockRole role{};
        if (!std::strcmp(text,"usb arm leader")) role=ClockRole::Local;
        else if (!std::strcmp(text,"usb arm follower")) role=ClockRole::Remote;
        else if (!std::strcmp(text,"usb arm monitor")) role=ClockRole::None;
        else return "usb arm leader/follower/monitor";
        // Require a host MIDI mount and bounded drain before local opt-in.
        const uint32_t candidate=device().epoch();
        if (!device().arm(candidate,role)) return "USB MIDI not ready";
        role_=role;epoch_=candidate;faulted_=false;runningSent_=false;
        clockSeen_=false;clockArrival_=0;
        Link next{epoch_,role_,audible_};xQueueOverwrite(link_,&next);
        return role==ClockRole::Local?"USB leader: stop/play":
            role==ClockRole::Remote?"USB follower: await Start":"USB MIDI monitoring";
    }

    void service(uint32_t now) {
        if (!available()) return;
        uint32_t fault{};xQueuePeek(fault_,&fault,0);
        if (epoch_ && fault==epoch_) {off(true);return;}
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
            off(true);return;
        }
        if (!epoch_) {
            TimedOutput stale{};
            for (unsigned i=0;i<txCapacity && xQueueReceive(tx_,&stale,0)==pdTRUE;++i) {}
            return;
        }
        TimedOutput out{};
        uint32_t lastDue=0;bool sent=false;
        for (unsigned i=0;i<8 && xQueuePeek(tx_,&out,0)==pdTRUE;++i) {
            if(out.epoch!=epoch_) {xQueueReceive(tx_,&out,0);continue;}
            const auto decision=delivery(out.due,now);
            if (decision==Delivery::Wait) break;
            // Simultaneous Start + first clock share one due time; a delayed
            // set of unrelated clock times may not pile up into a burst.
            if (decision==Delivery::Stale || (sent && out.due!=lastDue)) {
                off(true);return;
            }
            xQueueReceive(tx_,&out,0);
            if (!device().sendLocal(epoch_,out.message)) {off(true);return;}
            sent=true;lastDue=out.due;
            if (out.message.status==0xFA || out.message.status==0xFB) runningSent_=true;
            else if (out.message.status==0xFC) runningSent_=false;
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
        } else observe(engine.midiClockState(),0,reply==Reply::PresetStarted);
    }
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
    uint32_t epoch_=0;
    ClockRole role_=ClockRole::None;
    bool faulted_=false,runningSent_=false,audible_=false,clockSeen_=false;
    uint32_t clockArrival_=0;
    char feedback_[64]{};

    void publish() {
        const auto snapshot=owner_.status();
        xQueueOverwrite(status_,&snapshot);
    }
    bool off(bool faulted) {
        // Explicit off or an error after actual transport start may attempt a
        // single Stop if mounted. Never emit a stop merely from enumeration.
        bool stopped=!runningSent_;
        if (epoch_ && runningSent_ && device().armed())
            stopped=device().sendLocal(epoch_,{0xFC,0,0});
        device().disarm();
        epoch_=0;role_=ClockRole::None;faulted_=faulted || !stopped;runningSent_=false;
        Link idle{};xQueueOverwrite(link_,&idle);
        return stopped;
    }
};
}
#endif
