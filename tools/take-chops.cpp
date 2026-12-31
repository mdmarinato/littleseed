// Host-only immutable source-bound chop maps and explicit canonical export.
#include "chop-map.h"
#include "take-transfer.h"
#include "take-inspect.h"
#include <cstdio>
#include <cstring>

namespace {
int usage() {
    std::fputs("Usage:\n"
               "  take-chops create INPUT.wav NEW.chops START END [START END ...]\n"
               "  take-chops grid INPUT.wav NEW.chops START END COUNT\n"
               "  take-chops list INPUT.wav MAP.chops\n"
               "  take-chops export INPUT.wav MAP.chops SLOT NEW.wav [FADE]\n", stderr);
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
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) return usage();
    const bool create = !std::strcmp(argv[1],"create"), grid = !std::strcmp(argv[1],"grid");
    const bool list = !std::strcmp(argv[1],"list"), exporting = !std::strcmp(argv[1],"export");
    if (!((create && argc>=6 && (argc-4)%2==0 && (argc-4)/2<=int(chop_map::capacity)) ||
          (grid && argc==7) || (list && argc==4) || (exporting && (argc==6 || argc==7)))) return usage();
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
    unsigned slot, fade = 0;
    if (!number(argv[4],slot) || !slot || slot>map.count ||
        (argc==7 && !number(argv[6],fade))) return usage();
    const auto& region = map.regions[slot-1];
    char command[64];
    std::snprintf(command,sizeof command,"sample crop %u %u %u",region.start,region.end,fade);
    seed::Terminal engine(seed::Sampler::wavRate);
    if (engine.importTake(bytes.data(),bytes.size()) != seed::Terminal::TakeResult::Ok ||
        engine.submit(command) != seed::Reply::Updated) {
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
