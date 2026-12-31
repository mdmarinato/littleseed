#pragma once
#include <cstdint>
#include <cstring>
#include "pitch.h"
#include "sound.h"

namespace seed::ble_midi {
inline constexpr char serviceUuid[]="03B80E5A-EDE8-4B33-A751-6CE34EC4C700";
inline constexpr char characteristicUuid[]="7772E5DB-3868-4112-A1A9-F2669D106BF3";
// Fixed UI-only list of explicitly observed MDMA service advertisers.
// Names are exact/case-sensitive. RSSI is advisory, never connection
// authority. Fresh exact-name matching is required for every connect.
class PeerRoster {
public:
    static constexpr unsigned capacity=8,nameLength=9;
    static constexpr int16_t unknownRssi=-32768;
    struct Entry {char name[nameLength+1]{};int16_t rssi=unknownRssi;uint16_t candidates=0;};
    static bool validName(const char* name) {
        if(!name || std::strlen(name)!=nameLength || std::strncmp(name,"MDMA-",5)) return false;
        for(unsigned i=5;i<nameLength;++i)
            if(!((name[i]>='0'&&name[i]<='9')||(name[i]>='A'&&name[i]<='F')||(name[i]>='a'&&name[i]<='f'))) return false;
        return true;
    }
    void clear(){*this=PeerRoster{};}
    bool add(const char* name,int rssi,bool known=true) {
        if(!validName(name)) return false;
        if(total_!=UINT16_MAX) ++total_;
        const auto signal=known?int16_t(rssi<-32767?-32767:rssi>32767?32767:rssi):unknownRssi;
        for(unsigned i=0;i<count_;++i) if(!std::strcmp(entries_[i].name,name)) {
            auto& entry=entries_[i];
            if(entry.candidates!=UINT16_MAX) ++entry.candidates;
            if(signal>entry.rssi) entry.rssi=signal;
            return true;
        }
        if(count_==capacity) {truncated_=true;return true;}
        auto& entry=entries_[count_++];
        std::memcpy(entry.name,name,nameLength+1);entry.rssi=signal;entry.candidates=1;
        return true;
    }
    void sort() {
        // First eight distinct names, sorted only for display, never autoselect.
        for(unsigned i=1;i<count_;++i) {
            const auto value=entries_[i];unsigned j=i;
            while(j && (entries_[j-1].rssi<value.rssi ||
                  (entries_[j-1].rssi==value.rssi && std::strcmp(entries_[j-1].name,value.name)>0))) {
                entries_[j]=entries_[j-1];--j;
            }
            entries_[j]=value;
        }
    }
    const Entry* peer(unsigned oneBased) const {return oneBased && oneBased<=count_?&entries_[oneBased-1]:nullptr;}
    unsigned count() const {return count_;}
    unsigned total() const {return total_;}
    bool truncated() const {return truncated_;}
    // Fresh full scan match counter, independent of bounded cached list.
    class Exact {
    public:
        explicit Exact(const char* name) {if(validName(name)) std::memcpy(name_,name,nameLength+1);}
        bool consider(const char* name) {
            if(!name_[0] || !name || std::strcmp(name_,name)) return false;
            if(matches_!=UINT16_MAX) ++matches_;
            return matches_==1;
        }
        unsigned matches() const {return matches_;}
        bool unique() const {return matches_==1;}
    private:
        char name_[nameLength+1]{};
        uint16_t matches_=0;
    };
private:
    Entry entries_[capacity]{};
    unsigned count_=0;
    uint16_t total_=0;
    bool truncated_=false;
};
static_assert(sizeof(PeerRoster)<=136,"Fixed peer cache only");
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
// Default ATT MTU payload (20 bytes), same-timestamp batching only.
struct Packet {
    uint8_t bytes[20]{};
    unsigned size=0;
    uint16_t timestamp=0;
    bool append(Message message) {
        uint8_t encoded[5]{};
        const unsigned n=encode(message,encoded);
        const unsigned skip=size?1:0;
        if(!n || (size && timestamp!=(message.timestamp&8191)) || size+n-skip>sizeof bytes) return false;
        if(!size) timestamp=message.timestamp&8191;
        for(unsigned i=skip;i<n;++i) bytes[size++]=encoded[i];
        return true;
    }
};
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
// A separate, optional eight-voice monitor. Never borrows or modifies
// sequencer voices. Full monitor rejects additional notes (no stealing).
class RemoteNotes {
    struct Voice {float phase=0,increment=0,gain=0,target=0;uint8_t channel=0,note=0;bool active=false;uint8_t velocity=0;};
    // Zero-initialized attenuation preserves the original monitor level.
    uint8_t attenuation_[16]{};
    float level(const Voice& v) const {
        const float peak=v.velocity*(0.06f/127);
        return attenuation_[v.channel]?peak*((127-attenuation_[v.channel])/127.f):peak;
    }
    static void release(Voice& v) {v.velocity=0;v.target=0;}
public:
    static constexpr unsigned capacity=8;
    void reset(bool audible) {keys_.clear();for(auto& v:voices_) v={};audible_=audible;dropped_=0;std::memset(attenuation_,0,sizeof attenuation_);}
    unsigned keys() const {return keys_.count();}
    bool audible() const {return audible_;}
    bool monitor(bool enabled) {
        if(audible_==enabled) return false;
        audible_=enabled;
        if(!enabled) for(auto& v:voices_) v={};
        // Ledger deliberately retained. Re-enable never revoices an already
        // held key; only a subsequent normal release/new attack can sound.
        return true;
    }
    unsigned voices() const {unsigned n=0;for(const auto& v:voices_) n+=v.active;return n;}
    unsigned dropped() const {return dropped_;}
    bool held(unsigned channel,unsigned note) const {return keys_.held(channel,note);}
    void apply(Message m,unsigned rate) {
        const unsigned kind=m.status&0xf0,ch=m.status&15;
        if(m.a>127 || m.b>127) return;
        if(kind==0xb0 && m.a==7) {
            // A held voice at zero volume retains phase and ownership.
            // Released voices cannot be revived by a subsequent fader move.
            attenuation_[ch]=127-m.b;
            for(auto& v:voices_) if(v.active && v.channel==ch) v.target=level(v);
            return;
        }
        const bool existed=keys_.held(ch,m.a);
        keys_.apply(m);
        if(kind==0xb0 && m.a==123) {for(auto& v:voices_) if(v.active && v.channel==ch) release(v);return;}
        if(kind==0x80 || (kind==0x90 && !m.b)) {
            for(auto& v:voices_) if(v.active && v.channel==ch && v.note==m.a) release(v);
            return;
        }
        if(!audible_ || kind!=0x90 || existed || rate<500) return;
        const float hz=midiFrequency(m.a);
        if(hz>=rate*0.5f) {if(dropped_!=UINT32_MAX) ++dropped_;return;} // avoid alias above Nyquist
        Voice* free=nullptr;
        for(auto& v:voices_) {
            if(v.active && v.channel==ch && v.note==m.a) {free=&v;break;}
            if(!v.active && !free) free=&v;
        }
        if(free) {*free={0.25f,hz/rate,0,0,uint8_t(ch),m.a,true,m.b};free->target=level(*free);return;}
        if(dropped_!=UINT32_MAX) ++dropped_;
    }
    float sample(unsigned rate) {
        if(rate<500) return 0;
        float sum=0;
        const float attack=0.06f/(rate/500u),release=0.06f/(rate/125u);
        for(auto& v:voices_) if(v.active) {
            if(v.gain<v.target) {v.gain+=attack;if(v.gain>v.target) v.gain=v.target;}
            else if(v.gain>v.target) {v.gain-=release;if(v.gain<v.target) v.gain=v.target;}
            if(!v.velocity && v.gain==0) {v={};continue;}
            sum+=sine(v.phase)*v.gain;
            v.phase+=v.increment;if(v.phase>=1) v.phase-=1;
        }
        return sum;
    }
    template<unsigned N> void mix(int16_t (&block)[N],unsigned rate) {
        if(!voices()) return;
        for(auto& sampleCode:block) {
            const int value=int(sampleCode)+int(sample(rate)*32767);
            sampleCode=int16_t(value>32767?32767:value<-32768?-32768:value);
        }
    }
private:
    Keys keys_{}; Voice voices_[capacity]{};
    bool audible_=false;unsigned dropped_=0;
};
// One by-value UI request belongs only to the active source epoch.
// Owner ACKs exact ticket; accepting a request changes only monitor voices.
struct MonitorRequest {uint32_t epoch=0,ticket=0;bool enabled=false;};
class MonitorOwner {
public:
    void bind(uint32_t epoch) {epoch_=epoch;ack_=0;}
    uint32_t ack() const {return ack_;}
    bool apply(MonitorRequest request,RemoteNotes& notes) {
        if(!epoch_ || request.epoch!=epoch_ || !request.ticket ||
           (ack_ && int32_t(request.ticket-ack_)<=0)) return false;
        notes.monitor(request.enabled);ack_=request.ticket;return true;
    }
private:
    uint32_t epoch_=0,ack_=0;
};
// Explicit MDMA native drum lanes are note%6, NOT GM percussion.
inline constexpr uint8_t mdmaDrumNotes[]={36,39,45,37,38,41,40};
inline constexpr uint8_t mdmaMelodicChannels[]={1,3,4}; // zero-based MIDI 2,4,5
inline constexpr uint16_t mdmaLaneMask=(1u<<0)|(1u<<1)|(1u<<3)|(1u<<4);
inline bool validMdmaLanes(unsigned mask) {return mask && !(mask&~unsigned(mdmaLaneMask));}
inline bool parseMdmaLanes(const char* text,uint16_t& out) {
    if(!text || !*text) return false;
    unsigned mask=0;
    for(;*text;++text) {
        if(*text<'1' || *text>'5') return false;
        const unsigned bit=1u<<unsigned(*text-'1');
        if(!(bit&mdmaLaneMask) || (mask&bit)) return false;
        mask|=bit;
    }
    out=uint16_t(mask);return true;
}
inline void formatMdmaLanes(unsigned mask,char (&text)[5]) {
    unsigned n=0;
    for(unsigned channel=0;channel<5;++channel) if((mask&mdmaLaneMask)&(1u<<channel)) text[n++]=char('1'+channel);
    text[n]=0;
}
// Local sequencer ownership only. A gate remains per actual track slot;
// shared destination channel/key releases only on last local reference.
// Any event overflow is sticky and requires link cleanup, never a lost off.
template<unsigned TrackCount> class LocalNotes {
    struct Track {uint32_t left=0;uint8_t channel=0,count=0,notes[3]{};};
public:
    static constexpr unsigned capacity=64;
    bool enabled() const {return enabled_ && !suspended_ && !fault_;}
    bool fault() const {return fault_;}
    // Cannot silently change destination eligibility mid-flight and drop
    // held references. A live source must explicitly tear down first.
    bool set(bool on,unsigned mask=0xffffu) {
        if(!mask || mask>0xffffu || (enabled_ && on && mask!=mask_)) return false;
        if(enabled_==on && mask_==mask) return true;
        enabled_=on;mask_=uint16_t(mask);suspended_=fault_=false;count_=0;
        for(auto& track:tracks_) track={};
        return true;
    }
    void suspend() {releaseAll();suspended_=true;}
    void resumeCapture() {suspended_=false;}
    void trigger(unsigned slot,unsigned channel,const uint8_t* notes,unsigned count,unsigned velocity,unsigned frames) {
        if(!enabled() || slot>=TrackCount || channel>=16 || count>3 || !notes || !velocity || velocity>127 || !frames) return;
        release(slot);
        if(fault_ || !(mask_&(1u<<channel))) return;
        auto& track=tracks_[slot];track.channel=uint8_t(channel);track.left=frames;
        for(unsigned i=0;i<count;++i) {
            if(notes[i]>127) continue;
            bool duplicate=false;
            for(unsigned j=0;j<track.count;++j) duplicate|=track.notes[j]==notes[i];
            if(duplicate) continue;
            if(!held(channel,notes[i])) emit(uint8_t(0x90|channel),notes[i],uint8_t(velocity));
            track.notes[track.count++]=notes[i];
        }
    }
    void extend(unsigned slot,unsigned frames) {
        if(enabled() && slot<TrackCount && tracks_[slot].count && frames>tracks_[slot].left) tracks_[slot].left=frames;
    }
    void release(unsigned slot) {
        if(!enabled_ || slot>=TrackCount || !tracks_[slot].count) return;
        const auto old=tracks_[slot];tracks_[slot]={};
        for(unsigned i=0;i<old.count;++i)
            if(!held(old.channel,old.notes[i])) emit(uint8_t(0x80|old.channel),old.notes[i],0);
    }
    void releaseAll() {for(unsigned i=0;i<TrackCount;++i) release(i);}
    template<class Eligible> void reconcile(Eligible eligible) {
        if(!enabled()) return;
        for(unsigned i=0;i<TrackCount;++i) if(tracks_[i].count && !eligible(i)) release(i);
    }
    template<class Eligible> void advance(Eligible eligible) {
        if(!enabled()) return;
        for(unsigned i=0;i<TrackCount;++i) if(tracks_[i].count && (!eligible(i) || --tracks_[i].left==0)) release(i);
    }
    template<class Emit> bool drain(Emit send) {
        if(fault_) return false;
        for(unsigned i=0;i<count_;++i) if(!send(pending_[i])) {fault_=true;return false;}
        count_=0;return true;
    }
private:
    Track tracks_[TrackCount]{};
    Message pending_[capacity]{};
    unsigned count_=0;
    uint16_t mask_=0xffffu;
    bool enabled_=false,suspended_=false,fault_=false;
    bool held(unsigned channel,unsigned note) const {
        for(const auto& track:tracks_) if(track.count && track.channel==channel)
            for(unsigned i=0;i<track.count;++i) if(track.notes[i]==note) return true;
        return false;
    }
    void emit(uint8_t status,uint8_t a,uint8_t b) {
        if(fault_) return;
        if(count_==capacity) {fault_=true;return;}
        pending_[count_++]={0,status,a,b};
    }
};
// One continuous generated-audio timeline per leader link. Integer
// remainder preserves fractional milliseconds across 256-sample blocks,
// even if the speaker queues several blocks faster than real time.
class RenderTimeline {
public:
    static constexpr int32_t maxSkewMs=100;
    static constexpr unsigned lookaheadMs=24;
    void reset(uint32_t wall) {due_=wall+lookaheadMs;remainder_=0;}
    uint32_t stamp(unsigned frame,unsigned rate) const {return due_+(remainder_+frame*1000u)/rate;}
    void advance(unsigned frames,unsigned rate) {
        const unsigned total=remainder_+frames*1000u;due_+=total/rate;remainder_=total%rate;
    }
    bool aligned(uint32_t wall) const {
        const auto skew=int32_t(due_-wall);
        return skew>=-maxSkewMs && skew<=maxSkewMs;
    }
private:
    uint32_t due_=0;unsigned remainder_=0;
};
// UI-side due scheduler; all counters describe observed queue servicing,
// not acoustic playback or physical BLE delivery. No future sends, and
// after one realtime due group per poll, a distinct already-due realtime
// group fails closed. Ordinary note groups remain bounded and due-only.
class DuePolicy {
public:
    enum class Decision {Wait,Send,Fault};
    static constexpr uint32_t maxLateMs=20,minClockSpacingMs=8;
    struct Stats {
        uint32_t packets=0,events=0,groups=0,waits=0,stale=0,bunched=0,reversed=0,writeFaults=0,linkFaults=0;
        unsigned depth=0,depthMax=0,late=0,lateMax=0;
    } stats;
    void reset(){*this=DuePolicy{};}
    void begin(uint32_t now,unsigned depth) {
        now_=now;inPoll_=false;stats.depth=depth;
        if(depth>stats.depthMax) stats.depthMax=depth;
    }
    Decision check(uint32_t due,uint8_t status,uint32_t wall,bool startInPacket=false) {
        if(haveLast_ && int32_t(due-last_)<0) {inc(stats.reversed);return Decision::Fault;}
        if(int32_t(now_-due)<0) {inc(stats.waits);return Decision::Wait;}
        const auto age=int32_t(wall-due);
        if(age<0) {inc(stats.waits);return Decision::Wait;}
        stats.late=unsigned(age);
        if(stats.late>stats.lateMax) stats.lateMax=stats.late;
        if(unsigned(age)>maxLateMs) {inc(stats.stale);return Decision::Fault;}
        const bool realtime=status==clock || status==start || status==resume || status==stop;
        if(realtime && inPoll_ && due!=pollDue_) {inc(stats.bunched);return Decision::Fault;}
        if(status==clock && !startInPacket && haveClock_ &&
           (due==lastClockDue_ || int32_t(wall-lastClockWall_)<int32_t(minClockSpacingMs))) {
            inc(stats.bunched);return Decision::Fault;
        }
        return Decision::Send;
    }
    bool sent(uint32_t due,unsigned events,bool realtime,bool hasClock,bool hasStart,uint32_t wall) {
        if(!haveLast_ || due!=last_) inc(stats.groups);
        haveLast_=true;last_=due;
        if(realtime) {inPoll_=true;pollDue_=due;}
        if(hasStart) haveClock_=false;
        if(hasClock) {haveClock_=true;lastClockDue_=due;lastClockWall_=wall;}
        inc(stats.packets);
        if(UINT32_MAX-stats.events<events) stats.events=UINT32_MAX;else stats.events+=events;
        const auto age=int32_t(wall-due);
        if(age>=0) {
            stats.late=unsigned(age);if(stats.late>stats.lateMax) stats.lateMax=stats.late;
            if(stats.late>maxLateMs) {inc(stats.stale);return false;}
        }
        return true;
    }
    void writeFault(){inc(stats.writeFaults);}
    void linkFault(){inc(stats.linkFaults);}
private:
    uint32_t now_=0,last_=0,pollDue_=0,lastClockDue_=0,lastClockWall_=0;
    bool haveLast_=false,inPoll_=false,haveClock_=false;
    static void inc(uint32_t& n){if(n!=UINT32_MAX) ++n;}
};
// RX diagnostics belong to the audio owner, never the BLE callback.
// Arrival-to-owner age and sender timestamp spacing are distinct
// measurements; neither is physical radio/audio phase evidence.
enum class PeerClockConflict:uint8_t {None,Start,Continue,Clocks};
// Explicit leader role only. Caller must supply fresh, valid decoded
// peer MIDI. A lone/delayed F8 is not enough to infer a second leader.
// Three plausible clocks and >=2 distinct arrival observations corroborate
// a train; duplicates/gaps cannot build confidence. USB can explicitly use
// arrival-only intervals (no synthetic sender timestamp).
class LeaderCollision {
public:
    void reset(){*this=LeaderCollision{};}
    PeerClockConflict observe(Message m,uint32_t arrived,bool senderTimestamp=true) {
        if(reason_!=PeerClockConflict::None) return reason_;
        if(m.status==start) return reason_=PeerClockConflict::Start;
        if(m.status==resume) return reason_=PeerClockConflict::Continue;
        if(m.status==stop) {run_=arrivals_=0;return reason_;}
        if(m.status!=clock) return reason_;
        if(!run_ || senderTimestamp!=wireMode_) {seed(m,arrived,senderTimestamp);return reason_;}
        const uint32_t gap=arrived-arrival_;
        const unsigned interval=senderTimestamp?(unsigned(m.timestamp)-stamp_)&8191:gap;
        if(interval==0 && gap<=100) return reason_; // duplicate evidence, never add confidence
        if(interval<8 || interval>70 || gap>100) {seed(m,arrived,senderTimestamp);return reason_;}
        if(run_<3) ++run_;
        if(gap && arrivals_<2) ++arrivals_;
        stamp_=m.timestamp;arrival_=arrived;
        if(run_>=3 && arrivals_>=2) reason_=PeerClockConflict::Clocks;
        return reason_;
    }
private:
    uint32_t arrival_=0;unsigned stamp_=0;uint8_t run_=0,arrivals_=0;
    bool wireMode_=true;
    PeerClockConflict reason_=PeerClockConflict::None;
    void seed(Message m,uint32_t arrived,bool senderTimestamp) {
        stamp_=m.timestamp;arrival_=arrived;run_=arrivals_=1;wireMode_=senderTimestamp;
    }
};
enum class RxFault:uint8_t {None,Loss,Malformed,Overflow,Stale,Other,Conflict};
class RxDiagnostics {
public:
    struct Range {
        uint32_t count=0;
        uint16_t last=0,min=0,max=0;
        void observe(unsigned value) {
            if(value>65535) value=65535;
            last=uint16_t(value);
            if(!count || last<min) min=last;
            if(last>max) max=last;
            if(count!=UINT32_MAX) ++count;
        }
    };
    struct Stats {
        uint32_t packets=0,messages=0,bytes=0,clocks=0,accepted=0,ignored=0,starts=0,continues=0,stops=0;
        uint32_t noteOn=0,noteOff=0,cc123=0,drops=0,panics=0,clearedKeys=0,clearedVoices=0,monitorChanges=0,monitorMutedVoices=0;
        uint32_t malformed=0,overflow=0,stale=0,wireGaps=0,arrivalGaps=0,timeouts=0,losses=0,localStops=0,otherFaults=0,conflicts=0;
        PeerClockConflict lastConflict=PeerClockConflict::None;
        Range depth{},age{},wire{},arrival{},deviation{};
    } stats;
    void reset(){*this=RxDiagnostics{};}
    void depth(unsigned n){stats.depth.observe(n);}
    void packet(unsigned bytes,unsigned age) {inc(stats.packets);add(stats.bytes,bytes);stats.age.observe(age);}
    void message(Message m,uint32_t arrived,bool acceptedClock,unsigned dropped=0,bool senderTimestamp=true) {
        inc(stats.messages);add(stats.drops,dropped);
        if(m.status==start || m.status==resume || m.status==stop) {
            if(m.status==start) inc(stats.starts);
            else if(m.status==resume) inc(stats.continues);
            else inc(stats.stops);
            segment();return;
        }
        if(m.status==clock) {
            inc(stats.clocks);inc(acceptedClock?stats.accepted:stats.ignored);
            if(haveClock_) {
                const uint32_t arrival=arrived-arrival_;
                const bool goodArrival=arrival<=1000;
                if(goodArrival) stats.arrival.observe(arrival);else inc(stats.arrivalGaps);
                // USB-MIDI event packets do not carry a sender timestamp.
                // Never substitute observation arrival for a missing wire interval.
                if(senderTimestamp && haveWire_) {
                    const unsigned wire=(unsigned(m.timestamp)-stamp_)&8191;
                    const bool goodWire=wire!=0 && wire<=100;
                    if(goodWire) stats.wire.observe(wire);else inc(stats.wireGaps);
                    if(goodWire && goodArrival) stats.deviation.observe(arrival>=wire?arrival-wire:wire-arrival);
                }
            }
            stamp_=senderTimestamp?m.timestamp:0;arrival_=arrived;haveClock_=true;haveWire_=senderTimestamp;return;
        }
        const unsigned kind=m.status&0xf0;
        if(kind==0x90 && m.b) inc(stats.noteOn);
        else if(kind==0x80 || (kind==0x90 && !m.b)) inc(stats.noteOff);
        else if(kind==0xb0 && m.a==123) inc(stats.cc123);
    }
    void monitorChange(unsigned clearedVoices){inc(stats.monitorChanges);add(stats.monitorMutedVoices,clearedVoices);}
    void panic(unsigned keys,unsigned voices){inc(stats.panics);add(stats.clearedKeys,keys);add(stats.clearedVoices,voices);segment();}
    void timeout(){inc(stats.timeouts);segment();}
    void localStop(){inc(stats.localStops);segment();}
    void conflict(PeerClockConflict reason){stats.lastConflict=reason;}
    void lost(RxFault reason) {
        inc(stats.losses);
        if(reason==RxFault::Malformed) inc(stats.malformed);
        else if(reason==RxFault::Overflow) inc(stats.overflow);
        else if(reason==RxFault::Stale) inc(stats.stale);
        else if(reason==RxFault::Other) inc(stats.otherFaults);
        else if(reason==RxFault::Conflict) inc(stats.conflicts);
        segment();
    }
private:
    uint32_t arrival_=0;unsigned stamp_=0;bool haveClock_=false,haveWire_=false;
    static void inc(uint32_t& n){if(n!=UINT32_MAX) ++n;}
    static void add(uint32_t& n,unsigned value){if(UINT32_MAX-n<value)n=UINT32_MAX;else n+=value;}
    void segment(){haveClock_=haveWire_=false;}
};
struct ClockState {uint32_t tick=0;bool active=false;bool paused=false;};
struct ClockEvent {uint32_t milliseconds=0;uint8_t status=0,a=0,b=0;};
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
// Display only; zero is an unqualified estimate, never a playable tempo.
inline void formatFollowerBpm(unsigned bpm,char (&out)[4]) {
    if(bpm<40||bpm>240){out[0]='-';out[1]='-';out[2]=0;return;}
    unsigned i=0;if(bpm>=100)out[i++]=char('0'+bpm/100);
    out[i++]=char('0'+bpm/10%10);out[i++]=char('0'+bpm%10);out[i]=0;
}
// Audio-owner-only follower. FA arms a fresh start, first F8 triggers
// the first downbeat; every subsequent six F8 advance one sixteenth.
// FC holds phase, FB arms resume; idle/timeout F8 cannot restart.
class Follower {
public:
    enum class State:uint8_t {Idle,Armed,Running,Paused,Resume};
    State state() const {return state_;}
    unsigned estimatedBpm() const {return bpm_;}
    template<class Engine> void connect(Engine& engine) {
        engine.midiFollowerMode(true);state_=State::Idle;resetEstimate();
    }
    template<class Engine> void disconnect(Engine& engine) {
        engine.midiFollowerMode(false);state_=State::Idle;resetEstimate();
    }
    template<class Engine> void localStop(Engine& engine) {
        engine.midiFollowerReset();state_=State::Idle;resetEstimate();
    }
    template<class Engine> void receive(Message m,uint32_t now,Engine& engine,bool senderTimestamp=true) {
        if(m.status==start) {
            engine.midiFollowerReset();state_=State::Armed;last_=now;resetEstimate();return;
        }
        if(m.status==stop) {
            if(state_==State::Running || state_==State::Resume) {
                engine.midiFollowerPause();state_=State::Paused;
            } else if(state_==State::Armed) {engine.midiFollowerReset();state_=State::Idle;}
            return;
        }
        if(m.status==resume) {
            if(state_==State::Paused) {state_=State::Resume;last_=now;resetEstimate();}
            return;
        }
        if(m.status!=clock) return;
        if(state_==State::Armed) {engine.midiFollowerFirst();state_=State::Running;}
        else if(state_==State::Resume) {engine.midiFollowerResume();engine.midiFollowerTick();state_=State::Running;}
        else if(state_==State::Running) engine.midiFollowerTick();
        else return;
        const uint32_t previousArrival=last_;last_=now;
        if(haveStamp_ && previousWire_==senderTimestamp) {
            const uint32_t interval=senderTimestamp?(unsigned(m.timestamp)-stamp_)&8191:now-previousArrival;
            // 40..240 BPM with tolerance for integer ms timestamps.
            const bool plausible=interval>=8 && interval<=70;
            const bool discontinuity=plausible && previousInterval_ &&
                (interval>previousInterval_+previousInterval_/2u ||
                 previousInterval_>interval+interval/2u);
            if(plausible && !discontinuity) {
                elapsed_+=interval;
                if(++intervals_==24) {
                    const unsigned measured=(60000+elapsed_/2)/elapsed_;
                    if(measured>=40 && measured<=240) {bpm_=measured;engine.midiFollowerTempo(bpm_);}
                    else bpm_=0;
                    intervals_=elapsed_=0;
                }
            } else {
                // The pulse was accepted above; only the estimate is
                // invalidated. A doubled interval can be a missing pulse,
                // not a new tempo. Never infer a replacement pulse.
                intervals_=elapsed_=bpm_=0;
            }
            previousInterval_=plausible?uint8_t(interval):0;
        }
        else {intervals_=elapsed_=bpm_=0;previousInterval_=0;}
        stamp_=senderTimestamp?m.timestamp:0;haveStamp_=true;previousWire_=senderTimestamp;
    }
    template<class Engine> bool timeout(uint32_t now,Engine& engine) {
        if((state_==State::Running || state_==State::Armed || state_==State::Resume) && now-last_>=500) {
            localStop(engine);return true;
        }
        return false;
    }
private:
    State state_=State::Idle;
    uint32_t last_=0;
    unsigned stamp_=0,elapsed_=0,intervals_=0,bpm_=0;
    bool haveStamp_=false,previousWire_=true;
    uint8_t previousInterval_=0;
    void resetEstimate(){stamp_=elapsed_=intervals_=bpm_=0;previousInterval_=0;haveStamp_=false;previousWire_=true;}
};
} // namespace seed::ble_midi
