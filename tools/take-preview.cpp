// Host-only non-destructive audition, using the real Player's sampler studies.
#include "take-audition.h"
#include "take-transfer.h"
#include "take-edits.h"
#include "preview-stats.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace {
using namespace take_audition;
constexpr unsigned editedStart = frames + gap;
constexpr unsigned comparisonFrames = reelFrames<2>;
using Preview = Reel<1>;
using Comparison = Reel<2>;

int usage() {
    std::fputs("Usage: take-preview INPUT.wav NEW.wav grain|slice ['sample crop START END FADE' ...]\n"
               "       take-preview INPUT.wav NEW.wav grain|slice --ab 'sample crop START END FADE' [...]\n", stderr);
    return 1;
}
bool applyEdits(seed::Terminal& engine, int first, int argc, char** argv) {
    for (int i = first; i < argc; ++i) {
        if (!take_edits::allowed(argv[i]) || engine.submit(argv[i]) != seed::Reply::Updated) {
            std::fprintf(stderr, "Preview edit %d rejected. Output was not opened.\n", i-first+1);
            return false;
        }
    }
    return true;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) return usage();
    const char* scene = sceneFor(argv[3]);
    if (!scene) return usage();
    const bool ab = argc >= 5 && !std::strcmp(argv[4], "--ab");
    if (ab && argc < 6) return usage();
    seed::Terminal engine(rate);
    seed::TakeMailbox::Buffer bytes{};
    take_transfer::FileStorage source(argv[1]);
    seed::TakeController loader(bytes, source);
    if (!take_transfer::execute(engine, loader, seed::TakeController::Operation::Import)) {
        std::fputs("Invalid canonical input. Output was not opened.\n", stderr);
        return 1;
    }
    if (ab) {
        // Load one canonical snapshot only. A fresh independent engine
        // starts from identical source bytes, not an already-rendered
        // state or a re-read of a possibly changed file.
        seed::Terminal edited(rate);
        if (edited.importTake(bytes.data(), bytes.size()) != seed::Terminal::TakeResult::Ok ||
            !applyEdits(edited, 5, argc, argv)) return 1;
        Comparison rendered{}; // exact digital silence between the sections
        header(rendered);
        if (!render(engine, scene, rendered) || !render(edited, scene, rendered, editedStart) ||
            !publish(argv[2], rendered)) return 1;
        std::printf("Preview A/B: %s (%s), original=[0,%u) silence=[%u,%u) edited=[%u,%u), rate=%u. Original unchanged.\n",
                    argv[3], scene, frames, frames, editedStart, editedStart, comparisonFrames, rate);
        preview_stats::print(preview_stats::compare(rendered.data()+44, rendered.data()+44+2*editedStart, frames), frames);
        return 0;
    }
    if (!applyEdits(engine, 4, argc, argv)) return 1;
    Preview rendered{};
    header(rendered);
    if (!render(engine, scene, rendered) || !publish(argv[2], rendered)) return 1;
    std::printf("Preview: %s (%s), %u frames at %u Hz. Original unchanged.\n", argv[3], scene, frames, rate);
    return 0;
}
