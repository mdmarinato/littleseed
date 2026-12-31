// SPDX-License-Identifier: MIT
#pragma once
#ifdef SEED_USB_MIDI_PROBE
#include "usb_midi_device.h"
#include "usb_midi_owner.h"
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
        rx_=xQueueCreate(rxCapacity,sizeof(Input));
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
            if (epoch_) std::snprintf(feedback_,sizeof feedback_,"USB %s; Rx keys %u",
                role_==ClockRole::Local?"leader":"monitor",snapshot.epoch==epoch_?snapshot.keys:0);
            else std::snprintf(feedback_,sizeof feedback_,"USB %s; %s",
                device().ready()?"ready":"unmounted",faulted_?"fault, rearm":"off");
            return feedback_;
        }
        if (!std::strcmp(text,"usb off")) return off(false)?"USB MIDI off":"USB off; peer stop unconfirmed";
        ClockRole role{};
        if (!std::strcmp(text,"usb arm leader")) role=ClockRole::Local;
        else if (!std::strcmp(text,"usb arm monitor")) role=ClockRole::None;
        else return "usb arm leader / monitor / off";
        if (epoch_) return "USB: off first";
        // Require a host MIDI mount and bounded drain before local opt-in.
        const uint32_t candidate=device().epoch();
        if (!device().arm(candidate,role)) return "USB MIDI not ready";
        role_=role;epoch_=candidate;faulted_=false;runningSent_=false;
        Link next{epoch_,role_};xQueueOverwrite(link_,&next);
        return role==ClockRole::Local?"USB leader: stop/play":"USB MIDI monitoring";
    }

    void service(uint32_t now) {
        if (!available()) return;
        uint32_t fault{};xQueuePeek(fault_,&fault,0);
        if (epoch_ && fault==epoch_) {off(true);return;}
        bool overflow=false;
        device().poll([&](Input event) {
            if (!overflow && event.epoch==epoch_ &&
                xQueueSendToBack(rx_,&event,0)!=pdTRUE) overflow=true;
        });
        if (epoch_ && (!device().armed() || device().epoch()!=epoch_ || overflow)) {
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
    void ownerBegin(ble_midi::ClockState state,uint32_t now) {
        Link link{};uint32_t fault=0;
        xQueuePeek(link_,&link,0);xQueuePeek(fault_,&fault,0);
        if (link.epoch==fault) link={};
        owner_.beginBlock(link,state,now);
        Input input{};
        for (unsigned i=0;i<rxCapacity && xQueueReceive(rx_,&input,0)==pdTRUE;++i)
            owner_.receive(input);
        publish();
    }
    bool ownerActive() const {return owner_.active();}
    bool ownerLeading() const {return owner_.leading();}
    void observe(ble_midi::ClockState state,unsigned frame,bool restart) {
        owner_.observe(state,frame,restart);
    }
    void ownerFinish(unsigned frames,bool accepted) {
        if (!owner_.finishBlock(frames,accepted,[&](TimedOutput out) {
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
    bool faulted_=false,runningSent_=false;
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
