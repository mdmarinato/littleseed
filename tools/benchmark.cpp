// Host regression measurements only. The speaker queue needs a physical ADV.
#include "../firmware/src/library.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <vector>

namespace {
constexpr unsigned rate = 22050, block = 256;
struct Block { int16_t samples[block]; };
struct Result {
    char command[32];
    unsigned id;
    double cost;
    uint32_t hash;
};

void print(const Result& result) {
    const auto& scene = seed::scenes[result.id];
    std::printf("  %-9s %.6f   %08x   %s / %s\n", result.command, result.cost,
                result.hash, scene.title, scene.variation);
}
}

int main() {
    std::ofstream file("build/benchmark.tsv");
    file << "command\tframes\tpcm_hash\tcpu_s\tcpu_s_per_audio_s\tscene\tvariation\n";
    std::vector<Result> results;
    double cpu = 0, audio = 0;
    for (const auto& bank : seed::collections) for (unsigned i = 0; i < bank.count; ++i) {
        seed::Terminal engine(rate);
        seed::Player player;
        Result result{};
        result.id = bank.offset + i;
        const auto& scene = seed::scenes[result.id];
        std::snprintf(result.command, sizeof result.command, "%s %c%u", bank.command, 'A' + i/8, i%8 + 1);
        if (player.submit(engine, result.command) != seed::Reply::PresetStarted || player.current != result.id) {
            std::fprintf(stderr, "Cannot launch %s\n", result.command);
            return 1;
        }
        // Render each complete scene, rounding up to the next hardware block.
        // Exclude launch, allocation, hashing and output from the timed section.
        const unsigned divisor = scene.bpm * block;
        std::vector<Block> pcm((scene.bars * rate * 240 + divisor - 1) / divisor);
        const auto start = std::clock();
        for (auto& b : pcm) player.render(engine, b.samples);
        const double elapsed = double(std::clock() - start) / CLOCKS_PER_SEC;
        const double duration = double(pcm.size() * block) / rate;
        cpu += elapsed;
        audio += duration;
        result.cost = elapsed / duration;
        result.hash = 2166136261u;
        for (const auto& b : pcm) for (auto sample : b.samples)
            result.hash = (result.hash ^ static_cast<uint16_t>(sample)) * 16777619u;
        results.push_back(result);
        file << result.command << '\t' << pcm.size() * block << '\t' << std::hex << std::setw(8)
             << std::setfill('0') << result.hash << std::dec << '\t' << elapsed << '\t' << result.cost
             << '\t' << scene.title << '\t' << scene.variation << '\n';
    }
    file.close();
    if (!file) return 1;
    std::printf("Host mono, %u Hz, %u frames/block. %zu scenes in build/benchmark.tsv\n"
                "%.4f CPU s / %.3f audio s = %.6f CPU s per audio s\n",
                rate, block, results.size(), cpu, audio, cpu / audio);
    std::puts("Trance (CPU s per audio s, PCM hash)");
    for (const auto& row : results) {
        const auto* title = seed::scenes[row.id].title;
        if (!std::strcmp(title, "Trance / Uplifting") || !std::strcmp(title, "Trance / Acid")) print(row);
    }
    std::sort(results.begin(), results.end(), [](const Result& a, const Result& b) { return a.cost > b.cost; });
    std::puts("Five highest costs");
    for (unsigned i = 0; i < 5; ++i) print(results[i]);
}
