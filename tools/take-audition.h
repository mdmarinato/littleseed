#pragma once
#include "../firmware/src/library.h"
#include "take-store.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <memory>

namespace take_audition {

constexpr unsigned rate = seed::Sampler::wavRate;
constexpr unsigned frames = 2 * rate;
constexpr unsigned gap = rate / 4; // exact integer frames, about 250 ms
template<unsigned Count>
constexpr unsigned reelFrames = Count*frames+(Count-1)*gap;
template<unsigned Count>
using Reel = std::array<uint8_t,44+2*reelFrames<Count>>;
inline const char* sceneFor(const char* mode) {
    return !std::strcmp(mode,"grain") ? "study D2" : !std::strcmp(mode,"slice") ? "study D4" : nullptr;
}

template<class Bytes>
void little(Bytes& wav, unsigned offset, uint32_t value, unsigned size) {
    for (unsigned i = 0; i < size; ++i) wav[offset + i] = uint8_t(value >> (8 * i));
}

template<class Bytes>
void header(Bytes& wav) {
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
    little(wav, 40, wav.size()-44, 4);
}

template<size_t N, class Configure>
bool renderConfigured(seed::Terminal& engine, const char* scene, std::array<uint8_t, N>& wav, unsigned offset, Configure configure) {
    if (offset > (N-44)/2 || frames > (N-44)/2-offset) return false;
    seed::Player player;
    if (player.submit(engine, scene) != seed::Reply::PresetStarted || !configure(engine, player)) return false;
    unsigned pos = 0;
    const auto append = [&](int16_t sample) {
        little(wav, 44 + 2*(offset + pos++), static_cast<uint16_t>(sample), 2);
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

template<size_t N>
bool render(seed::Terminal& engine, const char* scene, std::array<uint8_t, N>& wav, unsigned offset = 0) {
    return renderConfigured(engine,scene,wav,offset,[](seed::Terminal&,seed::Player&) {return true;});
}

// A preview/export is intentionally not a canonical take. It is reproducible,
// so no recovery marker or automatic retry is needed. Stage and verify all
// bytes before a same-directory hard link; never overwrite existing output
// or stage, and leave a failed stage for explicit inspection.
template<class Bytes>
bool publish(const take_store::fs::path& target, const Bytes& rendered,
             const char* stageSuffix=".ls-preview-pending", const char* stageFile="preview.wav",
             const char* label="Preview") {
    namespace fs = take_store::fs;
    using namespace take_store;
    if (target.filename().empty() || !pathAbsent(target)) {
        std::fprintf(stderr,"%s path exists or conflicts. Nothing was replaced.\n",label);
        return false;
    }
    auto stage = target;
    stage += stageSuffix;
    auto verified = std::make_unique<Bytes>(rendered);
    std::error_code ec;
    if (!fs::create_directory(stage, ec) || ec) {
        std::fprintf(stderr,"%s stage exists or unavailable. Nothing was published.\n",label);
        return false;
    }
    const auto file = stage / stageFile;
    if (!writeExclusive(file, rendered) || !readExact(file, *verified) || *verified != rendered || !syncDirectory(stage)) {
        std::fprintf(stderr, "%s incomplete. No final was published. Inspect %s.\n", label, stage.string().c_str());
        return false;
    }
    fs::create_hard_link(file, target, ec);
    if (ec) {
        std::fprintf(stderr, "%s publish failed; existing output was not replaced. Inspect %s.\n", label, stage.string().c_str());
        return false;
    }
    if (!syncDirectory(parentOf(target)) || !fs::remove(file, ec) || ec ||
        !fs::remove(stage, ec) || ec || !syncDirectory(parentOf(target))) {
        std::fprintf(stderr, "%s published, but syncing or cleanup remains pending: %s.\n", label, target.string().c_str());
        return false;
    }
    return true;
}

} // namespace take_audition
