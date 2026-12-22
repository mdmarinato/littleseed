#include "../firmware/src/terminal.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace {
using Take = std::array<uint8_t, seed::Sampler::wavSize>;

bool record(const char* command, Take& bytes) {
    seed::Terminal engine(seed::Sampler::wavRate);
    const auto reply = engine.submit(command);
    if (reply != seed::Reply::Started && reply != seed::Reply::PresetStarted) {
        std::fprintf(stderr, "Start a running mix first: %s\n", seed::message(reply));
        return false;
    }
    if (engine.submit("sample capture") != seed::Reply::Updated) return false;
    for (unsigned i = 0; i < seed::Sampler::size; ++i) engine.sample();
    return engine.sampler().writeTakeWav(bytes.data(), bytes.size());
}

bool restore(const char* path, Take& bytes) {
    auto* file = std::fopen(path, "rb");
    if (!file) return false;
    const bool read = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size() &&
                      std::fgetc(file) == EOF && !std::ferror(file);
    std::fclose(file);
    seed::Sampler take;
    return read && take.readTakeWav(bytes.data(), bytes.size()) && take.writeTakeWav(bytes.data(), bytes.size());
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 4 || (std::strcmp(argv[1], "record") && std::strcmp(argv[1], "copy"))) {
        std::fputs("Usage:\n  capture-wav record NEW.wav 'preset acid'\n  capture-wav copy INPUT.wav NEW.wav\n", stderr);
        return 1;
    }
    const bool rec = !std::strcmp(argv[1], "record");
    Take bytes;
    if (!(rec ? record(argv[3], bytes) : restore(argv[2], bytes))) {
        std::fputs("No completed native-format take. Output was not opened.\n", stderr);
        return 1;
    }
    const char* path = argv[rec ? 2 : 3];
    auto* file = std::fopen(path, "wbx"); // Never truncate an existing take.
    if (!file) {
        std::fputs("Could not create a new output file. Existing files were left intact.\n", stderr);
        return 1;
    }
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    const bool closed = std::fclose(file) == 0;
    if (!written || !closed) {
        std::fputs("Could not finish writing the take. The new file may be incomplete.\n", stderr);
        return 1;
    }
    std::printf("Saved %u frames at %u Hz to %s.\n", seed::Sampler::size, seed::Sampler::wavRate, path);
}
