// Host-only immutable source-bound chop maps and explicit canonical export.
#include "chop-map.h"
#include "take-transfer.h"
#include "take-inspect.h"
#include "take-audition.h"
#include <cstdio>
#include <cstring>

namespace {
int usage() {
    std::fputs("Usage:\n"
               "  take-chops create INPUT.wav NEW.chops START END [START END ...]\n"
               "  take-chops grid INPUT.wav NEW.chops START END COUNT\n"
               "  take-chops list INPUT.wav MAP.chops\n"
               "  take-chops export INPUT.wav MAP.chops SLOT NEW.wav [FADE]\n"
               "  take-chops audition INPUT.wav MAP.chops SLOT NEW.wav grain|slice [FADE]\n"
               "  take-chops reel INPUT.wav MAP.chops NEW.wav grain|slice [FADE]\n", stderr);
    return 1;
}
bool number(const char* text, unsigned& value) {
    return take_inspect::frame(text,value) && !*text;
}
void print(const chop_map::Map& map) {
    std::printf("chops: count=%u source_crc=%08x frames=%u rate=%u\n", map.count, unsigned(map.sourceCrc),
                seed::Sampler::size, seed::Sampler::wavRate);
    for (unsigned i=0;i<map.count;++i) {
        const auto& region = map.regions[i];
        std::printf("chop[%u]: start=%u end=%u length=%u\n",i+1,region.start,region.end,region.end-region.start);
    }
}
bool loadChop(seed::Terminal& engine, const seed::TakeMailbox::Buffer& bytes, const chop_map::Region& region, unsigned fade) {
    char command[64];
    std::snprintf(command,sizeof command,"sample crop %u %u %u",region.start,region.end,fade);
    return engine.importTake(bytes.data(),bytes.size()) == seed::Terminal::TakeResult::Ok &&
           engine.submit(command) == seed::Reply::Updated;
}

template<unsigned Count>
bool audition(const seed::TakeMailbox::Buffer& source, const chop_map::Map& map, unsigned first,
              unsigned fade, const char* output, const char* mode, const char* scene) {
    using namespace take_audition;
    // Validate the entire selected bank before beginning any render. Each
    // segment starts in a fresh owner from exactly the same source snapshot.
    for (unsigned i=0;i<Count;++i) {
        const auto& region = map.regions[first+i];
        if (fade > (region.end-region.start)/2) {
            std::fputs("Chop audition fade exceeds half a selected region. Output was not opened.\n",stderr);
            return false;
        }
    }
    auto wav = std::make_unique<Reel<Count>>();
    header(*wav);
    for (unsigned i=0;i<Count;++i) {
        seed::Terminal engine(rate);
        if (!loadChop(engine,source,map.regions[first+i],fade) ||
            !render(engine,scene,*wav,i*(frames+gap))) {
            std::fputs("Chop audition rejected. Output was not opened.\n",stderr);
            return false;
        }
    }
    if (!publish(output,*wav)) return false;
    std::printf("chop-audition: mode=%s count=%u frames=%u gap=%u rate=%u fade=%u\n",
                mode,Count,reelFrames<Count>,Count==1 ? 0u : gap,rate,fade);
    for (unsigned i=0;i<Count;++i) {
        const auto& region = map.regions[first+i];
        const unsigned offset = i*(frames+gap);
        std::printf("segment[%u]: chop=%u start=%u end=%u preview_start=%u preview_end=%u\n",
                    i+1,first+i+1,region.start,region.end,offset,offset+frames);
    }
    return true;
}

bool auditionBank(const seed::TakeMailbox::Buffer& source, const chop_map::Map& map, unsigned count,
                  unsigned first, unsigned fade, const char* output, const char* mode) {
    const char* scene = take_audition::sceneFor(mode);
    if (!scene || !count || first >= map.count || count > map.count-first) return false;
    switch (count) {
        case 1: return audition<1>(source,map,first,fade,output,mode,scene);
        case 2: return audition<2>(source,map,first,fade,output,mode,scene);
        case 3: return audition<3>(source,map,first,fade,output,mode,scene);
        case 4: return audition<4>(source,map,first,fade,output,mode,scene);
        case 5: return audition<5>(source,map,first,fade,output,mode,scene);
        case 6: return audition<6>(source,map,first,fade,output,mode,scene);
        case 7: return audition<7>(source,map,first,fade,output,mode,scene);
        case 8: return audition<8>(source,map,first,fade,output,mode,scene);
        default: return false;
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) return usage();
    const bool create = !std::strcmp(argv[1],"create"), grid = !std::strcmp(argv[1],"grid");
    const bool list = !std::strcmp(argv[1],"list"), exporting = !std::strcmp(argv[1],"export");
    const bool auditioning = !std::strcmp(argv[1],"audition"), reel = !std::strcmp(argv[1],"reel");
    if (!((create && argc>=6 && (argc-4)%2==0 && (argc-4)/2<=int(chop_map::capacity)) ||
          (grid && argc==7) || (list && argc==4) || (exporting && (argc==6 || argc==7)) ||
          (auditioning && (argc==7 || argc==8)) || (reel && (argc==6 || argc==7)))) return usage();
    seed::TakeMailbox::Buffer bytes{};
    take_transfer::FileStorage source(argv[2]);
    if (source.read(bytes) != seed::TakeStorage::Result::Ok) {
        std::fputs("Invalid canonical source. Nothing was written.\n",stderr);
        return 1;
    }
    chop_map::Map map{};
    map.sourceCrc = take_store::checksum(bytes);
    if (create || grid) {
        if (create) {
            map.count = unsigned((argc-4)/2);
            for (unsigned i=0;i<map.count;++i)
                if (!take_inspect::range(argv[4+2*i],argv[5+2*i],map.regions[i].start,map.regions[i].end)) return usage();
        } else {
            unsigned start,end,count;
            if (!take_inspect::range(argv[4],argv[5],start,end) || !number(argv[6],count) ||
                !chop_map::grid(map,start,end,count)) return usage();
        }
        if (!chop_map::valid(map)) {
            std::fputs("Invalid ordered chop regions. Nothing was written.\n",stderr);
            return 1;
        }
        if (!chop_map::publish(argv[3],map)) {
            std::fputs("Map not fully published; existing paths were not replaced. Inspect any pending stage.\n",stderr);
            return 1;
        }
        print(map);
        return 0;
    }
    if (!chop_map::read(argv[3],map.sourceCrc,map)) {
        std::fputs("Invalid, damaged or stale chop map for this source. Nothing was written.\n",stderr);
        return 1;
    }
    if (list) {
        print(map);
        return 0;
    }
    if (auditioning || reel) {
        unsigned slot = 1, fade = 0;
        const int outputArg = auditioning ? 5 : 4, modeArg = outputArg+1;
        if ((auditioning && (!number(argv[4],slot) || !slot || slot>map.count)) ||
            !take_audition::sceneFor(argv[modeArg]) ||
            (argc>modeArg+1 && !number(argv[modeArg+1],fade))) return usage();
        return auditionBank(bytes,map,reel ? map.count : 1,slot-1,fade,argv[outputArg],argv[modeArg]) ? 0 : 1;
    }
    unsigned slot, fade = 0;
    if (!number(argv[4],slot) || !slot || slot>map.count ||
        (argc==7 && !number(argv[6],fade))) return usage();
    const auto& region = map.regions[slot-1];
    seed::Terminal engine(seed::Sampler::wavRate);
    if (!loadChop(engine,bytes,region,fade)) {
        std::fputs("Chop export rejected. Destination was not opened.\n",stderr);
        return 1;
    }
    take_transfer::FileStorage destination(argv[5]);
    seed::TakeController saver(bytes,destination);
    if (!take_transfer::execute(engine,saver,seed::TakeController::Operation::Export) || !saver.commitExport() ||
        saver.status().phase != seed::TakeController::Phase::Finished ||
        saver.status().outcome != seed::TakeController::Outcome::Success) {
        std::fputs("Chop not fully published; existing paths were not replaced. Inspect any pending stage.\n",stderr);
        return 1;
    }
    std::printf("Exported chop %u [%u,%u) fade=%u to %s. Source and map unchanged.\n",slot,region.start,region.end,fade,argv[5]);
    return 0;
}
