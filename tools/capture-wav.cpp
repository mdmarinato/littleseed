#include "../firmware/src/terminal.h"
#include <array>
#include <cstdio>
#include <cstring>
#include "wav-import.h"
#include "take-store.h"
#include "take-transfer.h"
#include "take-inspect.h"
#include "take-edits.h"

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
bool inspect(const char* path) {
    Take bytes{};
    take_transfer::FileStorage storage(path);
    seed::Sampler sampler;
    seed::Sampler::TakeStats stats;
    if (storage.read(bytes) != seed::TakeStorage::Result::Ok ||
        !sampler.readTakeWav(bytes.data(), bytes.size()) || !sampler.inspectTake(stats)) {
        std::fputs("Invalid canonical take. Input was not changed.\n", stderr);
        return false;
    }
    take_inspect::print(stats);
    return true;
}

bool waveform(const char* path, unsigned start, unsigned end) {
    Take bytes{};
    take_transfer::FileStorage storage(path);
    seed::Sampler sampler;
    seed::Sampler::Waveform overview;
    if (storage.read(bytes) != seed::TakeStorage::Result::Ok ||
        !sampler.readTakeWav(bytes.data(), bytes.size()) || !sampler.inspectWaveform(overview, start, end)) {
        std::fputs("Invalid canonical take or range. Input was not changed.\n", stderr);
        return false;
    }
    take_inspect::print(overview);
    return true;
}

bool cutpoints(const char* path, unsigned start, unsigned end, unsigned radius) {
    Take bytes{};
    take_transfer::FileStorage storage(path);
    seed::Sampler sampler;
    seed::Sampler::CutPoints points;
    if (storage.read(bytes) != seed::TakeStorage::Result::Ok ||
        !sampler.readTakeWav(bytes.data(), bytes.size()) || !sampler.inspectCutPoints(points, start, end, radius)) {
        std::fputs("Invalid canonical take or cut range. Input was not changed.\n", stderr);
        return false;
    }
    take_inspect::print(points);
    return true;
}

int edit(int argc, char** argv) {
    Take bytes{};
    seed::Terminal engine(seed::Sampler::wavRate);
    {
        take_transfer::FileStorage source(argv[2]);
        seed::TakeController loader(bytes, source);
        if (!take_transfer::execute(engine, loader, seed::TakeController::Operation::Import)) {
            std::fputs("Invalid canonical input. Output was not opened.\n", stderr);
            return 1;
        }
    }
    for (int i = 4; i < argc; ++i) {
        if (!take_edits::allowed(argv[i]) || engine.submit(argv[i]) != seed::Reply::Updated) {
            std::fprintf(stderr, "Take edit %d rejected. Output was not opened.\n", i - 3);
            return 1;
        }
    }
    // Publish only after every edit was accepted. The original file was
    // opened read-only; the existing no-replace transaction guards output.
    take_transfer::FileStorage destination(argv[3]);
    seed::TakeController saver(bytes, destination);
    if (!take_transfer::execute(engine, saver, seed::TakeController::Operation::Export) || !saver.commitExport()) {
        std::fputs("No completed edited take. Output was not opened.\n", stderr);
        return 1;
    }
    return report(destination.lastSave(), argv[3], false);
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 3 && !std::strcmp(argv[1], "inspect")) return inspect(argv[2]) ? 0 : 1;
    if (argc >= 2 && !std::strcmp(argv[1], "waveform")) {
        unsigned start = 0, end = seed::Sampler::size;
        if (argc != 3 && (argc != 5 || !take_inspect::range(argv[3], argv[4], start, end))) {
            std::fputs("Usage: capture-wav waveform INPUT.wav [START END]\n", stderr);
            return 1;
        }
        return waveform(argv[2], start, end) ? 0 : 1;
    }
    if (argc >= 2 && !std::strcmp(argv[1], "cutpoints")) {
        unsigned start, end, radius = 64;
        if ((argc != 5 && argc != 6) || !take_inspect::range(argv[3], argv[4], start, end) ||
            (argc == 6 && !take_inspect::cutRadius(argv[5], radius))) {
            std::fputs("Usage: capture-wav cutpoints INPUT.wav START END [RADIUS]\n", stderr);
            return 1;
        }
        return cutpoints(argv[2], start, end, radius) ? 0 : 1;
    }
    if (argc >= 5 && !std::strcmp(argv[1], "edit")) return edit(argc, argv);
    if (argc == 3 && !std::strcmp(argv[1], "recover"))
        return report(take_store::recover(argv[2]), argv[2], true);
    const bool rec = argc >= 2 && !std::strcmp(argv[1], "record");
    const bool copy = argc >= 2 && !std::strcmp(argv[1], "copy");
    const bool importing = argc >= 2 && !std::strcmp(argv[1], "import");
    uint32_t startMs = 0;
    if (!(((rec || copy) && argc == 4) ||
          (importing && (argc == 4 || (argc == 5 && milliseconds(argv[4], startMs)))))) {
        std::fputs("Usage:\n  capture-wav record NEW.wav 'preset acid'\n  capture-wav copy INPUT.wav NEW.wav\n  capture-wav import INPUT.wav NEW.wav [START_MS]\n  capture-wav recover NEW.wav\n  capture-wav inspect INPUT.wav\n  capture-wav waveform INPUT.wav [START END]\n  capture-wav cutpoints INPUT.wav START END [RADIUS]\n  capture-wav edit INPUT.wav NEW.wav 'sample fade 64 128' ['sample ...']\n", stderr);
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
