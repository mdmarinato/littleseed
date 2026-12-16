#include "../firmware/src/terminal.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace {

constexpr unsigned rate = 22050;

void writeLE(std::ofstream& file, uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) file.put(static_cast<char>(value >> (8 * i)));
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fputs("Usage: render OUTPUT.wav SECONDS 'kick1 808 techno4; kick2 sub techno4'\n", stderr);
        return 1;
    }
    char* end;
    const unsigned long seconds = std::strtoul(argv[2], &end, 10);
    if (*end || seconds < 1 || seconds > 300) {
        std::fputs("Set the duration to 1-300 seconds.\n", stderr);
        return 1;
    }

    seed::Terminal engine(rate);
    const auto reply = engine.submit(argv[3]);
    if (reply != seed::Reply::Started && reply != seed::Reply::DroneStarted && reply != seed::Reply::PresetStarted) {
        std::fprintf(stderr, "Expected a playable command. %s\n", seed::message(reply));
        return 1;
    }

    std::ofstream file(argv[1], std::ios::binary);
    const unsigned frames = rate * seconds;
    const unsigned byteCount = frames * 2;
    file.write("RIFF", 4);
    writeLE(file, 36 + byteCount, 4);
    file.write("WAVEfmt ", 8);
    writeLE(file, 16, 4);
    writeLE(file, 1, 2); // PCM format
    writeLE(file, 1, 2); // mono
    writeLE(file, rate, 4);
    writeLE(file, rate * 2, 4);
    writeLE(file, 2, 2);
    writeLE(file, 16, 2);
    file.write("data", 4);
    writeLE(file, byteCount, 4);
    for (unsigned i = 0; i < frames; ++i) {
        const auto sample = static_cast<int16_t>(engine.sample() * 32767);
        writeLE(file, static_cast<uint16_t>(sample), 2);
    }
    if (!file) {
        std::fputs("Could not write WAV.\n", stderr);
        return 1;
    }
    if (reply == seed::Reply::DroneStarted) {
        std::printf("Rendered drone seed %u to %s.\n", engine.droneStatus().seed, argv[1]);
    } else {
        std::printf("Rendered %u kicks to %s.\n", engine.status().hits, argv[1]);
    }
}
