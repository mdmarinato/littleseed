// Host-only record sizing audit. No NVS, device, private records or audio
// output; measures actual factory bytes and synthetic Session save/load.
#include "../firmware/src/library.h"
#include "../firmware/src/native_fifo.h"
#include "set-rehearsal.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
using namespace seed;
constexpr unsigned rate=22050;
void require(bool condition,const char* message) {
    if(condition) return;
    std::fprintf(stderr,"session-budget: %s\n",message);std::exit(1);
}
void command(Terminal& engine,const std::string& line) {
    const auto reply=engine.submit(line.c_str());
    require(reply==Reply::Updated || reply==Reply::Started || reply==Reply::PresetStarted ||
            reply==Reply::Stopped || reply==Reply::DroneStarted || reply==Reply::SessionReset,
            line.c_str());
}
Session snapshot(Terminal& engine,Hotkeys& keys) {
    Session record;
    record.packKeys(keys);
    require(record.save(engine) && record.size<=Session::capacity,"save failed");
    Terminal check(rate);Hotkeys restored;
    require(record.load(check) && record.restoreKeys(restored),"session roundtrip failed");
    return record;
}
void statistics(const char* label,std::vector<unsigned> sizes) {
    require(!sizes.empty(),"empty record distribution");
    std::sort(sizes.begin(),sizes.end());
    uint64_t total=0;for(auto n:sizes) total+=n;
    std::printf("%s: count=%zu min=%u median=%u p95=%u max=%u total=%llu\n",
                label,sizes.size(),sizes.front(),sizes[sizes.size()/2],sizes[(sizes.size()*95+99)/100-1],
                sizes.back(),static_cast<unsigned long long>(total));
}
void factoryRecords() {
    Terminal engine(rate);
    std::vector<unsigned> sizes,repacked;
    for(const auto& scene:scenes) {
        require(scene.size && scene.size<=Session::capacity,"factory record size bound");
        Session record;
        record.size=scene.size;std::memcpy(record.bytes,scene.data,scene.size);
        Hotkeys keys;
        require(record.load(engine) && record.restoreKeys(keys),"factory record invalid");
        sizes.push_back(record.size);
        repacked.push_back(snapshot(engine,keys).size);
    }
    statistics("factory-records",sizes);statistics("factory-resaved",repacked);
}

// Host feasibility model only: fixed 8KiB two-record arena, no Terminal,
// pointers, allocation or second draft in the retained object. An admitted
// pair cannot be replaced until explicit clear. The validation callback
// stands in for a future read-only owner ACK; the actual audit uses a
// disposable host engine because Session::validate is private today.
class PackedPair {
public:
    static constexpr unsigned capacity=8192;
    enum class Source:uint8_t {Mix,FactoryBuiltin};
    struct Ref {uint16_t offset=0,size=0,bpm=0;Source source=Source::Mix;uint32_t digest=0;};
    bool begin() {
        if(state_!=State::Empty) return false;
        state_=State::Filling;return true;
    }
    template<class Validate> bool append(const Session& source,Source kind,Validate validate) {
        if(state_!=State::Filling) return false;
        if(count_==2 || !source.size || source.size>Session::capacity ||
           source.size>capacity-used_) {clear();return false;}
        auto* record=bytes_.data()+used_;
        std::memcpy(record,source.bytes,source.size);
        unsigned bpm=0;
        if(!validate(record,source.size,kind,bpm) || bpm<40 || bpm>240) {clear();return false;}
        const auto digest=hash(record,source.size);
        refs_[count_++]={uint16_t(used_),uint16_t(source.size),uint16_t(bpm),kind,digest};
        used_+=uint16_t(source.size);return true;
    }
    bool seal() {
        if(state_!=State::Filling || count_!=2) return false;
        state_=State::Ready;return true;
    }
    bool ready() const {return state_==State::Ready;}
    unsigned used() const {return ready()?used_:0;}
    const Ref* ref(unsigned n) const {return ready() && n<2?&refs_[n]:nullptr;}
    const uint8_t* record(unsigned n) const {
        const auto* r=ref(n);
        return r?bytes_.data()+r->offset:nullptr;
    }
    void clear() {state_=State::Empty;count_=0;used_=0;refs_={};}
    static uint32_t hash(const uint8_t* bytes,unsigned size) {
        uint32_t value=2166136261u;
        for(unsigned i=0;i<size;++i) value=(value^bytes[i])*16777619u;
        return value;
    }
private:
    enum class State:uint8_t {Empty,Filling,Ready};
    std::array<uint8_t,capacity> bytes_{};
    std::array<Ref,2> refs_{};
    uint16_t used_=0;
    uint8_t count_=0;
    State state_=State::Empty;
};
static_assert(sizeof(PackedPair)<=8240,"packed proof exceeds 8KiB + small metadata");
void packedPairProof(const Session& heavy,const Session& medium) {
    Session factory;
    const auto& largest=*std::max_element(std::begin(scenes),std::end(scenes),
                                         [](const Scene& a,const Scene& b){return a.size<b.size;});
    factory.size=largest.size;std::memcpy(factory.bytes,largest.data,largest.size);
    Session mutableHeavy=heavy,mutableFactory=factory;
    Terminal scratch(rate);
    using Source=PackedPair::Source;
    const auto validate=[&](const uint8_t* bytes,unsigned size,Source source,unsigned& bpm) {
        if(!Session::loadBytes(scratch,bytes,size)) return false;
        // User mix Session never retains the captured PCM. Never admit a
        // sample patch or lock by silently substituting the builtin.
        if(source==Source::Mix) {
            const auto& data=scratch.studio();
            for(const auto& lane:data.lanes) if(lane.patch[Osc]>=6) return false;
            for(unsigned i=0;i<data.count;++i)
                if(data.locks[i].param==Osc && data.locks[i].value>=6) return false;
        }
        if(scratch.submit("play")!=Reply::Resumed ||
           !scratch.midiClockState().active) return false;
        bpm=scratch.status().bpm;return true;
    };
    PackedPair pair;
    require(pair.begin() && pair.append(mutableHeavy,Source::Mix,validate) && !pair.seal() && !pair.record(0) &&
            pair.append(mutableFactory,Source::FactoryBuiltin,validate) && pair.seal(),
            "packed pair not admitted");
    const unsigned used=pair.used();
    const uint32_t digest=pair.ref(0)->digest;
    mutableHeavy.bytes[0]^=1;mutableFactory.bytes[0]^=1;
    require(!pair.begin() && !pair.append(mutableHeavy,Source::Mix,validate) && pair.ready(),"ready pair was replaced");
    require(pair.ref(0)->digest==digest && PackedPair::hash(pair.record(0),pair.ref(0)->size)==digest &&
            !std::memcmp(pair.record(0),heavy.bytes,heavy.size) && !std::memcmp(pair.record(1),factory.bytes,factory.size),
            "retained pair changed after source mutation");
    // Direct Session/API parity, not a claim about a target owner queue.
    // The packed arena remains read-only through both simulated bar changes.
    Terminal packed(rate),direct(rate);Player player;
    uint32_t pcm=2166136261u;unsigned frames=0;
    for(unsigned i=0;i<2;++i) {
        const auto* ref=pair.ref(i);
        const auto& original=i?factory:heavy;
        unsigned bpm=0;
        require(validate(pair.record(i),ref->size,ref->source,bpm) && bpm==ref->bpm,"packed source invalid");
        require(Session::loadBytes(packed,pair.record(i),ref->size) &&
                Session::loadBytes(direct,original.bytes,original.size) &&
                packed.submit("play")==Reply::Resumed && direct.submit("play")==Reply::Resumed,
                "packed/native source launch");
        unsigned left=(rate*240u+bpm-1)/bpm;
        frames+=left;
        while(left>=256) {
            int16_t block[256]{};player.render(packed,block);
            for(auto sample:block) {
                require(sample==int16_t(direct.sample()*32767),"packed PCM differs");
                pcm=(pcm^uint16_t(sample))*16777619u;
            }
            left-=256;
        }
        while(left) {
            --left;int16_t one[1]{};player.render(packed,one);
            require(one[0]==int16_t(direct.sample()*32767),"packed final PCM differs");
            pcm=(pcm^uint16_t(one[0]))*16777619u;
        }
        require(!packed.untilBar() && !direct.untilBar(),"packed bar edge failed");
    }
    require(PackedPair::hash(pair.record(0),pair.ref(0)->size)==digest,"arena changed during rendering");
    pair.clear();
    require(pair.begin() && pair.append(heavy,Source::Mix,validate) && !pair.append(medium,Source::Mix,validate) &&
            !pair.ready() && !pair.record(0),"oversized pair was exposed");
    require(pair.begin() && pair.append(heavy,Source::Mix,validate) && !pair.append(mutableFactory,Source::FactoryBuiltin,validate) &&
            !pair.ready() && !pair.record(0),"corrupt second source was exposed");
    Terminal sample(rate);Hotkeys keys;
    command(sample,"pad1 sine house1");command(sample,"stop");command(sample,"patch 1 osc 6");
    const auto sampleMix=snapshot(sample,keys);
    require(pair.begin() && !pair.append(sampleMix,Source::Mix,validate) && !pair.record(0),
            "unbound sampler mix was admitted");
    command(sample,"patch 1 osc 0");command(sample,"lock 1 1 osc 7");
    const auto sampleLock=snapshot(sample,keys);
    require(pair.begin() && !pair.append(sampleLock,Source::Mix,validate) && !pair.record(0),
            "unbound sampler lock was admitted");
    Session invalid=heavy;
    invalid.size=Session::capacity+1;
    require(pair.begin() && !pair.append(invalid,Source::Mix,validate) && !pair.record(0),"overlong source was exposed");
    invalid.size=7;
    require(pair.begin() && !pair.append(invalid,Source::Mix,validate) && !pair.record(0),"truncated source was exposed");

    std::printf("packed-pair-host-proof: object_bytes=%zu capacity=%u heavy_plus_factory=%u remaining=%u "
                "oversized_pair=%u rejected; corrupt/stale/replace/sample guards pass; frames=%u pcm=%08x\n",
                sizeof(PackedPair),PackedPair::capacity,used,PackedPair::capacity-used,heavy.size+medium.size,frames,unsigned(pcm));
}
void syntheticRecords() {
    Terminal engine(rate);
    Hotkeys keys;
    std::printf("empty: bytes=%u\n",snapshot(engine,keys).size);
    for(const char* preset:{"preset acid","preset house","preset dusk"}) {
        command(engine,preset);command(engine,"stop");
        std::printf("%s: bytes=%u\n",preset,snapshot(engine,keys).size);
    }
    command(engine,"preset empty");command(engine,"tempo 137");
    command(engine,"pad1 sine house1");command(engine,"stop");
    for(unsigned i=2;i<=8;++i) command(engine,"pad"+std::to_string(i)+" sine house1");
    for(unsigned channel=1;channel<=8;++channel) {
        std::string rhythm="rhythm "+std::to_string(channel)+" 64";
        for(unsigned step=1;step<=64;++step) rhythm+=" "+std::to_string(step);
        command(engine,rhythm);
        for(unsigned step=1;step<=64;++step)
            command(engine,"hit "+std::to_string(channel)+" "+std::to_string(step)+" velocity 80");
    }
    command(engine,"map 1 tune 25");command(engine,"map 1 cutoff 40");
    unsigned tracks=0,edited=0;
    const auto mixer=engine.mixerStatus();
    for(unsigned channel=0;channel<8;++channel) {
        tracks+=mixer.channels[channel].trackId!=0;
        for(const auto& step:engine.studio().lanes[channel].steps) edited+=step.edited();
    }
    require(tracks==8 && edited==512 && engine.studio().count==128,"dense pattern incomplete");
    std::printf("dense-pattern: tracks=%u edited_steps=%u locks=%u bytes=%u\n",
                tracks,edited,engine.studio().count,snapshot(engine,keys).size);
    command(engine,"drone1 additive cosmic1 voices 6");
    command(engine,"drone2 additive cosmic2 voices 6");
    for(unsigned drone=1;drone<=2;++drone)
        for(unsigned i=0;i<10;++i) command(engine,"drone"+std::to_string(drone)+" save "+std::to_string(i));
    const auto withDrones=snapshot(engine,keys);
    std::printf("dense-drone-slots: bytes=%u drone_slots=20\n",withDrones.size);
    std::string macro="pad1 level 50";
    while(macro.size()+14<=240) macro+=";pad1 level 50";
    unsigned binds=0;
    for(char key:std::string("+-1234567890")) {
        const std::string line=std::string("bind fn ")+key+" "+macro;
        require(line.size()<lineCapacity,"macro exceeds console line");
        require(!std::strcmp(keys.configure(line.c_str()),"Hotkey saved"),"hotkey fixture rejected");
        ++binds;
    }
    const auto heavy=snapshot(engine,keys);
    std::printf("dense-hotkeys: bytes=%u bindings=%u command_bytes_each=%zu remaining_record_capacity=%u\n",
                heavy.size,binds,macro.size(),Session::capacity-heavy.size);
    Terminal metadataOwner(rate);
    command(metadataOwner,"preset acid");command(metadataOwner,"stop");
    Session::Info info{};
    require(Session::inspectStopped(metadataOwner,heavy.bytes,heavy.size,info)==Session::InfoResult::Ok &&
            info.bytes==heavy.size && info.bpm==137 && info.tracks==8 && !info.sampleReference &&
            metadataOwner.status().stopped && metadataOwner.status().bpm==136,"dense read-only slot inspection");
    std::printf("dense-inspection: bytes=%u bpm=%u tracks=%u sample_ref=%u source=%08x\n",
                unsigned(info.bytes),unsigned(info.bpm),unsigned(info.tracks),unsigned(info.sampleReference),unsigned(info.sourceHash));
    // This uses the existing host set design, NOT an extra engine on target.
    // Two retained snapshots are immutable even after slot bytes are changed;
    // corrupt or truncated candidates cannot replace the last admitted draft.
    set_rehearsal::Slots slots{};
    slots[0]=heavy;slots[1]=withDrones;
    set_rehearsal::Plan plan;
    require(plan.prepare("mix1:1 mix2:1",slots)==set_rehearsal::Result::Ok,"two-mix draft preflight failed");
    set_rehearsal::Render before{},after{};
    require(plan.rehearse(before),"two-mix draft rehearsal failed");
    slots[0].bytes[slots[0].size-1]^=1;
    slots[1].size=7;
    require(plan.prepare("mix2:1 mix1:1",slots)==set_rehearsal::Result::Session,"invalid candidate admitted");
    require(plan.rehearse(after) && before.pcm==after.pcm && before.section==after.section,"immutable draft changed");
    std::printf("two-mix-host-preflight: frames=%u pcm=%08x retained_record_bytes=%u\n",
                plan.frames(),unsigned(before.pcm),heavy.size+withDrones.size);
    packedPairProof(heavy,withDrones);
}
}
int main() {
    std::printf("host-abi-only: Session=%zu two_Session=%zu Terminal=%zu NativeEvent=%zu Hotkeys=%zu capacity=%u\n",
                sizeof(seed::Session),2*sizeof(seed::Session),sizeof(seed::Terminal),sizeof(seed::NativeEvent),
                sizeof(seed::Hotkeys),seed::Session::capacity);
    factoryRecords();syntheticRecords();return 0;
}
