#include "../firmware/src/terminal.h"
#include "take-transfer.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr unsigned rate = 22050;

void writeLE(std::FILE* file, uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) std::fputc(static_cast<unsigned char>(value >> (8 * i)), file);
}

bool loadTake(seed::Terminal& engine, const char* path) {
    seed::TakeMailbox::Buffer bytes{};
    auto* file = std::fopen(path, "rb");
    if (!file) return false;
    const bool exact = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size() &&
                       std::fgetc(file) == EOF && !std::ferror(file);
    const bool closed = std::fclose(file) == 0;
    return exact && closed && take_transfer::execute(engine, seed::TakeMailbox::Operation::Import, bytes);
}

int usage() {
    std::fputs("Usage: render OUTPUT.wav SECONDS 'kick1 808 techno4; kick2 sub techno4'\n"
               "       render OUTPUT.wav SECONDS 'bass1 303 house1' --take TAKE.wav --edit 'patch 1 osc 6'\n"
               "       --take is optional; each --edit applies one console edit before rendering.\n", stderr);
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 4 || (argc - 4) % 2) return usage();
    char* end;
    const unsigned long seconds = std::strtoul(argv[2], &end, 10);
    if (*end || seconds < 1 || seconds > 300) {
        std::fputs("Set the duration to 1-300 seconds.\n", stderr);
        return 1;
    }

    const char* take = nullptr;
    for (int i = 4; i < argc; i += 2) {
        if (!std::strcmp(argv[i], "--take") && !take) take = argv[i + 1];
        else if (std::strcmp(argv[i], "--edit")) return usage();
    }
    seed::Terminal engine(rate);
    // The sample must enter the engine while quiescent, before launching
    // any voices. Never allow a noncanonical file to open the output.
    if (take && !loadTake(engine, take)) {
        std::fputs("Invalid canonical take. Run capture-wav import first. Output was not opened.\n", stderr);
        return 1;
    }
    const auto reply = engine.submit(argv[3]);
    if (reply != seed::Reply::Started && reply != seed::Reply::DroneStarted && reply != seed::Reply::PresetStarted) {
        std::fprintf(stderr, "Expected a playable command. %s\n", seed::message(reply));
        return 1;
    }
    for (int i = 4; i < argc; i += 2) {
        if (std::strcmp(argv[i], "--edit")) continue;
        const auto edit = engine.submit(argv[i + 1]);
        if (edit != seed::Reply::Updated && edit != seed::Reply::Queued && edit != seed::Reply::QueuedBar) {
            std::fprintf(stderr, "Edit rejected: %s. Output was not opened.\n", seed::message(edit));
            return 1;
        }
    }

    // Keep the original three-argument demo invocation repeatable. The new
    // audition path is exclusive, even if output is the input take itself.
    auto* file = std::fopen(argv[1], argc > 4 ? "wbx" : "wb");
    if (!file) {
        std::fputs("Could not open output. Existing files were left intact in audition mode.\n", stderr);
        return 1;
    }
    const unsigned frames = rate * seconds;
    const unsigned byteCount = frames * 2;
    std::fwrite("RIFF", 1, 4, file);
    writeLE(file, 36 + byteCount, 4);
    std::fwrite("WAVEfmt ", 1, 8, file);
    writeLE(file, 16, 4);
    writeLE(file, 1, 2); // PCM format
    writeLE(file, 1, 2); // mono
    writeLE(file, rate, 4);
    writeLE(file, rate * 2, 4);
    writeLE(file, 2, 2);
    writeLE(file, 16, 2);
    std::fwrite("data", 1, 4, file);
    writeLE(file, byteCount, 4);
    for (unsigned i = 0; i < frames && !std::ferror(file); ++i) {
        const auto sample = static_cast<int16_t>(engine.sample() * 32767);
        writeLE(file, static_cast<uint16_t>(sample), 2);
    }
    const bool written = !std::ferror(file);
    const bool closed = std::fclose(file) == 0;
    if (!written || !closed) {
        std::fputs("Could not write WAV.\n", stderr);
        return 1;
    }
    if (reply == seed::Reply::DroneStarted) {
        std::printf("Rendered drone seed %u to %s.\n", engine.droneStatus().seed, argv[1]);
    } else {
        std::printf("Rendered %u kicks to %s.\n", engine.status().hits, argv[1]);
    }
}
