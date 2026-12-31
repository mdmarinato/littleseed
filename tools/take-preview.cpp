// Host-only non-destructive audition, using the real Player's sampler studies.
#include "../firmware/src/library.h"
#include "take-transfer.h"
#include "take-edits.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace {
constexpr unsigned rate = seed::Sampler::wavRate;
constexpr unsigned frames = 2 * rate;
using Preview = std::array<uint8_t, 44 + 2 * frames>;

void little(Preview& wav, unsigned offset, uint32_t value, unsigned size) {
    for (unsigned i = 0; i < size; ++i) wav[offset + i] = uint8_t(value >> (8 * i));
}

bool render(seed::Terminal& engine, const char* scene, Preview& wav) {
    seed::Player player;
    if (player.submit(engine, scene) != seed::Reply::PresetStarted) return false;
    std::memcpy(wav.data(), "RIFF", 4);
    little(wav, 4, wav.size()-8, 4);
    std::memcpy(wav.data()+8, "WAVEfmt ", 8);
    little(wav, 16, 16, 4);
    little(wav, 20, 1, 2);
    little(wav, 22, 1, 2);
    little(wav, 24, rate, 4);
    little(wav, 28, rate*2, 4);
    little(wav, 32, 2, 2);
    little(wav, 34, 16, 2);
    std::memcpy(wav.data()+36, "data", 4);
    little(wav, 40, frames*2, 4);
    unsigned pos = 0;
    const auto append = [&](int16_t sample) {
        little(wav, 44 + 2*pos++, static_cast<uint16_t>(sample), 2);
    };
    int16_t block[256]{};
    while (frames-pos >= 256) {
        player.prepare(engine);
        player.render(engine, block);
        for (auto sample : block) append(sample);
    }
    while (pos < frames) {
        int16_t one[1]{};
        player.prepare(engine);
        player.render(engine, one);
        append(one[0]);
    }
    return true;
}

// A preview is intentionally not a canonical take. It is reproducible,
// so no recovery marker or automatic retry is needed. Stage and verify all
// bytes before a same-directory hard link; never overwrite existing output
// or stage, and leave a failed stage for explicit inspection.
bool publish(const take_store::fs::path& target, const Preview& rendered) {
    namespace fs = take_store::fs;
    using namespace take_store;
    if (target.filename().empty() || !pathAbsent(target)) {
        std::fputs("Preview path exists or conflicts. Nothing was replaced.\n", stderr);
        return false;
    }
    auto stage = target;
    stage += ".ls-preview-pending";
    std::error_code ec;
    if (!fs::create_directory(stage, ec) || ec) {
        std::fputs("Preview stage exists or unavailable. Nothing was published.\n", stderr);
        return false;
    }
    const auto file = stage / "preview.wav";
    Preview verified{};
    if (!writeExclusive(file, rendered) || !readExact(file, verified) || verified != rendered || !syncDirectory(stage)) {
        std::fprintf(stderr, "Preview incomplete. No final was published. Inspect %s.\n", stage.string().c_str());
        return false;
    }
    fs::create_hard_link(file, target, ec);
    if (ec) {
        std::fprintf(stderr, "Preview publish failed; existing output was not replaced. Inspect %s.\n", stage.string().c_str());
        return false;
    }
    if (!syncDirectory(parentOf(target)) || !fs::remove(file, ec) || ec ||
        !fs::remove(stage, ec) || ec || !syncDirectory(parentOf(target))) {
        std::fprintf(stderr, "Preview published, but syncing or cleanup remains pending: %s.\n", target.string().c_str());
        return false;
    }
    return true;
}

int usage() {
    std::fputs("Usage: take-preview INPUT.wav NEW.wav grain|slice ['sample crop START END FADE' ...]\n", stderr);
    return 1;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) return usage();
    const char* scene = !std::strcmp(argv[3], "grain") ? "study D2" :
                        !std::strcmp(argv[3], "slice") ? "study D4" : nullptr;
    if (!scene) return usage();
    seed::Terminal engine(rate);
    seed::TakeMailbox::Buffer bytes{};
    take_transfer::FileStorage source(argv[1]);
    seed::TakeController loader(bytes, source);
    if (!take_transfer::execute(engine, loader, seed::TakeController::Operation::Import)) {
        std::fputs("Invalid canonical input. Output was not opened.\n", stderr);
        return 1;
    }
    for (int i = 4; i < argc; ++i) {
        if (!take_edits::allowed(argv[i]) || engine.submit(argv[i]) != seed::Reply::Updated) {
            std::fprintf(stderr, "Preview edit %d rejected. Output was not opened.\n", i-3);
            return 1;
        }
    }
    Preview rendered{};
    if (!render(engine, scene, rendered) || !publish(argv[2], rendered)) return 1;
    std::printf("Preview: %s (%s), %u frames at %u Hz. Original unchanged.\n", argv[3], scene, frames, rate);
    return 0;
}
