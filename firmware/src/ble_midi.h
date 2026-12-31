#pragma once
#include <cstdint>

namespace seed::ble_midi {
inline constexpr char serviceUuid[]="03B80E5A-EDE8-4B33-A751-6CE34EC4C700";
inline constexpr char characteristicUuid[]="7772E5DB-3868-4112-A1A9-F2669D106BF3";
inline constexpr uint8_t clock=0xf8,start=0xfa,resume=0xfb,stop=0xfc;
struct Message {uint16_t timestamp=0;uint8_t status=0,a=0,b=0;};
inline unsigned dataCount(uint8_t status) {
    if (status>=0x80 && status<0xf0) return (status&0xe0)==0xc0?1:2;
    if (status==clock || status==start || status==resume || status==stop || status==0xfe || status==0xff) return 0;
    return 3; // unsupported system messages/SysEx
}
inline unsigned encode(Message m,uint8_t (&packet)[5]) {
    const unsigned n=dataCount(m.status);
    if (n>2 || (n && m.a>127) || (n==2 && m.b>127)) return 0;
    packet[0]=0x80|((m.timestamp>>7)&0x3f);packet[1]=0x80|(m.timestamp&0x7f);
    packet[2]=m.status;packet[3]=m.a;packet[4]=m.b;
    return n+3;
}
struct Batch {static constexpr unsigned capacity=16;Message events[capacity]{};unsigned count=0;};
// Bounded complete packet decode. Timestamp-low precedes every message.
// Running status is packet-local and retained across realtime messages.
// Reject unsupported/system-exclusive or ambiguous malformed input in full.
inline bool decode(const uint8_t* data,unsigned size,Batch& out) {
    if (!data || size<3 || size>64 || (data[0]&0xc0)!=0x80) return false;
    Batch batch{};
    unsigned hi=(data[0]&0x3f),previous=0,i=1;
    uint8_t running=0;
    while (i<size) {
        if (!(data[i]&0x80) || batch.count==Batch::capacity) return false;
        const unsigned lo=data[i++]&0x7f;
        if (batch.count && lo<previous) hi=(hi+1)&0x3f;
        previous=lo;
        if (i==size) return false;
        const uint8_t status=(data[i]&0x80)?data[i++]:running;
        const unsigned n=dataCount(status);
        if (n>2 || i+n>size) return false;
        Message m{uint16_t((hi<<7)|lo),status,0,0};
        if (status<0xf0) running=status;
        if (n) {if (data[i]&0x80) return false;m.a=data[i++];}
        if (n==2) {if (data[i]&0x80) return false;m.b=data[i++];}
        batch.events[batch.count++]=m;
    }
    out=batch;return true;
}
// Source-local ledger only: no local sequencer voices or outgoing events.
class Keys {
public:
    void clear() {for(auto& channel:held_) for(auto& word:channel) word=0;count_=0;}
    unsigned count() const {return count_;}
    bool held(unsigned channel,unsigned note) const {
        return channel<16 && note<128 && (held_[channel][note/32]&(uint32_t(1)<<(note%32)));
    }
    void apply(Message m) {
        const unsigned channel=m.status&15,kind=m.status&0xf0;
        if (m.a>127 || m.b>127) return;
        if (kind==0xb0 && m.a==123) {
            for(auto& word:held_[channel]) while(word) {word&=word-1;--count_;}
            return;
        }
        if (kind!=0x90 && kind!=0x80) return;
        const auto bit=uint32_t(1)<<(m.a%32);
        auto& word=held_[channel][m.a/32];
        if (kind==0x90 && m.b) {if(!(word&bit)) {word|=bit;++count_;}}
        else if(word&bit) {word&=~bit;--count_;}
    }
private:
    uint32_t held_[16][4]{};
    unsigned count_=0;
};
struct ClockState {uint32_t tick=0;bool active=false;bool paused=false;};
struct ClockEvent {uint32_t milliseconds=0;uint8_t status=0;};
// Audio owner only. Emits into bounded RAM staging, never calls BLE I/O.
// A peer joining a nonzero running session waits for a fresh local start.
class Leader {
public:
    void setLink(uint32_t epoch,ClockState state) {
        if(epoch==epoch_) return;
        epoch_=epoch;last_=state;synced_=false;fault_=false;
        waiting_=state.active || (state.paused && state.tick!=0);
    }
    bool fault() const {return fault_;}
    template<class Emit> void observe(ClockState state,uint32_t ms,bool restart,Emit emit) {
        if(!epoch_ || fault_) {last_=state;return;}
        auto send=[&](uint8_t status) {if(!emit(ClockEvent{ms,status})) fault_=true;return !fault_;};
        if (waiting_) {
            // Only a reset/local fresh launch may establish peer song position.
            if (!state.active && !state.paused) waiting_=false;
            else if (state.active && (restart || state.tick==0) && !last_.active) waiting_=false;
            else if (state.active && restart) waiting_=false;
            else {last_=state;return;}
        }
        if (state.active && restart) {
            synced_=send(start) && send(clock);
        } else if (last_.active && !state.active) {
            if (synced_) send(stop);
            if(!state.paused) synced_=false;
        } else if (!last_.active && state.active) {
            if (synced_ && last_.paused && state.tick==last_.tick) send(resume);
            else if (state.tick==0) synced_=send(start) && send(clock);
            else {synced_=false;waiting_=true;}
        } else if (state.active && synced_ && state.tick!=last_.tick) {
            const uint32_t delta=state.tick-last_.tick;
            if(delta==1) send(clock);
            else if (state.tick<last_.tick) synced_=send(start) && send(clock); // chain/scene reset
            else fault_=true; // missing ticks never burst-catch-up
        }
        if(!state.active && !state.paused) synced_=false;
        last_=state;
    }
private:
    uint32_t epoch_=0;ClockState last_{};
    bool synced_=false,waiting_=false,fault_=false;
};
} // namespace seed::ble_midi
