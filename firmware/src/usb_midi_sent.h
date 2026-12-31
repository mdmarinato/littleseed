// SPDX-License-Identifier: MIT
#pragma once
#include "usb_midi_transport.h"

namespace seed::usb_midi {
// USB UI task records *accepted endpoint writes*, not sequencer intention.
// This is not the engine's shared local-note tracker: queue drops/disconnect
// can make the set actually accepted by USB strictly different from it.
class SentNotes {
public:
    static constexpr unsigned capacity=32; // shared tracker max 24 physical keys
    unsigned count() const {return count_;}
    bool held(uint8_t channel,uint8_t note) const {return find(key(channel,note))<count_;}
    bool permits(Message message) const {
        if (!valid(message)) return false;
        if (message.status>>4!=9 || !message.data2) return true;
        return count_<capacity || held(message.status&15,message.data1);
    }
    // Call only after successful write and permits(). Releases are idempotent.
    void committed(Message message) {
        if (!valid(message)) return;
        const unsigned kind=message.status>>4;
        if (kind!=8 && kind!=9) return;
        const uint16_t id=key(message.status&15,message.data1);
        const unsigned index=find(id);
        if (kind==9 && message.data2) {
            if (index==count_ && count_<capacity) keys_[count_++]=id;
        } else if (index<count_) keys_[index]=keys_[--count_];
    }
    bool nextRelease(Message& out) const {
        if (!count_) return false;
        const uint16_t id=keys_[count_-1];
        out={uint8_t(0x80|(id>>7)),uint8_t(id&127),0};
        return true;
    }
    void clear() {count_=0;}
private:
    uint16_t keys_[capacity]{};
    unsigned count_=0;
    static uint16_t key(uint8_t channel,uint8_t note) {return uint16_t((channel<<7)|note);}
    unsigned find(uint16_t id) const {
        for (unsigned i=0;i<count_;++i) if (keys_[i]==id) return i;
        return count_;
    }
};

// One service pass may send multiple simultaneous realtime messages (e.g.
// Start + first Clock) and ordinary notes at their respective due times,
// but never replay separate realtime deadlines in a burst.
class SendWindow {
public:
    bool permits(uint32_t due,Message message) {
        if (!clock(message.status)) return true;
        if (realtime_ && due!=due_) return false;
        realtime_=true;due_=due;return true;
    }
private:
    uint32_t due_=0;
    bool realtime_=false;
};
}
