#pragma once

#include <cstdint>

namespace seed {

class Terminal;

enum class Emulator { None, Uart, Cardputer };

constexpr unsigned emulatorBlockSize = 256;

Emulator connectEmulator();
void runEmulator(Terminal& terminal);
const char* readEmulatorCommand(bool& tooLong);
void writeEmulatorAudio(const int16_t (&samples)[emulatorBlockSize]);
void writeHardwareReport(const char* text, unsigned length);

} // namespace seed
