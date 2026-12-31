#include "../firmware/src/native_fifo.h"
#include "../firmware/src/visuals.h"
#include "../firmware/src/splash.h"
#include "../firmware/src/console_guide.h"
#include "../firmware/src/mixer_rows.h"
#include "../firmware/src/command_help.h"
#include "../tools/set-rehearsal.h"
#include "../tools/smf.h"
#include "../tools/sha256.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <utility>

namespace {
using namespace seed;
constexpr unsigned rate = 22050;

void hostSha256() {
    // Independently generated hashlib SHA-256 vectors, including both
    // padding edges and the maximum bounded Session record.
    const unsigned lengths[]={0,1,55,56,63,64,65,12288};
    const char* expected[]={
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        "6e340b9cffb37a989ca544e6bb780a2c78901d3fb33738768511a30617afa01d",
        "463eb28e72f82e0a96c0a4cc53690c571281131f672aa229e0d45ae59b598b59",
        "da2ae4d6b36748f2a318f23e7ab1dfdf45acdc9d049bd80e59de82a60895f562",
        "29af2686fd53374a36b0846694cc342177e428d1647515f078784d69cdb9e488",
        "fdeab9acf3710362bd2658cdc9a29e8f9c757fcf9811603a8c447cd1d9151108",
        "4bfd2c8b6f1eec7a2afeb48b934ee4b2694182027e6d0fc075074f2fabb31781",
        "2ffe74f47a7bb7350e913f6b9259080cbe3cee97b2d313d5e2fe2942108d98e9"};
    std::array<uint8_t,seed::Session::capacity> bytes{};
    for(unsigned i=0;i<bytes.size();++i) bytes[i]=uint8_t(i%251);
    for(unsigned i=0;i<sizeof lengths/sizeof *lengths;++i)
        assert(!std::strcmp(host_sha256::digest(bytes.data(),lengths[i]).data(),expected[i]));
    std::puts("Host SHA-256: independent empty/padding-edge/max Session vectors exact.");
}

Session save(Terminal& engine) {
    Session out;
    Hotkeys keys;
    out.packKeys(keys);
    assert(out.save(engine));
    return out;
}
struct SplashCanvas {
    const char* lines[3]{};
    int x = 0, y = 0, size = 0, bottom = 0;
    unsigned labels = 0;
    void fillScreen(unsigned) {}
    void drawFastHLine(int, int, int, unsigned) {}
    void fillCircle(int, int, int, unsigned) {}
    void fillRect(int, int, int, int, unsigned) {}
    void fillTriangle(int, int, int, int, int, int, unsigned) {}
    void drawLine(int, int, int, int, unsigned) {}
    void setTextColor(unsigned) {}
    void setTextSize(int value) { size = value; }
    void setCursor(int left, int top) { x = left; y = top; }
    void print(const char* text) {
        assert(labels < 3 && size > 0);
        // The default LCD bitmap font advances 6x8 pixels at 1×.
        assert(x >= 0 && x + static_cast<int>(std::strlen(text)) * 6 * size <= 236);
        assert(y >= bottom && y + 8 * size <= 135);
        bottom = y + 8 * size;
        lines[labels++] = text;
    }
};

void startup() {
    Splash boot;
    constexpr uint32_t start = UINT32_MAX - 200;
    assert(boot.advance(start, false) == 0);
    assert(boot.advance(start + 39, false) == Splash::hold);
    assert(boot.advance(start + 40, false) == 1);
    assert(boot.advance(start + 473, false) == 11);
    assert(boot.advance(start + 480, false) == 12);
    assert(boot.advance(start + 959, false) == Splash::hold);
    assert(boot.advance(start + 960, false) == Splash::finished);
    assert(boot.advance(start, false) == Splash::finished);
    for (int frame = 0; frame <= 12; ++frame) {
        SplashCanvas canvas;
        Splash::draw(canvas, frame);
        assert(canvas.labels == (frame < 7 ? 1u : frame < 9 ? 2u : 3u));
        assert(!std::strcmp(canvas.lines[0], "littleseed"));
        if (frame >= 7) assert(!std::strcmp(canvas.lines[1], "it's just a little seed."));
        if (frame >= 9) assert(!std::strcmp(canvas.lines[2], "by mdmarinato"));
    }
    for (unsigned ms : {0u, 160u, 700u}) {
        Splash skipped;
        if (ms) skipped.advance(0, false);
        assert(skipped.advance(ms, true) == Splash::finished);
        assert(skipped.advance(ms + 1, false) == Splash::finished);
    }
}
void library() {
    Terminal t(rate);
    Player player;
    std::set<unsigned> hashes;
    std::ofstream records("build/library.bin",std::ios::binary);
    for (const auto& bank : collections) for (unsigned i=0; i<bank.count; ++i) {
        const unsigned id = bank.offset+i;
        const auto& scene = scenes[id];
        char launch[32];
        std::snprintf(launch,sizeof launch,"%s %c%u",bank.command,'a'+i/8,i%8+1);
        assert(player.submit(t,launch) == Reply::PresetStarted);
        assert(player.current == id && t.status().running && scene.bpm == t.status().bpm);
        auto slot = save(t);
        assert(slot.size == scene.size && !std::memcmp(scene.data,slot.bytes,slot.size));
        records.put(scene.size & 255).put(scene.size >> 8).put(scene.bars);
        records.write(scene.data,scene.size);
        unsigned hash = 2166136261u;
        float peak = 0;
        const unsigned frames = scene.bars * rate * 240 / scene.bpm;
        for (unsigned j=0; j<frames; ++j) {
            float sample = t.sample();
            assert(std::isfinite(sample) && std::abs(sample) <= 1);
            peak = std::max(peak,std::abs(sample));
            hash = (hash ^ unsigned(32767 + sample*32767)) * 16777619u;
        }
        assert(peak > 0.02f);
        if (i%2) assert(!hashes.count(hash));
        else hashes.clear();
        hashes.insert(hash);
    }
    assert(records);
    std::puts("Library: 104 editable scenes, all 52 mono A/B renders differ.");
}
void factorySongRecipes() {
    using Song = seed::SongRecipe;
    unsigned slot = 0;
    const char* recipe = nullptr;
    assert(Song::request("song save  4 study A7 A8", slot, recipe) == Song::Operation::Save);
    assert(slot == 4 && !std::strcmp(recipe, "study A7 A8"));
    uint8_t record[Song::recordCapacity]{};
    const auto size = Song::pack(recipe, record);
    assert(size);
    assert(Song::request("song play 4 ", slot, recipe) == Song::Operation::Play && slot == 4);
    assert(Song::request("song show  4 ", slot, recipe) == Song::Operation::Show && slot == 4);
    assert(!*recipe);
    for (auto text : {"song show", "song show 0", "song show 5", "song show 11",
                      "song show 1 genre A1", "song show 1; stop", "song", "song save 1", "song play 10", "song play 1 kick1 mute",
                      "song play 0", "song play 5", "song save 3B", "song delete 2"}) {
        assert(Song::request(text, slot, recipe) == Song::Operation::Invalid);
    }

    uint8_t unused[Song::recordCapacity]{};
    for (auto bad : {"alien A1", "study A7 H8", "cross B5", "genre A1; kick1 mute", "genre A1x"})
        assert(!Song::pack(bad, unused));
    std::string longest = "genre";
    for (unsigned i = 0; i < 64; ++i) longest += " A1";
    assert(Song::pack(longest.c_str(), unused) && !Song::pack((longest + " A1").c_str(), unused));
    assert(Song::pack("cross", unused));

    Terminal terminal(rate);
    Player player;
    assert(player.submit(terminal, "chain genre A1 A2") == Reply::PresetStarted);
    player.prepare(terminal);
    const auto initial = terminal.status();
    char command[lineCapacity];
    // Only a successfully recovered chain command may reach the transport.
    assert(!Song::open(record, 0, command));
    assert(!Song::open(record, size - 1, command));
    record[1] ^= 0x20;
    assert(!Song::open(record, size, command));
    record[1] ^= 0x20;
    assert(Song::open(record, size, command) && !std::strcmp(command, "chain study A7 A8"));
    // A successful UI preview displays only the recipe after the validated
    // command prefix, without passing the command to Player::submit.
    assert(!std::strcmp(command + Song::prefixSize, "study A7 A8"));
    assert(player.current == 0 && terminal.status().running && terminal.status().bpm == initial.bpm);
    int16_t block[256];
    player.render(terminal, block);
    assert(std::any_of(std::begin(block), std::end(block), [](auto sample) { return sample != 0; }));
    assert(player.current == 0 && terminal.status().running);
    assert(player.submit(terminal, command) == Reply::PresetStarted);
    assert(player.current == 66 && terminal.status().running);

    char top[lineCapacity] = "son";
    assert(completeCommand(top) && !std::strcmp(top, "song "));
    char sub[lineCapacity] = "song pl";
    assert(completeCommand(sub) && !std::strcmp(sub, "song play "));
    char show[lineCapacity] = "song sh";
    assert(completeCommand(show) && !std::strcmp(show, "song show "));
    char bank[lineCapacity] = "song save 1 ge";
    assert(completeCommand(bank) && !std::strcmp(bank, "song save 1 genre "));
    std::puts("Native song recipes: validated separate records, read-only preview, and playback admission.");
}


void immutableSetRehearsal() {
    set_rehearsal::Slots slots{};
    Terminal mix(rate);
    assert(mix.submit("tempo 137; kick1 808 house1")==Reply::Started);
    assert(mix.submit("stop")==Reply::Stopped);
    slots[0]=save(mix);slots[1]=slots[0];
    set_rehearsal::Plan plan;
    using Result=set_rehearsal::Result;
    assert(plan.prepare("mix1:1 studyA7:1",slots)==Result::Ok && plan.count()==2);
    const auto oldDigest=plan.entry(0).digest;
    set_rehearsal::Render before{},after{};
    assert(plan.rehearse(before));
    unsigned written=0;
    assert(!plan.render(after,[&](int16_t){return ++written<17;}));
    assert(written==17 && after.pcm==2166136261u); // failed sink never publishes result
    unsigned observed=0;
    assert(!plan.renderMidi(after,[](unsigned,unsigned){return true;},
                            [&](unsigned,seed::ble_midi::Message){return ++observed<3;}));
    assert(observed==3 && after.pcm==2166136261u); // note sink bound discards result
    // Second incoming snapshot is malformed. Preflight must not commit
    // any part of the candidate, including the first valid source.
    slots[1].bytes[slots[1].size-1]^=1;
    assert(plan.prepare("studyA8:1 mix2:1",slots)==Result::Session);
    assert(plan.count()==2 && plan.entry(0).digest==oldDigest && plan.rehearse(after));
    assert(before.pcm==after.pcm && before.section==after.section);
    // Malformed/oversize and truncated slot descriptors reject without
    // touching plan or attempting unbounded copying.
    slots[1].size=seed::Session::capacity+1;
    assert(plan.prepare("mix2:1",slots)==Result::Session);
    slots[1].size=7;
    assert(plan.prepare("mix2:1",slots)==Result::Session);
    slots[0].bytes[0]^=1; // mutate original source after successful admission
    assert(plan.rehearse(after) && before.pcm==after.pcm && before.section==after.section);
    std::puts("Native host set: snapshot preflight checksum/size faults reject atomically; source mutations cannot change playback.");
}

void boundedSmfWriter() {
    smf::Builder held;
    smf::Bytes out;
    assert(held.tempo(0,120) && held.note(0,0x90,36,100));
    assert(!held.tempo(100,90)); // no scene tempo across unresolved note
    assert(!held.finish(100,out) && out.empty());
    smf::Builder realtime;
    assert(realtime.tempo(0,120) && !realtime.note(0,0xf8,0,0));
    assert(!realtime.finish(1,out) && out.empty());
    smf::Builder maximum,overflow;
    assert(maximum.tempo(0,120) && overflow.tempo(0,120));
    for(unsigned i=0;i<smf::maxNotes;++i) {
        const bool on=i%2==0;
        assert(maximum.note(i,uint8_t(on?0x90:0x80),36,uint8_t(on?100:0)));
        assert(overflow.note(i,uint8_t(on?0x90:0x80),36,uint8_t(on?100:0)));
    }
    assert(maximum.finish(smf::maxNotes,out) && out.size()<=smf::maxBytes);
    assert(!overflow.note(smf::maxNotes,0x90,36,100));
    smf::Bytes rejected;
    assert(!overflow.finish(smf::maxNotes,rejected) && rejected.empty());
    std::puts("Native SMF: note-event cap, tempo-boundary ledger and realtime rejection fail closed.");
}

void originalExerciseRecall() {
    // Real legacy identifiers now select original exercise material. Check
    // both v2 and a synthetic v1 record without old transcribed music.
    for(const char* command:{"lead(subculture)","lead(subculture_alt)","bass(303,subculture)","pad(subculture)"}) {
        Terminal source(rate),loaded(rate);
        assert(source.submit(command)==Reply::Started);
        assert(source.submit("stop")==Reply::Stopped);
        const auto record=save(source);
        assert(Session::loadBytes(loaded,record.bytes,record.size));
        const auto again=save(loaded);
        assert(record.size==again.size && !std::memcmp(record.bytes,again.bytes,record.size));
        // No v2 edits: remove only the known default studio tail and
        // recompute the v1 checksum from this locally created exercise.
        Session v1=record;
        constexpr unsigned tail=BusCount+mixerChannels*(Tune+8)+1;
        assert(v1.size>tail+4);v1.size-=tail;v1.bytes[3]=1;
        uint32_t hash=2166136261u;
        for(unsigned i=0;i<v1.size-4;++i) hash=(hash^v1.bytes[i])*16777619u;
        for(unsigned i=0;i<4;++i) v1.bytes[v1.size-4+i]=uint8_t(hash>>(8*i));
        Terminal old(rate);
        assert(Session::loadBytes(old,v1.bytes,v1.size));
        assert(source.submit("play")==Reply::Resumed && loaded.submit("play")==Reply::Resumed &&
               old.submit("play")==Reply::Resumed);
        for(unsigned i=0;i<8192;++i) {
            const auto pcm=source.sample();
            assert(pcm==loaded.sample() && pcm==old.sample());
        }
    }
    std::puts("Original exercises: legacy pattern IDs, exact v2 recall and equivalent synthetic v1 playback.");
}
void savedSlotInfo() {
    using R=Session::InfoResult;
    auto digest=[](const uint8_t* data,unsigned size) {
        uint32_t hash=2166136261u;
        for(unsigned i=0;i<size;++i) hash=(hash^data[i])*16777619u;
        return hash;
    };
    auto rehash=[&](Session& record) {
        const auto sum=digest(record.bytes,record.size-4);
        for(unsigned i=0;i<4;++i) record.bytes[record.size-4+i]=uint8_t(sum>>(i*8));
    };
    Terminal source(rate),live(rate),control(rate);
    assert(source.submit("tempo 137; kick1 808 house1")==Reply::Started);
    assert(source.submit("stop")==Reply::Stopped);
    Hotkeys keys;
    Session record;
    record.packKeys(keys);
    const unsigned bpmOffset=record.size;
    assert(record.save(source));
    assert(live.submit("preset acid")==Reply::PresetStarted && control.submit("preset acid")==Reply::PresetStarted);
    Session::Info info{};
    info.bytes=99;info.sourceHash=0x12345678;
    const auto inspect=NativeEvent::session(NativeEvent::Kind::SessionInspect);
    assert(inspect.serviceSessionInfo(live,record,info)==R::RequireStop && info.bytes==99 && info.sourceHash==0x12345678);
    assert(live.submit("pause")==Reply::Paused);
    assert(inspect.serviceSessionInfo(live,record,info)==R::RequireStop && info.bytes==99);
    assert(live.submit("stop")==Reply::Stopped && control.submit("stop")==Reply::Stopped);
    const auto before=save(live);
    assert(inspect.serviceSessionInfo(live,record,info)==R::Ok);
    assert(info.bytes==record.size && info.version==2 && info.bpm==137 && info.tracks==1 &&
           !info.sampleReference && info.sourceHash==digest(record.bytes,record.size));
    const auto savedInfo=info;
    auto unchanged=[&] {
        const auto now=save(live);
        assert(before.size==now.size && !std::memcmp(before.bytes,now.bytes,before.size));
        assert(live.status().stopped && live.status().bpm==136);
    };
    unchanged();
    // UI saw stopped/empty after owner popped Play, before owner applied it.
    // Rehearse the actual typed FIFO and Player path, not a second validator.
    NativeQueue<2> fifo;
    NativeEvent play{},event{};
    Player player;
    SessionInfoForeground foreground;
    bool uiBusy=false;
    const char* feedback="Checking slot...";
    assert(NativeEvent::console(play,"play") && fifo.push(play) && fifo.pop(event));
    assert(fifo.empty() && live.status().stopped);
    assert(fifo.push(inspect));
    foreground.admit();
    assert(player.submit(live,event.line)==Reply::Resumed && live.status().running);
    assert(fifo.pop(event) && event.serviceSessionInfo(live,record,info)==R::RequireStop);
    // Foreground refusal is visible when no newer intent intervenes.
    assert(foreground.complete("Stop before slot info",uiBusy,feedback));
    assert(!uiBusy && !std::strcmp(feedback,"Stop before slot info"));
    assert(player.submit(live,"stop")==Reply::Stopped);
    unchanged();

    // Owner ACK is ready, but UI loop already missed the receive and the
    // next deliberate Stop is rejected by a full queue. Still release the
    // inspect loan on ACK; do not clear the newer busy/status.
    assert(fifo.push(inspect));
    foreground.admit();
    assert(fifo.pop(event) && event.serviceSessionInfo(live,record,info)==R::Ok);
    assert(fifo.push(play) && fifo.push(play));
    foreground.dismiss();
    NativeEvent stop{};
    assert(NativeEvent::console(stop,"stop") && !fifo.push(stop));
    uiBusy=true;feedback="Newer Stop busy";
    assert(!foreground.complete("Slot ready",uiBusy,feedback));
    assert(uiBusy && !std::strcmp(feedback,"Newer Stop busy"));
    assert(!foreground.complete("Unexpected ACK",uiBusy,feedback));
    assert(uiBusy && !std::strcmp(feedback,"Newer Stop busy"));
    while(fifo.pop(event)) {}
    // A fresh inspect may use the returned loan and display its own ACK.
    assert(fifo.push(inspect));foreground.admit();
    assert(fifo.pop(event) && event.serviceSessionInfo(live,record,info)==R::Ok);
    assert(foreground.complete("Fresh slot ready",uiBusy,feedback));
    assert(!uiBusy && !std::strcmp(feedback,"Fresh slot ready"));
    unchanged();
    // Wrong owner event, checksum, truncated, structurally invalid record
    // with recomputed checksum all leave output and actual mix unchanged.
    assert(NativeEvent::session(NativeEvent::Kind::Load).serviceSessionInfo(live,record,info)==R::Invalid);
    Session bad=record;bad.bytes[bad.size-1]^=1;
    assert(inspect.serviceSessionInfo(live,bad,info)==R::Invalid);
    bad=record;bad.size=7;
    assert(inspect.serviceSessionInfo(live,bad,info)==R::Invalid);
    bad=record;bad.bytes[bpmOffset]=0;rehash(bad);
    assert(inspect.serviceSessionInfo(live,bad,info)==R::Invalid);
    assert(info.sourceHash==savedInfo.sourceHash && info.bpm==savedInfo.bpm && info.bytes==savedInfo.bytes);
    unchanged();
    // Reconstruct a minimal v1-compatible saved record from a v2 fixture
    // with no optional studio edits; same bindings/settings, no v2 tail.
    assert(source.studio().count==0);
    for(const auto& lane:source.studio().lanes) for(const auto& step:lane.steps) assert(!step.edited());
    Session v1=record;
    constexpr unsigned v2Tail=BusCount+mixerChannels*(Tune+8)+1;
    assert(v1.size>v2Tail+4);v1.size-=v2Tail;v1.bytes[3]=1;rehash(v1);
    assert(inspect.serviceSessionInfo(live,v1,info)==R::Ok && info.version==1 && info.bpm==137 &&
           info.tracks==1 && !info.sampleReference);
    unchanged();
    assert(source.submit("patch 1 osc 6")==Reply::Updated);
    const auto sample=save(source);
    assert(inspect.serviceSessionInfo(live,sample,info)==R::Ok && info.sampleReference);
    assert(source.submit("patch 1 osc 0")==Reply::Updated && source.submit("lock 1 1 osc 7")==Reply::Updated);
    const auto lock=save(source);
    assert(inspect.serviceSessionInfo(live,lock,info)==R::Ok && info.sampleReference);
    assert(source.submit("preset empty")==Reply::SessionReset);
    assert(source.submit("stop")==Reply::Stopped);
    const auto empty=save(source);
    assert(inspect.serviceSessionInfo(live,empty,info)==R::Ok && !info.tracks && !info.sampleReference);
    unchanged();
    assert(live.submit("play")==Reply::Resumed && control.submit("play")==Reply::Resumed);
    for(unsigned i=0;i<8192;++i) assert(live.sample()==control.sample());
    std::puts("Saved slot info: full v1/v2 validation, source/sample metadata, stopped gate and unchanged mix bytes/8192 PCM samples.");
}
void savedSlotReservation() {
    using K=NativeEvent::Kind;
    using S=SessionInfoReservation::Service;
    using G=SessionInfoExchange::Grant;
    Terminal source(rate),live(rate);
    Player player;
    assert(source.submit("tempo 137; kick1 808 house1")==Reply::Started);
    assert(source.submit("stop")==Reply::Stopped);
    const Session record=save(source);
    assert(player.submit(live,"preset acid")==Reply::PresetStarted);
    assert(player.submit(live,"stop")==Reply::Stopped);
    const auto original=save(live);
    NativeQueue<2> fifo;
    NativeEvent play{},stop{},event{};
    assert(NativeEvent::console(play,"play") && NativeEvent::console(stop,"stop"));
    const auto reserve=NativeEvent::session(K::SessionInspectReserve);
    const auto inspect=NativeEvent::session(K::SessionInspect);
    SessionInfoReservation owner;
    SessionInfoExchange ui;
    Session shared{};
    Session::Info info{};
    Session::InfoResult result=Session::InfoResult::Invalid;
    unsigned reads=0;
    bool busy=false;
    const char* feedback="Reserving";
    auto push=[&](const NativeEvent& e){return fifo.push(e);};
    auto service=[&] {
        assert(fifo.pop(event));
        const auto status=owner.service(event,live,shared,info,result);
        if(status==S::Pass) player.submit(live,event.line);
        return status;
    };
    auto read=[&] {
        assert(owner.held() && live.status().stopped);
        ++reads;shared=record;
    };

    // Already dequeued Play races the stale UI snapshot: no read on refusal.
    assert(fifo.push(play) && fifo.pop(event) && fifo.empty() && live.status().stopped);
    assert(push(reserve) && ui.admit() && !ui.admit() && reads==0);
    assert(!ui.complete("stale ACK",busy,feedback)); // not awaiting close
    assert(!ui.retryClose(push) && !ui.close(true));
    assert(player.submit(live,event.line)==Reply::Resumed);
    assert(service()==S::Refuse && !owner.held());
    assert(ui.grant(false)==G::Refused && reads==0);
    assert(ui.complete("Stop first",busy,feedback) && !ui.active());
    assert(!ui.complete("late ACK",busy,feedback));
    assert(push(stop) && service()==S::Pass && live.status().stopped);

    // Owner grants after a real Stop. Even adversarial queued transport
    // commands cannot start playback between grant and UI read/close.
    assert(push(reserve) && ui.admit() && service()==S::Grant && owner.held());
    assert(ui.grant(true)==G::Read && ui.grant(true)==G::Ignore);
    assert(push(play) && push(stop)); // model unexpected producer events
    read();assert(ui.close(true));
    assert(!ui.retryClose(push) && owner.held() && ui.active() && !ui.awaitingClose());
    assert(service()==S::Rejected && live.status().stopped);
    assert(ui.retryClose(push) && ui.awaitingClose() && !ui.retryClose(push));
    assert(service()==S::Rejected && owner.held() && live.status().stopped);
    int16_t silence[256]{};
    player.prepare(live);player.render(live,silence);
    for(auto pcm:silence) assert(pcm==0);
    // The loan remains closed to new UI requests until close ACK.
    assert(!ui.admit());
    assert(service()==S::Complete && result==Session::InfoResult::Ok && !owner.held());
    assert(info.bpm==137 && info.bytes==record.size && reads==1 && ui.active());
    assert(ui.complete("Slot ready",busy,feedback) && !ui.active());
    assert(!ui.complete("late ACK",busy,feedback));
    const auto after=save(live);
    assert(original.size==after.size && !std::memcmp(original.bytes,after.bytes,after.size));

    // Deliberate Stop supersedes pending inspection before grant: no read,
    // explicit cancel via same queue, retry while full, and new Stop is
    // delivered only after owner release and close ACK.
    assert(push(reserve) && ui.admit());
    ui.dismiss();busy=true;feedback="Stop pending slot close";
    assert(service()==S::Grant && ui.grant(true)==G::Cancel && reads==1);
    assert(ui.close(false) && push(play) && push(stop));
    assert(!ui.retryClose(push) && owner.held());
    assert(service()==S::Rejected && ui.retryClose(push));
    assert(service()==S::Rejected && service()==S::Cancelled && !owner.held());
    assert(!ui.complete("Cancelled",busy,feedback) && !ui.active());
    assert(busy && !std::strcmp(feedback,"Stop pending slot close") && reads==1);
    assert(push(stop) && service()==S::Pass && live.status().stopped);
    assert(push(inspect) && service()==S::Rejected && !owner.held());

    // Storage read failure after a grant uses the same cancel/ACK path.
    assert(push(reserve) && ui.admit() && service()==S::Grant);
    assert(ui.grant(true)==G::Read);
    ++reads; // model failed NVS read, no valid Session data loan
    assert(ui.close(false) && ui.retryClose(push) && service()==S::Cancelled);
    assert(ui.complete("Slot unavailable",busy,feedback) && !owner.held());
    assert(!busy && !std::strcmp(feedback,"Slot unavailable") && reads==2);
    assert(push(play) && service()==S::Pass && live.status().running);
    // Plain Stop normalization follows the Terminal grammar; never turn
    // legacy destructive stop() into a non-destructive deferred command.
    using SI=SessionInfoStopIntent;
    assert(SI::plainStop("stop") && SI::plainStop(" stop \t"));
    assert(!SI::plainStop("STOP") && !SI::plainStop("stop()") &&
           !SI::plainStop("stop; play") && !SI::plainStop("stopping"));
    SI intent;
    intent.request();busy=true;feedback=SI::pendingMessage;
    assert(intent.pending() && intent.queued(busy,feedback) && !intent.pending());
    assert(!busy && feedback==SI::queuedMessage);
    intent.request();busy=true;feedback="Newer command busy";
    assert(!intent.queued(busy,feedback) && !intent.pending());
    assert(busy && !std::strcmp(feedback,"Newer command busy"));
    intent.request();feedback=SI::pendingMessage;intent.dismiss();
    assert(!intent.queued(busy,feedback) && busy && feedback==SI::pendingMessage);
    std::puts("Saved slot reservation: owner-granted read, stale Play refusal, full FIFO retry, stopped render, cancel/failure and fresh Stop/Play.");
}
void transport() {
    Terminal t(rate);
    Player player;
    assert(player.submit(t,"chain study A7 A8") == Reply::PresetStarted);
    player.prepare(t);
    for (auto cmd : {"clear", "cls"}) {
        assert(player.submit(t,cmd) == Reply::Cleared && player.current == 66);
    }
    for (auto bad : {"genre H5","study d9","study E1","cross B5","chain study A1 X1","study","genre a1 a2"}) {
        assert(player.submit(t,bad) == Reply::StudioArguments);
        assert(player.current == 66);
    }
    int16_t block[256];
    assert(player.submit(t,"pause") == Reply::Paused);
    player.render(t,block);
    for (auto s : block) assert(!s);
    assert(player.submit(t,"play") == Reply::Resumed);
    unsigned frames = 0;
    while (player.current == 66 && frames < rate*8) {
        player.render(t,block);
        frames += 256;
    }
    assert(player.current == 67 && frames >= 4*240*rate/140 && frames < 4*240*rate/140+256);
    while (t.status().running && frames < rate*16) {
        player.render(t,block);
        frames += 256;
    }
    assert(player.current == noScene && frames >= 8*240*rate/140 && frames < 8*240*rate/140+256);
    assert(player.submit(t,"chain genre") == Reply::PresetStarted);
    assert(player.submit(t,"stop") == Reply::Stopped && player.current == noScene);
    assert(player.submit(t,"study a8") == Reply::PresetStarted);
    auto mix = t.mixerStatus();
    assert(rhythmLength(mix.channels[0]) == 4 && rhythmLength(mix.channels[5]) == 64);
    assert(extendPeriod(extendPeriod(16,12),3) == 48);
    Visuals ui;
    assert(ui.open("study"));
    auto press = [&](char key) { return ui.key(key,t.status(),mix); };
    press('w');
    assert(!std::strcmp(press('b'),"study D8"));
    press('s'); press('3');
    assert(!std::strcmp(press('a'),"cross A1"));
    press('o'); press('1');
    assert(ui.page == Visuals::Orbit && !std::strcmp(press('m'),"kick1 mute"));
    press('t'); assert(ui.page == Visuals::Timeline);
    press('q'); assert(ui.page == Visuals::Console);
    std::puts("Library: pad addressing, chain timing, navigation, mute and live periods verified.");
}
void controls() {
    Terminal t(rate);
    Player player;
    int16_t block[256];
    for (auto cmd : {"preset empty","preset  empty","  preset empty","preset empty  ","preset\tempty"}) {
        assert(player.submit(t,"chain study A7 A8") == Reply::PresetStarted);
        player.prepare(t);
        for (auto bad : {"preset invalid", "preset empty acid"}) {
            assert(player.submit(t,bad) == Reply::PresetArguments && player.current == 66);
        }
        assert(player.submit(t,cmd) == Reply::SessionReset && player.current == noScene);
        assert(player.submit(t,"kick1 808 house1") == Reply::Started);
        for (unsigned i=0; i<1100; ++i) player.render(t,block);
        assert(player.current == noScene && !t.mixerStatus().channels[1].instrument);
    }
    Visuals ui;
    for (auto cmd : {"genre B8", "study D8", "cross B4"}) {
        assert(player.submit(t,cmd) == Reply::PresetStarted);
        assert(t.submit("vol 33") == Reply::Updated);
        for (int i=0; i<2; ++i) {
            ui.browse(player.current);
            assert(!std::strcmp(ui.key('b',t.status(),t.mixerStatus()),cmd));
            ui.key('s',t.status(),t.mixerStatus());
            assert(!ui.key('\n',t.status(),t.mixerStatus()) && ui.page == Visuals::Console);
            assert(t.mixerStatus().masterLevel == 33 && t.status().running);
        }
    }
    auto rows = [&] { return MixerRows(t.status(),t.mixerStatus(),t.droneStatus().active); };
    t.submit("preset empty");
    assert(!rows().count);
    assert(t.submit("drone1 additive cosmic1") == Reply::DroneStarted);
    assert(rows().count == 1 && rows().find('9') == 0);
    assert(t.submit("drone2 additive dark key detected") == Reply::DroneListening);
    assert(rows().count == 2 && !std::strcmp(rows().rows[1].label,"Waiting"));
    t.submit("analyze stop");
    assert(t.submit("drone2 additive cosmic2") == Reply::DroneStarted);
    for (unsigned i=1; i<=8; ++i) t.submit(("kick"+std::to_string(i)+" 808 house1").c_str());
    for (unsigned i=0; i<210; ++i) player.render(t,block);
    assert(rows().count == 10 && rows().find('0') == 9 && rows().find('8') == 7);
    for (unsigned i : {0u, 7u, 8u, 9u}) {
        char action[32];
        t.submit(MixerRows::toggle(rows().rows[i],action));
        assert(rows().rows[i].muted);
        t.submit(MixerRows::toggle(rows().rows[i],action));
        assert(!rows().rows[i].muted);
    }
    for (auto cmd : {"help kick", "help groove", "help drone", "help audio"}) {
        assert(t.submit(cmd) == Reply::Help && lookupHelp(cmd) >= 0);
    }
    assert(t.submit("help invalid") == Reply::Syntax);
    for (unsigned group=0; group<8; ++group) {
        HelpView view{firstCard(group)};
        unsigned seen = 0;
        do {
            assert(view.card >= 0 && cards[view.card].group == group);
            assert(std::strlen(cards[view.card].example) <= 37 && ++seen <= cardCount);
            view.move(false);
        } while (view.card != firstCard(group));
        view.move(true);
        assert(cards[view.card].group == group);
    }
    std::puts("Controls: reset, browse, ten mixer slots and eight help categories passed.");
}
void commands() {
    Terminal t(rate);
    Player player;
    assert(t.submit("sample capture") == Reply::StudioArguments);
    assert(player.submit(t,"study D2") == Reply::PresetStarted);
    auto edit = [&](const char* text) { assert(t.submit(text) == Reply::Updated); };
    edit("rhythm 5 64 1 4 7 11 64");
    edit("map 5 ms 7 21");
    edit("map 5 note c3 eb3");
    edit("map 5 velocity 80 10");
    edit("map 5 chance 45 100");
    edit("map 5 position 9 41 off");
    const auto& steps = t.studio().lanes[4].steps;
    assert(steps[0].shift == 56 && steps[3].shift == 69 && steps[63].velocity == 80);
    assert(steps[3].note == 51 && steps[63].note == 48 && steps[3].chance == 100);
    edit("answer 5 2 2");
    auto dest = t.mixerStatus().channels[1];
    assert(dest.cycle == 64 && dest.stepsLow == 0x1126 && !dest.stepsHigh);
    const auto before = save(t);
    for (auto bad : {"rhythm 2 0 1","rhythm 5 4 1 9","answer 5 5 1","answer 5 2 64",
                     "map 5 gate -1","map 5 note c3 zz","map 5 ms 99","map 5 position 20 101","map 5 chance",
                     "map 5 velocity 1 2 3 4 5 6","patch 5 osc 8","sample capture junk"}) {
        assert(t.submit(bad) == Reply::StudioArguments);
        const auto after = save(t);
        assert(before.size == after.size && !std::memcmp(before.bytes,after.bytes,before.size));
    }
    assert(player.submit(t,"study A1") == Reply::PresetStarted);
    std::string pattern = "rhythm 2 64";
    for (int n=1;n<=64;++n) pattern += " "+std::to_string(n);
    edit(pattern.c_str());
    edit("map 2 tune 25"); edit("map 2 cutoff 40");
    assert(t.studio().count == 128);
    assert(t.submit("map 2 pan 12 95") == Reply::LocksFull && t.studio().count == 128);
    edit("map 2 tune off"); edit("map 2 pan 12 95");
    assert(t.studio().count == 128);
    edit("sample capture");
    for (unsigned i=0;i<Sampler::size;++i) {
        assert(t.sampler().recording());
        t.sample();
    }
    assert(!t.sampler().recording() && t.sampler().usingTake());
    float phase = 0, peak = 0;
    for (int i = 0; i<10000; ++i) peak = std::max(peak,std::abs(t.sampler().play(false,0,phase,130.81278f/rate,rate)));
    assert(peak > 0.02f);
    edit("sample builtin");
    assert(!t.sampler().usingTake());
    assert(player.submit(t,"study D4") == Reply::PresetStarted);
    edit("map 5 chance 0");
    const auto last = t.pulse(4);
    for (unsigned i=0; i<rate*2; ++i) t.sample();
    assert(t.pulse(4) == last);
    std::puts("Rhythm: reusable maps, overflow, 64-step rotations, pulse suppression and capture verified.");
}
}
void borrowedPadTie() {
    constexpr unsigned bar = 9600;
    for (unsigned variant = 0; variant < 5; ++variant) {
        Terminal t(bar);
        const auto commands = variant == 2 ? "tempo 240; chords am f; pad1 sine house1" :
                                            "tempo 240; chords am am; pad1 sine house1";
        assert(t.submit(commands) == Reply::Started);
        assert(t.submit("patch 1 sustain 100") == Reply::Updated);
        assert(t.submit("patch 1 release 100") == Reply::Updated);
        assert(t.submit(variant == 1 ? "rhythm 1 16 15" : "rhythm 1 16 16") == Reply::Updated);
        if (variant != 3) assert(t.submit("pad1 tie on") == Reply::Updated);
        if (variant == 4) assert(t.submit("lock 1 1 cutoff 25") == Reply::Updated);
        Player player;
        assert(player.submit(t, "scene pad1 genre A1 ch8") == Reply::QueuedBar);
        for (unsigned frame = 0; frame < bar; ++frame) t.sample();
        const auto before = t.pulse(0);
        const auto sample = t.sample();
        assert(t.status().bar == 2 && !t.status().queued && std::isfinite(sample));
        assert(t.pulse(0) == before + (variant != 0));
        float peak = 0;
        for (unsigned frame = 0; frame < 300; ++frame) peak = std::max(peak, std::abs(t.sample()));
        assert(peak > 0.005f);
    }
    std::puts("Pad ties: exactly one borrowed matching downbeat is held; gaps, changed chords and locks retrigger.");
}

void layerScene() {
    char sceneRoot[lineCapacity] = "sce";
    char sceneTrack[lineCapacity] = "scene kick";
    char sceneBank[lineCapacity] = "scene kick1 ge";
    assert(completeCommand(sceneRoot) && !std::strcmp(sceneRoot, "scene "));
    assert(completeCommand(sceneTrack) && !std::strcmp(sceneTrack, "scene kick1 "));
    assert(completeCommand(sceneBank) && !std::strcmp(sceneBank, "scene kick1 genre "));
    assert(lookupHelp("help scene") != noHelp);
    Terminal engine(rate), source(rate);
    Player current, reference;
    assert(reference.submit(source, "cross A4") == Reply::PresetStarted);
    assert(current.submit(engine, "tempo 240; percussion1 808 house1; kick1 sub techno4") == Reply::Started);
    auto channel = [](const Terminal& mix, unsigned ch) { return mix.mixerStatus().channels[ch - 1]; };
    unsigned sourceChannel = 0;
    for (unsigned ch = 1; ch <= mixerChannels; ++ch)
        if (channel(source, ch).instrument == channel(engine, 1).instrument) sourceChannel = ch;
    assert(sourceChannel && channel(source, sourceChannel).cycle == 12);
    const auto request = std::string("scene percussion1 cross A4 ch") + std::to_string(sourceChannel);
    assert(current.submit(engine, "scene stop cross A4 ch1") == Reply::LayerArguments);
    assert(current.submit(engine, "scene percussion1 cross A9 ch1") == Reply::StudioArguments);
    assert(current.submit(engine, "scene percussion1 cross A4 ch0") == Reply::StudioArguments);
    assert(current.submit(engine, "scene percussion1 cross A4 ch1") == Reply::LayerArguments);
    assert(!engine.status().queued);
    assert(current.submit(engine, request.c_str()) == Reply::QueuedBar);
    assert(current.submit(engine, "percussion1 level 23") == Reply::Updated);
    auto left = engine.untilBar();
    assert(left && channel(engine, 1).cycle == 16);
    while (left--) engine.sample();
    assert(channel(engine, 1).cycle == 16);
    engine.sample();
    const auto applied = channel(engine, 1), from = channel(source, sourceChannel);
    assert(applied.cycle == 12 && applied.step == 1 && applied.level == 23);
    assert(applied.stepsLow == from.stepsLow && applied.stepsHigh == from.stepsHigh);
    assert(engine.status().bpm == 240 && channel(engine, 2).sound != applied.sound);
    assert(engine.status().bar == 2 && channel(engine, 2).cycle == 16 && current.current == noScene);
    assert(current.submit(engine, "stop") == Reply::Stopped);
    assert(current.submit(engine, request.c_str()) == Reply::Updated && !engine.status().running);
    assert(current.submit(engine, "play") == Reply::Resumed);
    assert(current.submit(engine, "pause") == Reply::Paused);
    assert(current.submit(engine, request.c_str()) == Reply::QueuedBar && engine.status().queued);
    assert(current.submit(engine, "tempo 220") == Reply::QueuedBar && engine.status().bpm == 240);
    assert(current.submit(engine, "play") == Reply::Resumed && engine.status().queued);
    assert(current.submit(engine, "chain cross A3 A4") == Reply::PresetStarted);
    assert(current.submit(engine, request.c_str()) == Reply::StudioArguments);
    std::puts("Layer scenes: rhythm-only launch, exact bar, live mixer, pause and chain guard passed.");
}
void captureWavRoundTrip() {
    Sampler source, restored;
    uint8_t data[Sampler::wavSize]{}, check[Sampler::wavSize]{};
    assert(!source.writeTakeWav(data, sizeof data));
    source.record();
    source.capture(1.0f);
    source.capture(-1.0f);
    assert(source.recording() && !source.writeTakeWav(data, sizeof data));
    for (unsigned i = 2; i < Sampler::size; ++i) source.capture(int(i % 257) / 128.0f - 1);
    assert(!source.recording() && source.usingTake());
    assert(!source.writeTakeWav(nullptr, sizeof data) && !source.writeTakeWav(data, sizeof data - 1));
    assert(source.writeTakeWav(data, sizeof data));
    assert(data[44] == 0xff && data[45] == 0x7f && data[46] == 0x01 && data[47] == 0x80);
    assert(restored.readTakeWav(data, sizeof data));
    assert(restored.usingTake() && !restored.recording());

    for (unsigned offset : {0u, 4u, 16u, 22u, 24u, 28u, 32u, 34u, 36u, 40u}) {
        data[offset] ^= 1;
        assert(!restored.readTakeWav(data, sizeof data));
        data[offset] ^= 1;
        assert(restored.usingTake() && restored.writeTakeWav(check, sizeof check));
        assert(!std::memcmp(data, check, sizeof data));
    }
    assert(!restored.readTakeWav(data, sizeof data + 1));
    assert(!restored.readTakeWav(data, sizeof data - 1));
    assert(!restored.readTakeWav(nullptr, sizeof data));
    assert(restored.writeTakeWav(check, sizeof check) && !std::memcmp(data, check, sizeof data));

    for (bool grains : {false, true}) {
        float a = 0, b = 0;
        for (unsigned i = 0; i < Sampler::size; ++i) {
            assert(source.play(grains, 37, a, 130.81278f / rate, rate) ==
                 restored.play(grains, 37, b, 130.81278f / rate, rate));
        }
    }
    restored.record();
    assert(!restored.readTakeWav(data, sizeof data - 1));
    assert(restored.recording() && !restored.usingTake());
    assert(restored.readTakeWav(data, sizeof data) && !restored.recording());
    restored.builtin();
    assert(!restored.usingTake() && !restored.writeTakeWav(check, sizeof check));
    std::puts("Capture WAV: lossless signed PCM, exact grain/slice playback and invalid-input rollback passed.");
}

void engineTakeTransfer() {
    using Result = Terminal::TakeResult;
    Sampler source;
    source.record();
    for (unsigned i = 0; i < Sampler::size; ++i) source.capture(i % 96 < 48 ? 0.6f : -0.6f);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav, sizeof wav));
    Terminal native(rate);
    std::memset(out, 0x5a, sizeof out);
    assert(native.exportTake(out, sizeof out) == Result::Incomplete);
    assert(std::all_of(std::begin(out), std::end(out), [](uint8_t b){return b == 0x5a;}));
    Terminal alternate(48000);
    assert(alternate.importTake(wav, sizeof wav) == Result::WrongRate);
    assert(alternate.exportTake(out, sizeof out) == Result::WrongRate);
    auto before = save(native);
    assert(native.importTake(wav, sizeof wav) == Result::Ok);
    assert(native.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(wav, out, sizeof wav));
    assert(native.importTake(wav, sizeof wav - 1) == Result::Invalid);
    assert(native.importTake(nullptr, sizeof wav) == Result::Invalid);
    wav[0] ^= 1;
    assert(native.importTake(wav, sizeof wav) == Result::Invalid);
    wav[0] ^= 1;
    assert(native.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(wav, out, sizeof wav));
    auto after = save(native);
    assert(before.size == after.size && !std::memcmp(before.bytes, after.bytes, before.size));

    // A normal drum mix is PCM-identical with and without an imported take.
    Terminal baseline(rate);
    assert(native.submit("kick1 808 house1") == Reply::Started);
    assert(baseline.submit("kick1 808 house1") == Reply::Started);
    assert(native.importTake(wav, sizeof wav) == Result::Busy);
    assert(native.exportTake(out, sizeof out) == Result::Busy);
    for (unsigned i = 0; i < rate; ++i) assert(native.sample() == baseline.sample());
    assert(native.submit("pause") == Reply::Paused);
    assert(baseline.submit("pause") == Reply::Paused);
    assert(native.importTake(wav, sizeof wav) == Result::Busy);
    assert(native.exportTake(out, sizeof out) == Result::Busy);
    assert(native.submit("play") == Reply::Resumed && baseline.submit("play") == Reply::Resumed);
    for (unsigned i = 0; i < rate / 4; ++i) assert(native.sample() == baseline.sample());
    assert(native.submit("stop") == Reply::Stopped && baseline.submit("stop") == Reply::Stopped);
    assert(native.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(wav, out, sizeof wav));
    // A mix slot save/load and a fresh factory scene preserve the take.
    before = save(native);
    assert(before.load(native) && native.exportTake(out, sizeof out) == Result::Ok);
    assert(!std::memcmp(wav, out, sizeof wav));
    for (auto scene : {"study D2", "study D4"}) {
        Player actual, reference;
        assert(actual.submit(native, scene) == Reply::PresetStarted);
        assert(reference.submit(baseline, scene) == Reply::PresetStarted);
        auto a = save(native), b = save(baseline);
        assert(a.size == b.size && !std::memcmp(a.bytes, b.bytes, a.size));
        bool different = false;
        for (unsigned i = 0; i < rate * 2; ++i) {
            const float x = native.sample(), y = baseline.sample();
            assert(std::isfinite(x) && std::abs(x) <= 1);
            different |= x != y;
        }
        assert(different);
        assert(native.submit("stop") == Reply::Stopped);
        assert(native.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(wav, out, sizeof wav));
    }
    // A half-captured take cannot be overwritten silently. Explicitly cancel
    // it on the owner via the normal command before importing.
    assert(native.submit("play") == Reply::Resumed);
    assert(native.submit("sample capture") == Reply::Updated);
    for (unsigned i = 0; i < 100; ++i) native.sample();
    assert(native.submit("stop") == Reply::Stopped);
    assert(native.importTake(wav, sizeof wav) == Result::Busy && native.sampler().recording());
    assert(native.exportTake(out, sizeof out) == Result::Incomplete);
    assert(native.submit("sample builtin") == Reply::Updated);
    assert(native.importTake(wav, sizeof wav) == Result::Ok);
    std::puts("Take transfer: owner idle guard, wrong rate, exact payload, session isolation, grain/slice and capture rollback passed.");
}

void sampleReverse() {
    using Result = Terminal::TakeResult;
    Terminal engine(rate);
    Sampler source;
    source.record();
    for (unsigned i = 0; i < Sampler::size; ++i) source.capture(float(int(i % 257) - 128) / 128);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav, sizeof wav));
    wav[44] = 0; wav[45] = 0x80; // exact signed -32768
    wav[Sampler::wavSize-2] = 0xff; wav[Sampler::wavSize-1] = 0x7f;
    assert(engine.submit("sample reverse") == Reply::StudioArguments);
    char complete[lineCapacity] = "sample rev";
    assert(completeCommand(complete) && !std::strcmp(complete, "sample reverse "));
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    const auto before = save(engine);
    for (const auto* bad : {"sample reverse junk", "sample reverse; stop", "sample capture reverse", "sample builtin reverse"}) {
        assert(engine.submit(bad) == Reply::StudioArguments);
        assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    }
    assert(engine.submit("sample reverse") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, 44));
    for (unsigned i=0; i<Sampler::size; ++i)
        assert(!std::memcmp(out + 44 + 2*i, wav + 44 + 2*(Sampler::size-1-i), 2));
    const auto after = save(engine);
    assert(before.size == after.size && !std::memcmp(before.bytes, after.bytes, before.size));
    assert(engine.submit("sample reverse") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    assert(engine.submit("kick1 808 house1") == Reply::Started);
    assert(engine.submit("sample reverse") == Reply::StudioArguments);
    assert(engine.submit("pause") == Reply::Paused);
    assert(engine.submit("sample reverse") == Reply::StudioArguments);
    assert(engine.submit("play") == Reply::Resumed);
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    assert(engine.submit("play") == Reply::Resumed);
    assert(engine.submit("sample capture") == Reply::Updated);
    for (unsigned i=0; i<100; ++i) engine.sample();
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.submit("sample reverse") == Reply::StudioArguments && engine.sampler().recording());
    assert(engine.exportTake(out, sizeof out) == Result::Incomplete);
    assert(engine.submit("sample builtin") == Reply::Updated);
    assert(engine.submit("sample reverse") == Reply::StudioArguments);
    std::puts("Sample reverse: exact signed PCM, double-reverse, command guard and unchanged session passed.");
}

void sampleTakeEdits() {
    using Result = Terminal::TakeResult;
    Terminal engine(rate);
    Sampler source;
    source.record();
    for (unsigned i=0; i<Sampler::size; ++i) source.capture(0);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{}, previous[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav, sizeof wav));
    const auto set = [](uint8_t* bytes, unsigned i, int value) {
        const auto bits = uint16_t(value);
        bytes[44 + 2*i] = uint8_t(bits);
        bytes[45 + 2*i] = uint8_t(bits >> 8);
    };
    const auto get = [](const uint8_t* bytes, unsigned i) {
        const unsigned bits = bytes[44 + 2*i] | (unsigned(bytes[45 + 2*i]) << 8);
        return bits < 32768 ? int(bits) : int(bits) - 65536;
    };
    const auto normalize = [&](const uint8_t* input, unsigned percent) {
        unsigned peak = 0;
        for (unsigned i=0; i<Sampler::size; ++i) peak = std::max(peak, unsigned(std::abs(get(input, i))));
        const unsigned target = (32767u * percent + 50u) / 100u;
        assert(peak && target <= peak * 16);
        assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, input, 44));
        unsigned measured = 0;
        for (unsigned i=0; i<Sampler::size; ++i) {
            const int old = get(input, i);
            const int level = int((unsigned(std::abs(old)) * target + peak / 2) / peak);
            assert(get(out, i) == (old < 0 ? -level : level));
            measured = std::max(measured, unsigned(std::abs(get(out, i))));
        }
        assert(measured == target);
    };
    constexpr unsigned onset = 128;
    for (unsigned i=onset; i<Sampler::size-256; ++i) set(wav, i, int(i%701) - 350);
    set(wav, onset, 1); // a quiet nonzero sample is not silence
    set(wav, onset+1, -32768);
    set(wav, onset+2, 32767);
    for (const auto* cmd : {"sample trim", "sample rotate 1", "sample normalize"})
        assert(engine.submit(cmd) == Reply::StudioArguments);
    char trim[lineCapacity] = "sample tr", roll[lineCapacity] = "sample ro", norm[lineCapacity] = "sample no";
    assert(completeCommand(trim) && !std::strcmp(trim, "sample trim "));
    assert(completeCommand(roll) && !std::strcmp(roll, "sample rotate "));
    assert(completeCommand(norm) && !std::strcmp(norm, "sample normalize "));
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    const auto before = save(engine);
    for (const auto* bad : {"sample trim 5", "sample trim; stop", "sample rotate", "sample rotate 8192",
                            "sample rotate -8192", "sample rotate --1", "sample rotate 999999999999",
                            "sample rotate 1 junk", "sample normalize 0", "sample normalize 101",
                            "sample normalize -1", "sample normalize 80.5", "sample normalize 80; stop",
                            "sample capture normalize", "sample builtin trim"}) {
        assert(engine.submit(bad) == Reply::StudioArguments);
        assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    }

    assert(engine.submit("sample trim") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, 44));
    for (unsigned i=0; i<Sampler::size; ++i) assert(get(out,i) == get(wav,(i+onset)%Sampler::size));
    assert(get(out,0) == 1 && get(out,1) == -32768 && get(out,2) == 32767);
    std::memcpy(previous, out, sizeof out);
    assert(engine.submit("sample trim") == Reply::Updated); // already aligned, exact no-op
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, previous, sizeof out));
    assert(engine.submit("sample rotate -128") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    assert(engine.submit("sample rotate 8191") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok);
    for (unsigned i=0; i<Sampler::size; ++i) assert(get(out,i) == get(wav,(i+8191)%Sampler::size));
    assert(engine.submit("sample rotate -8191") == Reply::Updated);
    assert(engine.submit("sample rotate +0") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    assert(source.readTakeWav(wav, sizeof wav) && !source.rotateTake(INT32_MIN) && !source.rotateTake(8192));
    assert(source.writeTakeWav(out, sizeof out) && !std::memcmp(out, wav, sizeof wav));

    assert(engine.submit("sample normalize 50") == Reply::Updated);
    normalize(wav, 50);
    std::memcpy(previous, out, sizeof out);
    assert(engine.submit("sample normalize") == Reply::Updated); // default 80%
    normalize(previous, 80);
    std::memcpy(previous, out, sizeof out);
    assert(engine.submit("sample normalize 80") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, previous, sizeof out));
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("sample normalize 100") == Reply::Updated);
    normalize(wav, 100);
    assert(get(out,onset+1) == -32767); // safe symmetric ceiling, not signed overflow
    const auto after = save(engine);
    assert(before.size == after.size && !std::memcmp(before.bytes, after.bytes, before.size));

    // Active/paused/partial capture guards reject without replacing PCM.
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("kick1 808 house1") == Reply::Started);
    for (const auto* cmd : {"sample trim", "sample rotate 1", "sample normalize"})
        assert(engine.submit(cmd) == Reply::StudioArguments);
    assert(engine.submit("pause") == Reply::Paused);
    for (const auto* cmd : {"sample trim", "sample rotate -1", "sample normalize 10"})
        assert(engine.submit(cmd) == Reply::StudioArguments);
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    assert(engine.submit("play") == Reply::Resumed && engine.submit("sample capture") == Reply::Updated);
    for (unsigned i=0; i<100; ++i) engine.sample();
    assert(engine.submit("stop") == Reply::Stopped);
    for (const auto* cmd : {"sample trim", "sample rotate 1", "sample normalize"})
        assert(engine.submit(cmd) == Reply::StudioArguments && engine.sampler().recording());
    assert(engine.submit("sample builtin") == Reply::Updated);

    // Silence and excessive boost: rejected before any mutation. Exact
    // cap boundary succeeds, one count below it rejects.
    std::memset(wav+44, 0, Sampler::size*2);
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("sample trim") == Reply::StudioArguments);
    assert(engine.submit("sample normalize") == Reply::StudioArguments);
    assert(engine.submit("sample rotate 1") == Reply::Updated);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    set(wav,0,1);
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("sample normalize 1") == Reply::StudioArguments);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    set(wav,0,2047);
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("sample normalize 100") == Reply::StudioArguments);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    set(wav,0,-2048);
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("sample normalize 100") == Reply::Updated);
    normalize(wav, 100);
    std::puts("Take edits: exact onset/rotation, safe integer normalization, cap, guards and session parity passed.");
}

void sampleFadeAndInspect() {
    using Result = Terminal::TakeResult;
    Terminal engine(rate), wrongRate(48000);
    Sampler source;
    source.record();
    for (unsigned i=0; i<Sampler::size; ++i) source.capture(0);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav, sizeof wav));
    const auto set = [](uint8_t* bytes, unsigned i, int value) {
        const auto bits = uint16_t(value);
        bytes[44 + i*2] = uint8_t(bits);
        bytes[45 + i*2] = uint8_t(bits >> 8);
    };
    const auto get = [](const uint8_t* bytes, unsigned i) {
        const unsigned bits = bytes[44 + i*2] | (unsigned(bytes[45 + i*2]) << 8);
        return bits < 32768 ? int(bits) : int(bits) - 65536;
    };
    Sampler::TakeStats stats;
    stats.peak = 777; stats.sum = 456; stats.leadingZeros = 42;
    assert(engine.inspectTake(stats) == Result::Incomplete && stats.peak == 777 && stats.sum == 456);
    assert(wrongRate.inspectTake(stats) == Result::WrongRate && stats.leadingZeros == 42);
    assert(engine.submit("sample fade 5 5") == Reply::StudioArguments);
    char complete[lineCapacity] = "sample fa";
    assert(completeCommand(complete) && !std::strcmp(complete, "sample fade "));

    // Exact counters for sparse, silent and signed-extreme inputs.
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.inspectTake(stats) == Result::Ok && stats.peak == 0 && stats.sum == 0 && stats.sumSquares == 0);
    assert(stats.leadingZeros == Sampler::size && stats.trailingZeros == Sampler::size &&
           !stats.nonzero && !stats.fullScale && !stats.first && !stats.last);
    set(wav, 2, -32768); set(wav, 3, 32767); set(wav, 4, 100); set(wav, Sampler::size-2, -100);
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    const auto sparseSession = save(engine);
    assert(engine.inspectTake(stats) == Result::Ok && stats.peak == 32768 && stats.sum == -1);
    assert(stats.sumSquares == uint64_t(32768)*32768 + uint64_t(32767)*32767 + 20000);
    assert(stats.leadingZeros == 2 && stats.trailingZeros == 1 && stats.nonzero == 4 && stats.fullScale == 2);
    assert(!stats.first && !stats.last);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    const auto afterInspect = save(engine);
    assert(sparseSession.size == afterInspect.size && !std::memcmp(sparseSession.bytes, afterInspect.bytes, sparseSession.size));

    // Test independent fades, including exact full-frame unity endpoints and
    // zero endpoints at length one. No overlap can mutate a take partially.
    for (unsigned i=0; i<Sampler::size; ++i) set(wav, i, i%2 ? 32767 : -32768);
    const auto expected = [&](unsigned inFrames, unsigned outFrames) {
        assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, 44));
        for (unsigned i=0; i<Sampler::size; ++i) {
            const int sample = get(wav, i);
            unsigned position = 1, denominator = 1;
            if (i < inFrames) {
                position = i;
                denominator = inFrames > 1 ? inFrames-1 : 1;
            } else if (i >= Sampler::size-outFrames) {
                position = Sampler::size-1-i;
                denominator = outFrames > 1 ? outFrames-1 : 1;
            }
            const auto magnitude = int((uint64_t(std::abs(sample))*position + denominator/2)/denominator);
            const int actual = get(out, i);
            assert(actual == (sample < 0 ? -magnitude : magnitude));
            assert(std::abs(actual) <= std::abs(sample));
        }
        assert(engine.inspectTake(stats) == Result::Ok);
        assert(stats.first == get(out,0) && stats.last == get(out,Sampler::size-1));
        if (inFrames) assert(!stats.first);
        if (outFrames) assert(!stats.last);
    };
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    const auto before = save(engine);
    for (const auto* bad : {"sample fade", "sample fade 2", "sample fade -1 2", "sample fade 1 -2",
                            "sample fade 8193 0", "sample fade 2 8192", "sample fade 4096 4097",
                            "sample fade 1.5 2", "sample fade 1 2 junk", "sample fade 1 2;stop",
                            "sample trim fade 1 2", "sample normalize fade 1 2"}) {
        assert(engine.submit(bad) == Reply::StudioArguments);
        assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    }
    for (const auto& pair : {std::pair{0u,0u}, std::pair{1u,1u}, std::pair{5u,4u}, std::pair{8192u,0u},
                            std::pair{0u,8192u}, std::pair{4096u,4096u}}) {
        assert(engine.importTake(wav, sizeof wav) == Result::Ok);
        char command[64];
        std::snprintf(command, sizeof command, "sample fade %u %u", pair.first, pair.second);
        assert(engine.submit(command) == Reply::Updated);
        expected(pair.first, pair.second);
    }
    assert(source.readTakeWav(wav, sizeof wav));
    assert(!source.fadeTake(UINT32_MAX, 1) && !source.fadeTake(1, UINT32_MAX));
    assert(source.writeTakeWav(out, sizeof out) && !std::memcmp(out, wav, sizeof wav));
    const auto after = save(engine);
    assert(before.size == after.size && !std::memcmp(before.bytes, after.bytes, before.size));

    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("kick1 808 house1") == Reply::Started);
    stats.sum = 999;
    assert(engine.inspectTake(stats) == Result::Busy && stats.sum == 999);
    assert(engine.submit("sample fade 64 128") == Reply::StudioArguments);
    assert(engine.submit("pause") == Reply::Paused);
    assert(engine.inspectTake(stats) == Result::Busy && stats.sum == 999);
    assert(engine.submit("sample fade 64 128") == Reply::StudioArguments);
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    assert(engine.submit("play") == Reply::Resumed && engine.submit("sample capture") == Reply::Updated);
    for (unsigned i=0; i<100; ++i) engine.sample();
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.inspectTake(stats) == Result::Incomplete && stats.sum == 999);
    assert(engine.submit("sample fade 64 128") == Reply::StudioArguments && engine.sampler().recording());
    assert(engine.submit("sample builtin") == Reply::Updated);
    assert(engine.inspectTake(stats) == Result::Incomplete);
    assert(engine.submit("sample fade 64 128") == Reply::StudioArguments);
    std::puts("Take fade/inspection: exact read-only counters, endpoints, no amplification/overlap, guards and session parity passed.");
}


void sampleCrop() {
    using Result = Terminal::TakeResult;
    Terminal engine(Sampler::wavRate);
    Sampler source;
    source.record();
    for (unsigned i = 0; i < Sampler::size; ++i) source.capture(0);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav, sizeof wav));
    const auto value = [](unsigned i) { return i % 3 == 0 ? -32768 : i % 3 == 1 ? 32767 : int(i); };
    for (unsigned i = 0; i < Sampler::size; ++i) {
        const auto bits = uint16_t(value(i));
        wav[44 + 2*i] = uint8_t(bits);
        wav[45 + 2*i] = uint8_t(bits >> 8);
    }
    assert(engine.submit("sample crop 0 8192") == Reply::StudioArguments);
    char complete[lineCapacity] = "sample cr";
    assert(completeCommand(complete) && !std::strcmp(complete, "sample crop "));
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    const auto before = save(engine);
    const auto unchanged = [&] {
        assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, sizeof wav));
    };
    for (const auto* bad : {"sample crop", "sample crop 1", "sample crop 0 0", "sample crop 8192 8192",
                            "sample crop 10 9", "sample crop -1 4", "sample crop 0 8193",
                            "sample crop 0 3 2", "sample crop 1 2 1", "sample crop 2 10 -1",
                            "sample crop 2 10 5", "sample crop 2 10 1 junk", "sample crop 2 10 1;stop"}) {
        assert(engine.submit(bad) == Reply::StudioArguments);
        unchanged();
    }
    assert(engine.submit("sample crop 0 8192") == Reply::Updated);
    unchanged();
    struct Case { unsigned start, end, fade; };
    for (const auto c : {Case{8191,8192,0}, Case{0,1,0}, Case{256,8192,0},
                         Case{1024,2048,32}, Case{32,34,1}, Case{0,8192,4096},
                         Case{37,46,4}, Case{2,3,0}}) {
        assert(engine.importTake(wav, sizeof wav) == Result::Ok);
        char command[64];
        std::snprintf(command, sizeof command, "sample crop %u %u %u", c.start, c.end, c.fade);
        assert(engine.submit(command) == Reply::Updated);
        assert(engine.exportTake(out, sizeof out) == Result::Ok && !std::memcmp(out, wav, 44));
        const auto length = c.end - c.start;
        for (unsigned i = 0; i < Sampler::size; ++i) {
            int expected = i < length ? value(c.start + i) : 0;
            if (i < length && c.fade) {
                const unsigned distance = i < length-1-i ? i : length-1-i;
                if (distance < c.fade) {
                    const unsigned denominator = c.fade > 1 ? c.fade-1 : 1;
                    const int level = int((uint64_t(std::abs(expected))*distance + denominator/2)/denominator);
                    expected = expected < 0 ? -level : level;
                }
            }
            const unsigned bits = out[44+2*i] | (unsigned(out[45+2*i]) << 8);
            assert((bits < 32768 ? int(bits) : int(bits)-65536) == expected);
        }
    }
    const auto after = save(engine);
    assert(before.size == after.size && !std::memcmp(before.bytes, after.bytes, before.size));
    assert(source.readTakeWav(wav, sizeof wav));
    assert(!source.cropTake(UINT32_MAX, 1) && !source.cropTake(0, UINT32_MAX) &&
           !source.cropTake(0, 8192, UINT32_MAX));
    assert(source.writeTakeWav(out, sizeof out) && !std::memcmp(out, wav, sizeof wav));
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.submit("kick1 808 house1") == Reply::Started);
    assert(engine.submit("sample crop 2 100") == Reply::StudioArguments);
    assert(engine.submit("pause") == Reply::Paused);
    assert(engine.submit("sample crop 2 100") == Reply::StudioArguments);
    assert(engine.submit("stop") == Reply::Stopped);
    unchanged();
    assert(engine.submit("play") == Reply::Resumed && engine.submit("sample capture") == Reply::Updated);
    for (unsigned i = 0; i < 100; ++i) engine.sample();
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.submit("sample crop 2 100") == Reply::StudioArguments && engine.sampler().recording());
    assert(engine.submit("sample builtin") == Reply::Updated);
    assert(engine.submit("sample crop 2 100") == Reply::StudioArguments);
    std::puts("Take crop: interval, optional retained-edge ramps, bounds, extrema, guards and session parity passed.");
}


void sampleWaveform() {
    using Result = Terminal::TakeResult;
    Terminal engine(Sampler::wavRate), wrongRate(44100);
    Sampler source;
    source.record();
    for (unsigned i = 0; i < Sampler::size; ++i) source.capture(0);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav, sizeof wav));
    Sampler::Waveform overview;
    overview.start = 777; overview.end = 999;
    overview.bins[0].minimum = -123; overview.bins[31].maximum = 345;
    const auto unchanged = [&] {
        assert(overview.start == 777 && overview.end == 999 && !overview.count);
        assert(overview.bins[0].minimum == -123 && overview.bins[31].maximum == 345);
    };
    assert(overview.boundary(0) == 999);
    assert(engine.inspectWaveform(overview) == Result::Incomplete);
    unchanged();
    assert(wrongRate.inspectWaveform(overview) == Result::WrongRate);
    unchanged();
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    assert(engine.inspectWaveform(overview) == Result::Ok && overview.count == 32);
    for (const auto& bin : overview.bins) assert(!bin.minimum && !bin.maximum);
    for (unsigned i = 0; i < Sampler::size; ++i) {
        const int value = i == 0 ? -32768 : i == 8191 ? 32767 : i % 7 == 0 ? -int(i) : int(i);
        const uint16_t bits = uint16_t(value);
        wav[44+2*i] = uint8_t(bits); wav[45+2*i] = uint8_t(bits >> 8);
    }
    const auto value = [&](unsigned i) {
        unsigned bits = wav[44+2*i] | (unsigned(wav[45+2*i]) << 8);
        return bits < 32768 ? int(bits) : int(bits) - 65536;
    };
    assert(engine.importTake(wav, sizeof wav) == Result::Ok);
    const auto before = save(engine);
    const auto valid = [&](unsigned start, unsigned end) {
        assert(engine.inspectWaveform(overview, start, end) == Result::Ok);
        assert(overview.start == start && overview.end == end);
        const unsigned count = end-start < 32 ? end-start : 32;
        assert(overview.count == count);
        assert(overview.boundary(0) == start && overview.boundary(count) == end);
        for (unsigned bin = 0; bin < count; ++bin) {
            const unsigned a = start + (end-start)*bin/count, b = start + (end-start)*(bin+1)/count;
            assert(a == overview.boundary(bin) && b == overview.boundary(bin+1) && b > a);
            int min = value(a), max = value(a);
            for (unsigned i = a+1; i < b; ++i) {
                min = std::min(min, value(i)); max = std::max(max, value(i));
            }
            assert(overview.bins[bin].minimum == min && overview.bins[bin].maximum == max);
        }
        for (unsigned bin = count; bin < 32; ++bin)
            assert(!overview.bins[bin].minimum && !overview.bins[bin].maximum);
    };
    valid(0,8192); valid(17,239); valid(0,33); valid(5,12); valid(8191,8192);
    valid(0,1);
    overview = {}; overview.start = 777; overview.end = 999;
    overview.bins[0].minimum = -123; overview.bins[31].maximum = 345;
    for (const auto& p : {std::pair{0u,0u}, std::pair{8192u,8192u}, std::pair{8u,7u},
                         std::pair{0u,8193u}, std::pair{UINT32_MAX,1u}, std::pair{0u,UINT32_MAX}}) {
        assert(engine.inspectWaveform(overview,p.first,p.second) == Result::Invalid);
        unchanged();
    }
    const auto after = save(engine);
    assert(before.size == after.size && !std::memcmp(before.bytes,after.bytes,before.size));
    assert(engine.submit("kick1 808 house1") == Reply::Started);
    assert(engine.inspectWaveform(overview) == Result::Busy); unchanged();
    assert(engine.submit("pause") == Reply::Paused);
    assert(engine.inspectWaveform(overview) == Result::Busy); unchanged();
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.exportTake(out,sizeof out) == Result::Ok && !std::memcmp(wav,out,sizeof wav));
    assert(engine.submit("play") == Reply::Resumed && engine.submit("sample capture") == Reply::Updated);
    for (unsigned i = 0; i < 100; ++i) engine.sample();
    assert(engine.submit("stop") == Reply::Stopped);
    overview = {}; overview.start = 777; overview.end = 999;
    overview.bins[0].minimum = -123; overview.bins[31].maximum = 345;
    assert(engine.inspectWaveform(overview) == Result::Incomplete); unchanged();
    assert(engine.submit("sample builtin") == Reply::Updated);
    assert(engine.inspectWaveform(overview) == Result::Incomplete); unchanged();
    std::puts("Take waveform: exact signed extrema, full/odd/one-frame zoom, no gaps, guards and read-only session parity passed.");
}


void nativeFifoEvent() {
    using Event = NativeEvent;
    Event command{};
    assert(Event::console(command, "stop"));
    assert(command.kind == Event::Kind::None && command.epoch == 0 && !std::strcmp(command.line, "stop"));
    char maximum[lineCapacity];
    std::memset(maximum, 'a', sizeof maximum);
    assert(!Event::console(command, maximum));
    assert(command.kind == Event::Kind::None && !std::strcmp(command.line, "stop"));
    assert(!Event::console(command, nullptr));
    maximum[lineCapacity-1] = 0;
    assert(Event::console(command, maximum) && std::strlen(command.line) == lineCapacity-1);
    const auto take = Event::take(0x12345678u);
    Event copied{};
    std::memcpy(&copied, &take, sizeof copied);
    assert(copied.kind == Event::Kind::Take && copied.epoch == 0x12345678u && !copied.line[0]);
    assert(!copied.isSession());
    Terminal engine(Sampler::wavRate);
    Player player;
    Session slot;
    Hotkeys keys;
    slot.packKeys(keys);
    assert(!copied.serviceSession(engine, slot, player));
    assert(Event::session(Event::Kind::Save).serviceSession(engine, slot, player));
    const auto before = slot;
    assert(Event::session(Event::Kind::Load).serviceSession(engine, slot, player));
    assert(slot.size == before.size && !std::memcmp(slot.bytes,before.bytes,before.size));
    assert(player.current == noScene);
    std::printf("Native FIFO: typed byte-copy events, bounded console, session isolation (%zu bytes).\n", sizeof(Event));
}


void sampleLoop() {
    using Result = Terminal::TakeResult;
    Terminal engine(Sampler::wavRate);
    Sampler source;
    source.record();
    for (unsigned i=0; i<Sampler::size; ++i) source.capture(0);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav,sizeof wav));
    const auto value = [](unsigned i) {
        return i%5 == 0 ? -32768 : i%5 == 1 ? 32767 : i%2 ? -int(i) : int(i);
    };
    for (unsigned i=0; i<Sampler::size; ++i) {
        const uint16_t bits = uint16_t(value(i));
        wav[44+2*i] = uint8_t(bits); wav[45+2*i] = uint8_t(bits>>8);
    }
    assert(engine.submit("sample loop 0 8192") == Reply::StudioArguments);
    char complete[lineCapacity] = "sample lo";
    assert(completeCommand(complete) && !std::strcmp(complete,"sample loop "));
    assert(engine.importTake(wav,sizeof wav) == Result::Ok);
    const auto before = save(engine);
    const auto unchanged = [&] {
        assert(engine.exportTake(out,sizeof out) == Result::Ok && !std::memcmp(out,wav,sizeof wav));
    };
    for (const auto* bad : {"sample loop", "sample loop 1", "sample loop 2 2", "sample loop 5 4",
                            "sample loop -1 8", "sample loop 0 8193", "sample loop 0 8 -2",
                            "sample loop 0 8 1", "sample loop 0 8 5", "sample loop 0 1 2",
                            "sample loop 1 8 2 junk", "sample loop 0 8 2;stop"}) {
        assert(engine.submit(bad) == Reply::StudioArguments);
        unchanged();
    }
    assert(engine.submit("sample loop 0 8192") == Reply::Updated);
    unchanged();
    struct Case { unsigned start,end,fade; };
    for (const auto c : {Case{8191,8192,0}, Case{0,1,0}, Case{512,4096,0}, Case{0,8192,4096},
                         Case{3,7,2}, Case{7,16,4}, Case{128,4096,64}, Case{7900,8192,32}}) {
        assert(engine.importTake(wav,sizeof wav) == Result::Ok);
        char command[64];
        std::snprintf(command,sizeof command,"sample loop %u %u %u",c.start,c.end,c.fade);
        assert(engine.submit(command) == Reply::Updated);
        assert(engine.exportTake(out,sizeof out) == Result::Ok && !std::memcmp(out,wav,44));
        const auto period = c.end-c.start-c.fade;
        const auto read = [&](unsigned i) {
            const unsigned bits = out[44+2*i] | (unsigned(out[45+2*i])<<8);
            return bits < 32768 ? int(bits) : int(bits)-65536;
        };
        for (unsigned i=0; i<Sampler::size; ++i) {
            const auto index = i%period;
            const int head = value(c.start+index);
            int expected = head;
            if (index < c.fade) {
                const int tail = value(c.start+period+index);
                const int denominator = int(c.fade-1);
                const int sum = int(index)*head + (denominator-int(index))*tail;
                expected = sum < 0 ? -((-sum+denominator/2)/denominator) : (sum+denominator/2)/denominator;
                assert(expected >= std::min(head,tail) && expected <= std::max(head,tail));
            }
            assert(read(i) == expected);
        }
        // The wrap into the crossfade begins at the source-adjacent tail;
        // the exit reaches the original head before continuing its samples.
        if (c.fade) {
            assert(read(0) == value(c.start+period));
            assert(read(c.fade-1) == value(c.start+c.fade-1));
            assert(read(period-1) == value(c.start+period-1));
            assert(read(c.fade) == value(c.start+c.fade));
        }
    }
    const auto after = save(engine);
    assert(before.size == after.size && !std::memcmp(before.bytes,after.bytes,before.size));
    assert(source.readTakeWav(wav,sizeof wav));
    assert(!source.loopTake(UINT32_MAX,1) && !source.loopTake(0,UINT32_MAX) &&
           !source.loopTake(0,8192,UINT32_MAX) && !source.loopTake(0,8192,1));
    assert(source.writeTakeWav(out,sizeof out) && !std::memcmp(out,wav,sizeof wav));
    assert(engine.importTake(wav,sizeof wav) == Result::Ok);
    assert(engine.submit("kick1 808 house1") == Reply::Started);
    assert(engine.submit("sample loop 2 100 8") == Reply::StudioArguments);
    assert(engine.submit("pause") == Reply::Paused);
    assert(engine.submit("sample loop 2 100 8") == Reply::StudioArguments);
    assert(engine.submit("stop") == Reply::Stopped);
    unchanged();
    assert(engine.submit("play") == Reply::Resumed && engine.submit("sample capture") == Reply::Updated);
    for (unsigned i=0;i<100;++i) engine.sample();
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.submit("sample loop 2 100 8") == Reply::StudioArguments && engine.sampler().recording());
    assert(engine.submit("sample builtin") == Reply::Updated);
    assert(engine.submit("sample loop 2 100 8") == Reply::StudioArguments);
    std::puts("Take loop: exact tiling, overlap-add, signed extrema, period/seam, guards and session parity passed.");
}


void sampleCutPoints() {
    using Result = Terminal::TakeResult;
    Terminal engine(Sampler::wavRate), wrongRate(44100);
    Sampler source;
    Sampler::CutPoints result;
    result.start.frame = 123; result.end.frame = 456; result.radius = 42;
    auto unchanged = [&] { assert(result.start.frame == 123 && result.end.frame == 456 && result.radius == 42); };
    assert(engine.inspectCutPoints(result,10,100) == Result::Incomplete); unchanged();
    assert(wrongRate.inspectCutPoints(result,10,100) == Result::WrongRate); unchanged();
    source.record();
    for (unsigned i=0; i<Sampler::size; ++i) source.capture(0);
    uint8_t wav[Sampler::wavSize]{}, out[Sampler::wavSize]{};
    assert(source.writeTakeWav(wav,sizeof wav));
    const auto put = [&](unsigned i, int value) {
        uint16_t bits = uint16_t(value);
        wav[44+2*i] = uint8_t(bits); wav[45+2*i] = uint8_t(bits>>8);
    };
    for (unsigned i=0;i<Sampler::size;++i) put(i,1000);
    // Crossings with small retained values, intentionally at distinct nearby
    // boundaries. A zero inside the retained side is better than loud jumps.
    put(99,-32768); put(100,32767);
    put(103,-12); put(104,0); put(105,100);
    put(199,-200); put(200,300);
    put(202,0); put(203,-100);
    assert(engine.importTake(wav,sizeof wav) == Result::Ok);
    const auto before = save(engine);
    assert(engine.inspectCutPoints(result,100,200,8) == Result::Ok);
    assert(result.start.frame == 104 && result.start.crossing && result.start.before == -12 && result.start.after == 0);
    assert(result.end.frame == 203 && result.end.crossing && result.end.before == 0 && result.end.after == -100);
    assert(result.start.requested == 100 && result.end.requested == 200 && result.radius == 8);
    assert(engine.inspectCutPoints(result,100,200,0) == Result::Ok && result.start.frame == 100 && result.end.frame == 200);
    assert(result.start.before == -32768 && result.start.after == 32767);
    assert(engine.inspectCutPoints(result,500,520,4) == Result::Ok && result.start.frame == 500 && result.end.frame == 520);
    assert(!result.start.crossing && !result.end.crossing);
    assert(engine.inspectCutPoints(result,0,8192,0) == Result::Ok && !result.start.crossing && !result.end.crossing);
    assert(result.start.before == 0 && result.start.after == 1000 && result.end.before == 1000 && result.end.after == 0);
    assert(engine.inspectCutPoints(result,104,105,512) == Result::Ok && result.start.frame < result.end.frame);
    assert(engine.exportTake(out,sizeof out) == Result::Ok && !std::memcmp(wav,out,sizeof wav));
    const auto after = save(engine);
    assert(before.size == after.size && !std::memcmp(before.bytes,after.bytes,before.size));
    result = {}; result.start.frame = 123; result.end.frame = 456; result.radius = 42;
    assert(engine.inspectCutPoints(result,2,2) == Result::Invalid); unchanged();
    assert(engine.inspectCutPoints(result,0,8193) == Result::Invalid); unchanged();
    assert(engine.inspectCutPoints(result,0,8192,513) == Result::Invalid); unchanged();
    assert(engine.inspectCutPoints(result,UINT32_MAX,1) == Result::Invalid); unchanged();
    assert(engine.inspectCutPoints(result,0,8192,UINT32_MAX) == Result::Invalid); unchanged();
    assert(engine.submit("kick1 808 house1") == Reply::Started);
    assert(engine.inspectCutPoints(result,100,200) == Result::Busy); unchanged();
    assert(engine.submit("pause") == Reply::Paused);
    assert(engine.inspectCutPoints(result,100,200) == Result::Busy); unchanged();
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.submit("play") == Reply::Resumed && engine.submit("sample capture") == Reply::Updated);
    for (unsigned i=0;i<100;++i) engine.sample();
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.inspectCutPoints(result,100,200) == Result::Incomplete); unchanged();
    assert(engine.submit("sample builtin") == Reply::Updated);
    assert(engine.inspectCutPoints(result,100,200) == Result::Incomplete); unchanged();
    std::puts("Take cutpoints: signed zero-crossing selection, retained edge, bounded fallback, guards and read-only parity passed.");
}

void consoleWalkthrough() {
    ConsoleGuide guide;
    assert(!guide.active() && !guide.example());
    guide.begin();
    guide.observe(Reply::Empty);
    assert(guide.active() && !guide.example());
    guide.observe(Reply::PresetStarted);
    assert(!std::strcmp(guide.example(), "kick1 level down 20"));
    guide.submitted("kick1 level down 20");
    guide.observe(Reply::QueueFull);
    assert(!std::strcmp(guide.example(), "kick1 level down 20"));
    guide.submitted("tempo 140");
    guide.observe(Reply::Updated);
    assert(!std::strcmp(guide.example(), "kick1 level down 20"));
    guide.submitted(guide.example()); guide.observe(Reply::Updated);
    assert(!std::strcmp(guide.example(), "undo"));
    guide.submitted(guide.example()); guide.observe(Reply::LiveEditUndone);
    assert(!std::strcmp(guide.example(), "scene kick1 genre A1 ch1"));
    guide.submitted(guide.example()); guide.observe(Reply::QueuedBar);
    assert(guide.active() && !guide.example());
    guide.leave();
    assert(!guide.active());
    assert(!std::strcmp(consoleFeedback(Reply::Updated).prefix, "Applied"));
    assert(!std::strcmp(consoleFeedback(Reply::Queued).prefix, "Next beat"));
    assert(!std::strcmp(consoleFeedback(Reply::QueuedBar).prefix, "Next bar"));
    assert(!std::strcmp(consoleFeedback(Reply::Syntax).prefix, "Not applied: "));
    std::puts("Walkthrough: optional demo, confirmed steps, rejection, exit and display feedback passed.");
}

struct MotionCanvas {
    unsigned heads = 0;
    int firstX = -1, y = 0;
    std::string footer;
    void setCursor(int, int row) { y = row; }
    void setTextColor(unsigned) {}
    template<typename... A> void drawCircle(A...) {}
    template<typename... A> void drawFastHLine(A...) {}
    template<typename... A> void drawFastVLine(A...) {}
    void drawPixel(int x,int,unsigned) { if (firstX < 0) firstX = x; }
    void fillRoundRect(int x,int row,int,int,int,unsigned) {
        if (row == 18 && firstX < 0) firstX = x;
    }
    void fillCircle(int,int,int r,unsigned) { heads += r == 2 || r == 4; }
    void print(const char* str) { if (y >= 108) { footer += str; footer += '\n'; } }
    template<typename... A> void printf(const char* fmt,A... a) {
        char line[96];
        std::snprintf(line,sizeof line,fmt,a...);
        print(line);
    }
};

void visualMotion() {
    Terminal t(rate);
    assert(t.submit("kick1 808 house1") == Reply::Started);
    const auto status = t.status();
    const auto mix = t.mixerStatus();
    Visuals v;
    VisualState data;
    data.fraction = 0.5f;
    auto draw = [&] {
        MotionCanvas canvas;
        v.draw(canvas,data,status,mix,100);
        return canvas;
    };
    v.open("orbit");
    const auto orbit = draw();
    assert(orbit.heads && orbit.footer.find("P Still") != std::string::npos);
    assert(!v.key('p',status,mix));
    const auto still = draw();
    assert(!still.heads && still.footer.find("P Move") != std::string::npos);
    v.key('t',status,mix);
    const auto stepped = draw();
    assert(stepped.firstX == 59 && stepped.footer.find("P Move") != std::string::npos);
    assert(!v.key('f',status,mix));
    assert(!v.key('p',status,mix));
    const auto scroll = draw();
    assert(scroll.firstX == 64 && scroll.footer.find("P Still") != std::string::npos);
    v.key('o',status,mix);
    assert(draw().footer.find("Fold ") != std::string::npos);
    v.key('f',status,mix);
    assert(draw().footer.find("Full ") != std::string::npos);
}

int main() { hostSha256(); consoleWalkthrough(); visualMotion(); layerScene(); borrowedPadTie(); startup(); controls(); commands(); transport(); factorySongRecipes(); originalExerciseRecall(); savedSlotInfo(); savedSlotReservation(); immutableSetRehearsal(); boundedSmfWriter(); captureWavRoundTrip(); engineTakeTransfer(); sampleReverse(); sampleTakeEdits(); sampleFadeAndInspect(); sampleCrop(); sampleWaveform(); nativeFifoEvent(); sampleLoop(); sampleCutPoints(); library(); }
