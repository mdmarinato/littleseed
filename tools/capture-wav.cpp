#include "../firmware/src/terminal.h"
#include <array>
#include <cstdio>
#include <cstring>
#include "wav-import.h"
#include "take-store.h"
#include "take-transfer.h"

namespace {
using Take = take_store::Take;

bool record(const char* command, Take& bytes, take_transfer::FileStorage& storage) {
    seed::Terminal engine(seed::Sampler::wavRate);
    const auto reply = engine.submit(command);
    if (reply != seed::Reply::Started && reply != seed::Reply::PresetStarted) {
        std::fprintf(stderr, "Start a running mix first: %s\n", seed::message(reply));
        return false;
    }
    if (engine.submit("sample capture") != seed::Reply::Updated) return false;
    for (unsigned i = 0; i < seed::Sampler::size; ++i) engine.sample();
    if (engine.submit("stop") != seed::Reply::Stopped) return false;
    seed::TakeController controller(bytes, storage);
    return take_transfer::execute(engine, controller, seed::TakeController::Operation::Export) && controller.commitExport();
}

bool restore(const char* path, Take& bytes) {
    auto* file = std::fopen(path, "rb");
    if (!file) return false;
    const bool read = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size() &&
                      std::fgetc(file) == EOF && !std::ferror(file);
    const bool closed = std::fclose(file) == 0;
    seed::Sampler take;
    return read && closed && take.readTakeWav(bytes.data(), bytes.size()) && take.writeTakeWav(bytes.data(), bytes.size());
}
bool import(const char* path, uint32_t startMs, Take& bytes) {
    auto* file = std::fopen(path, "rb");
    if (!file) return false;
    std::array<int16_t, seed::Sampler::size> pcm{};
    take_import::Info info;
    const bool converted = take_import::convert(file, startMs, pcm, info);
    const bool closed = std::fclose(file) == 0;
    if (!converted || !closed) return false;
    // Reuse the native header writer and publish the converted signed samples
    // exactly, including -32768, without a float capture round trip.
    seed::Sampler take;
    take.record();
    for (unsigned i = 0; i < seed::Sampler::size; ++i) take.capture(0);
    if (!take.writeTakeWav(bytes.data(), bytes.size())) return false;
    for (unsigned i = 0; i < pcm.size(); ++i) {
        const auto value = uint16_t(pcm[i]);
        bytes[44 + 2*i] = uint8_t(value);
        bytes[45 + 2*i] = uint8_t(value >> 8);
    }
    return true;
}

bool milliseconds(const char* text, uint32_t& value) {
    if (!text || !*text) return false;
    value = 0;
    while (*text) {
        if (*text < '0' || *text > '9' || value > (UINT32_MAX - unsigned(*text - '0')) / 10) return false;
        value = value * 10 + unsigned(*text++ - '0');
    }
    return true;
}
int report(take_store::Result result, const char* path, bool recovery) {
    using Result = take_store::Result;
    if (result == Result::Saved || result == Result::Recovered) {
        std::printf("%s %u frames at %u Hz to %s.\n", recovery ? "Recovered" : "Saved",
                    seed::Sampler::size, seed::Sampler::wavRate, path);
        return 0;
    }
    if (result == Result::PublishedPending) {
        std::fprintf(stderr, "The final WAV was validated, but syncing or cleanup remains pending: %s\n", path);
        return 1;
    }
    const auto pending = take_store::pendingPath(path).string();
    switch (result) {
        case Result::Conflict:
            std::fputs("Output path already exists or conflicts. Existing files were left intact.\n", stderr);
            break;
        case Result::Pending:
            std::fprintf(stderr, "Take operation remains pending. Inspect %s; recover can retry a verified stage.\n", pending.c_str());
            break;
        case Result::Invalid:
            std::fprintf(stderr, "Invalid or incomplete take/stage. Nothing was promoted. Inspect %s.\n", pending.c_str());
            break;
        default:
            std::fputs("Could not create a take staging directory. No output was published.\n", stderr);
            break;
    }
    return 1;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 3 && !std::strcmp(argv[1], "recover"))
        return report(take_store::recover(argv[2]), argv[2], true);
    const bool rec = argc >= 2 && !std::strcmp(argv[1], "record");
    const bool copy = argc >= 2 && !std::strcmp(argv[1], "copy");
    const bool importing = argc >= 2 && !std::strcmp(argv[1], "import");
    uint32_t startMs = 0;
    if (!(((rec || copy) && argc == 4) ||
          (importing && (argc == 4 || (argc == 5 && milliseconds(argv[4], startMs)))))) {
        std::fputs("Usage:\n  capture-wav record NEW.wav 'preset acid'\n  capture-wav copy INPUT.wav NEW.wav\n  capture-wav import INPUT.wav NEW.wav [START_MS]\n  capture-wav recover NEW.wav\n", stderr);
        return 1;
    }
    Take bytes;
    if (rec) {
        take_transfer::FileStorage storage(argv[2]);
        if (!record(argv[3], bytes, storage)) {
            std::fputs("No completed native-format take. Output was not opened.\n", stderr);
            return 1;
        }
        return report(storage.lastSave(), argv[2], false);
    }
    if (!(copy ? restore(argv[2], bytes) : import(argv[2], startMs, bytes))) {
        std::fputs("No completed native-format take. Output was not opened.\n", stderr);
        return 1;
    }
    const char* path = argv[3];
    return report(take_store::save(path, bytes), path, false);
}
