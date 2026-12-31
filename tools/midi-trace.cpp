// Host-only, bounded actual Player/Terminal MIDI event fixture.
// No audio files, radio, or external musical material.
#include "../firmware/src/library.h"
#include "../firmware/src/ble_midi.h"
#include "../firmware/src/usb_midi_transport.h"
#include <cstdio>
#include <cstring>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using namespace seed::ble_midi;
constexpr unsigned rate=22050,maxFrames=176400,maxEvents=32768;
struct Options {
    unsigned frames=0,pause=0,resume=0,smfBpm=0;
    uint32_t anchor=0;
    uint16_t lanes=mdmaLaneMask;
    bool notes=true,stopAtEnd=false,blePackets=false,usbPackets=false;
};
int usage() {
    std::fputs("Usage: midi-trace 'LOCAL SEQUENCER COMMAND' FRAMES [--lanes 1245 | --clock-only]\n"
               "                   [--pause FRAME --resume FRAME] [--stop]\n"
               "                   [--anchor-ms UINT32] [--ble-packets | --usb-packets | --smf BPM]\n"
               "  FRAMES: 1..176400 at 22050 Hz; --stop explicitly stops at final frame.\n"
               "  CSV, BLE/USB packet manifest, or binary SMF0 to stdout; summary to stderr.\n"
               "  --smf BPM: 40..240, requires --stop and note lanes, no anchor/packet format.\n",stderr);
    return 1;
}
bool number(const char* text,unsigned max,unsigned& v) {
    if(!text || !*text) return false;
    unsigned n=0;
    for(;*text;++text) {
        if(*text<'0'||*text>'9') return false;
        const unsigned digit=unsigned(*text-'0');
        if(n>max/10 || (n==max/10 && digit>max%10)) return false;
        n=n*10+digit;
    }
    v=n;return true;
}
bool parse(int argc,char** argv,Options& o) {
    if(argc<3 || !*argv[1] || std::strlen(argv[1])>=seed::lineCapacity ||
       !number(argv[2],maxFrames,o.frames) || !o.frames) return false;
    bool laneOption=false,clockOnly=false,anchorOption=false;
    for(int i=3;i<argc;++i) {
        if(!std::strcmp(argv[i],"--lanes")) {
            if(laneOption || clockOnly || ++i==argc || !parseMdmaLanes(argv[i],o.lanes)) return false;
            laneOption=true;
        } else if(!std::strcmp(argv[i],"--clock-only")) {
            if(laneOption || clockOnly) return false;
            clockOnly=true;o.notes=false;
        } else if(!std::strcmp(argv[i],"--pause")) {
            if(o.pause || ++i==argc || !number(argv[i],o.frames,o.pause) || !o.pause) return false;
        } else if(!std::strcmp(argv[i],"--resume")) {
            if(o.resume || ++i==argc || !number(argv[i],o.frames,o.resume) || !o.resume) return false;
        } else if(!std::strcmp(argv[i],"--stop")) {
            if(o.stopAtEnd) return false;
            o.stopAtEnd=true;
        } else if(!std::strcmp(argv[i],"--anchor-ms")) {
            unsigned value=0;
            if(anchorOption || ++i==argc || !number(argv[i],UINT32_MAX,value)) return false;
            anchorOption=true;o.anchor=uint32_t(value);
        } else if(!std::strcmp(argv[i],"--ble-packets")) {
            if(o.blePackets || o.usbPackets) return false;
            o.blePackets=true;
        } else if(!std::strcmp(argv[i],"--usb-packets")) {
            if(o.usbPackets || o.blePackets) return false;
            o.usbPackets=true;
        } else if(!std::strcmp(argv[i],"--smf")) {
            if(o.smfBpm || ++i==argc || !number(argv[i],240,o.smfBpm) || o.smfBpm<40) return false;
        } else return false;
    }
    if(o.smfBpm && (!o.stopAtEnd || !o.notes || anchorOption || o.blePackets || o.usbPackets)) return false;
    return (!o.pause && !o.resume) || (o.pause && o.pause<o.resume && o.resume<o.frames);
}
struct Event {unsigned frame;uint32_t due;uint8_t status,a,b;};
struct PacketRow {unsigned firstFrame,lastFrame,count;uint32_t due;Packet packet;};
// Offline exact same-time grouping as BLE UI, using shared 20-byte Packet
// and atomic decoder. Full manifest is validated before any output.
bool packetize(const std::vector<Event>& events,std::vector<PacketRow>& rows) {
    unsigned pos=0;
    while(pos<events.size()) {
        if(rows.size()==maxEvents) return false; // never more packets than events
        const unsigned first=pos;
        const auto due=events[pos].due;
        PacketRow row{events[pos].frame,events[pos].frame,0,due,{}};
        while(pos<events.size() && events[pos].due==due) {
            const auto& event=events[pos];
            if(!row.packet.append({uint16_t(due&8191),event.status,event.a,event.b})) break;
            row.lastFrame=event.frame;++row.count;++pos;
        }
        if(!row.count || row.packet.size>20) return false;
        Batch decoded{};
        if(!decode(row.packet.bytes,row.packet.size,decoded) || decoded.count!=row.count) return false;
        for(unsigned i=0;i<row.count;++i) {
            const auto& event=events[first+i];
            const auto m=decoded.events[i];
            if(m.timestamp!=(due&8191) || m.status!=event.status || m.a!=event.a || m.b!=event.b) return false;
        }
        rows.push_back(row);
    }
    return true;
}
// Standard MIDI File type 0, one track, explicit fixed tempo. Musical
// events preserve the actual source channels, pitches, gates and order;
// realtime transport is represented only by the original frame spacing.
constexpr unsigned smfPpqn=960;
constexpr size_t maxSmfBytes=14+8+7+maxEvents*7+7;
using Bytes=std::vector<uint8_t>;
void bigEndian(Bytes& bytes,uint32_t n,unsigned width) {
    while(width) {--width;bytes.push_back(uint8_t(n>>(width*8)));}
}
bool vlq(Bytes& bytes,uint32_t n) {
    if(n>0x0fffffffu) return false;
    uint8_t reverse[4]{};unsigned count=0;
    do {reverse[count++]=uint8_t(n&127);n>>=7;} while(n);
    while(count) {--count;bytes.push_back(uint8_t(reverse[count]|(count?0x80:0)));}
    return true;
}
uint32_t smfTick(unsigned frame,unsigned tempoUs) {
    const uint64_t denominator=uint64_t(rate)*tempoUs;
    return uint32_t((uint64_t(frame)*smfPpqn*1000000u+denominator/2)/denominator);
}
bool makeSmf(const std::vector<Event>& events,unsigned frames,unsigned bpm,Bytes& file) {
    if(!bpm || frames>maxFrames || events.size()>maxEvents) return false;
    const unsigned tempoUs=(60000000u+bpm/2)/bpm;
    Bytes track{0,0xff,0x51,3};bigEndian(track,tempoUs,3);
    uint32_t previous=0;unsigned notes=0;Keys keys;
    for(const auto& event:events) {
        const unsigned kind=event.status&0xf0,ch=event.status&15;
        if(kind!=0x80 && kind!=0x90) continue;
        if(event.frame>frames || event.a>127 || event.b>127) return false;
        const bool on=kind==0x90 && event.b;
        if(keys.held(ch,event.a)==on) return false;
        keys.apply({0,event.status,event.a,event.b});
        const auto tick=smfTick(event.frame,tempoUs);
        if(tick<previous || !vlq(track,tick-previous)) return false;
        track.insert(track.end(),{event.status,event.a,event.b});previous=tick;++notes;
    }
    const auto end=smfTick(frames,tempoUs);
    if(!notes || keys.count() || end<previous || !vlq(track,end-previous)) return false;
    track.insert(track.end(),{0xff,0x2f,0});
    if(track.size()+22>maxSmfBytes) return false;
    file={'M','T','h','d',0,0,0,6,0,0,0,1};
    bigEndian(file,smfPpqn,2);
    file.insert(file.end(),{'M','T','r','k'});bigEndian(file,uint32_t(track.size()),4);
    file.insert(file.end(),track.begin(),track.end());
    return true;
}
bool writeSmf(const Bytes& bytes) {
#ifdef _WIN32
    if(_setmode(_fileno(stdout),_O_BINARY)==-1) return false;
#endif
    return std::fwrite(bytes.data(),1,bytes.size(),stdout)==bytes.size() && std::fflush(stdout)==0;
}
struct Trace {
    std::vector<Event> events;
    Keys wire;
    unsigned clocks=0,starts=0,continues=0,stops=0,ons=0,offs=0;
    uint32_t pcm=2166136261u;
    bool append(unsigned frame,ClockEvent m) {
        if(events.size()==maxEvents || (!events.empty() &&
           (frame<events.back().frame || int32_t(m.milliseconds-events.back().due)<0))) return false;
        const unsigned kind=m.status&0xf0,ch=m.status&15;
        if(m.a>127 || m.b>127) return false;
        if(kind==0x90 && m.b) {
            if(wire.held(ch,m.a)) return false;
            ++ons;
        } else if(kind==0x80 || (kind==0x90&&!m.b)) {
            if(!wire.held(ch,m.a)) return false;
            ++offs;
        } else if(m.status==clock) ++clocks;
        else if(m.status==start) ++starts;
        else if(m.status==resume) ++continues;
        else if(m.status==stop) ++stops;
        else return false;
        wire.apply({0,m.status,m.a,m.b});
        events.push_back({frame,m.milliseconds,m.status,m.a,m.b});return true;
    }
    void sample(int16_t sample) {pcm=(pcm^uint16_t(sample))*16777619u;}
};
int run(const char* command,const Options& options) {
    seed::Terminal engine(rate);seed::Player player;
    if(!engine.midiLocalNotesSet(options.notes,options.lanes)) return 1;
    Leader leader;leader.setLink(1,engine.midiClockState());
    RenderTimeline timeline;timeline.reset(options.anchor);
    Trace trace;trace.events.reserve(1024);
    bool ok=true;
    auto observe=[&](ClockState state,unsigned frame,unsigned offset,bool restart) {
        if(!ok) return;
        const auto due=timeline.stamp(offset,rate);
        leader.observe(state,due,restart,[&](ClockEvent event){return trace.append(frame,event);});
        ok=!leader.fault() && engine.midiLocalNotesDrain([&](Message m){return trace.append(frame,{due,m.status,m.a,m.b});});
    };
    const auto reply=player.submit(engine,command);
    if(!engine.midiClockState().active ||
       (reply!=seed::Reply::Started && reply!=seed::Reply::PresetStarted && reply!=seed::Reply::Resumed)) {
        std::fputs("Command must start a local sequencer. No trace emitted.\n",stderr);return 1;
    }
    observe(engine.midiClockState(),0,0,reply==seed::Reply::PresetStarted);
    for(unsigned frame=0;frame<options.frames && ok;++frame) {
        if(frame && (frame==options.pause || frame==options.resume)) {
            const bool pause=frame==options.pause;
            if(player.submit(engine,pause?"pause":"play")!=(pause?seed::Reply::Paused:seed::Reply::Resumed)) {
                std::fputs("Transport fixture rejected. No trace emitted.\n",stderr);return 1;
            }
            engine.midiLocalNotesReconcile();observe(engine.midiClockState(),frame,0,false);
        }
        int16_t sample[1]{};
        player.prepare(engine);
        player.renderObserved(engine,sample,[&](ClockState state,unsigned pos,bool restart) {
            observe(state,frame+pos,pos,restart);
        });
        trace.sample(sample[0]);timeline.advance(1,rate);
    }
    if(ok && options.stopAtEnd) {
        if(player.submit(engine,"stop")!=seed::Reply::Stopped) return 1;
        engine.midiLocalNotesReconcile();observe(engine.midiClockState(),options.frames,0,false);
        if(trace.wire.count()) ok=false;
    }
    if(!ok) {std::fputs("MIDI event/ownership bound violated. No trace emitted.\n",stderr);return 1;}
    std::vector<PacketRow> packets;
    std::vector<seed::usb_midi::Packet> usbPackets;
    Bytes smf;
    if(options.smfBpm) {
        if(!makeSmf(trace.events,options.frames,options.smfBpm,smf)) {
            std::fputs("SMF requires a bounded stopped note trace. No file emitted.\n",stderr);return 1;
        }
        if(!writeSmf(smf)) {std::fputs("SMF output failed.\n",stderr);return 1;}
    } else if(options.blePackets) {
        if(!packetize(trace.events,packets)) {std::fputs("BLE codec roundtrip/bound failed. No trace emitted.\n",stderr);return 1;}
        std::puts("first_frame,last_frame,due_ms,event_count,packet_hex");
        for(const auto& row:packets) {
            std::printf("%u,%u,%u,%u,",row.firstFrame,row.lastFrame,unsigned(row.due),row.count);
            for(unsigned i=0;i<row.packet.size;++i) std::printf("%02x",unsigned(row.packet.bytes[i]));
            std::putchar('\n');
        }
    } else if(options.usbPackets) {
        // Validate all events before emitting any CSV, using the native USB codec.
        usbPackets.reserve(trace.events.size());
        for(const auto& event:trace.events) {
            seed::usb_midi::Packet packet{};seed::usb_midi::Message decoded{};
            if(!seed::usb_midi::encode({event.status,event.a,event.b},packet) ||
               !seed::usb_midi::decode(packet,decoded) || decoded.status!=event.status ||
               decoded.data1!=event.a || decoded.data2!=event.b) {
                std::fputs("USB MIDI packet codec rejected fixture. No trace emitted.\n",stderr);return 1;
            }
            usbPackets.push_back(packet);
        }
        std::puts("frame,due_ms,cable,cin,header,status,data1,data2");
        for(size_t i=0;i<usbPackets.size();++i) {
            const auto& event=trace.events[i];const auto& p=usbPackets[i];
            std::printf("%u,%u,%u,%u,%u,%u,%u,%u\n",event.frame,unsigned(event.due),
                        unsigned(p.header>>4),unsigned(p.header&15),unsigned(p.header),
                        unsigned(p.status),unsigned(p.data1),unsigned(p.data2));
        }
    } else {
        std::puts("frame,due_ms,status,channel,data1,data2");
        for(const auto& event:trace.events)
            std::printf("%u,%u,%u,%u,%u,%u\n",event.frame,unsigned(event.due),unsigned(event.status),
                        event.status<0xf0?unsigned(event.status&15)+1:0u,unsigned(event.a),unsigned(event.b));
    }
    char lanes[5]{};formatMdmaLanes(options.lanes,lanes);
    std::fprintf(stderr,"trace: frames=%u rate=%u events=%zu clocks=%u starts=%u continues=%u stops=%u "
                        "note_on=%u note_off=%u held=%u pcm=%08x lanes=%s stop_at_end=%u anchor_ms=%u format=%s packets=%zu",
                 options.frames,rate,trace.events.size(),trace.clocks,trace.starts,trace.continues,trace.stops,
                 trace.ons,trace.offs,trace.wire.count(),unsigned(trace.pcm),options.notes?lanes:"off",options.stopAtEnd?1u:0u,
                 unsigned(options.anchor),options.smfBpm?"smf":options.blePackets?"ble":options.usbPackets?"usb":"csv",options.usbPackets?usbPackets.size():packets.size());
    if(options.smfBpm) std::fprintf(stderr," smf_bpm=%u smf_ppqn=%u smf_bytes=%zu",options.smfBpm,smfPpqn,smf.size());
    std::fputc('\n',stderr);
    return 0;
}
}
int main(int argc,char** argv){Options options;return parse(argc,argv,options)?run(argv[1],options):usage();}
