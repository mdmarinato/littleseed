#!/usr/bin/env bash
set -euo pipefail
kit=$(cd -- "$(dirname -- "$0")" && pwd)
P=$(cd -- "${1:?Path to installed packages/esp32}" && pwd)
SDK="$P/tools/esp32s3-libs/3.3.10"
HW="$kit/arduino"
CC="$P/tools/esp-x32/2601/bin/xtensa-esp32s3-elf-"
stock="$kit/objects"
mkdir -- "${2:?New output folder}"
res=$(cd -- "$2" && pwd)
# Exercise a real source replacement in a private host-only relink trial.
# No device, flash, changing an installed package or candidate.
python3 - "$HW/cores/esp32/Print.cpp" "$res/Print.cpp" <<'PY'
from pathlib import Path
import sys
source=Path(sys.argv[1]).read_text()
sym='size_t Print::write(const uint8_t *buffer, size_t size) {'
assert source.count(sym)==1
Path(sys.argv[2]).write_text(source.replace(sym,sym+'\n  // Local relink check only.\n  __asm__ __volatile__("nop");'))
PY
"${CC}g++" -MMD -c "@$SDK/flags/cpp_flags" -Os -DF_CPU=240000000L -DARDUINO=10607 -DARDUINO_ESP32S3_DEV -DARDUINO_ARCH_ESP32 '-DARDUINO_BOARD="ESP32S3_DEV"' '-DARDUINO_VARIANT="esp32s3"' -DARDUINO_PARTITION_default -DESP32=ESP32 -DCORE_DEBUG_LEVEL=0 -DARDUINO_RUNNING_CORE=1 -DARDUINO_EVENT_RUNNING_CORE=1 -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=0 -DARDUINO_USB_MSC_ON_BOOT=0 -DARDUINO_USB_DFU_ON_BOOT=0 "@$SDK/flags/defines" -iprefix "$SDK/include/" "@$SDK/flags/includes" "-I$SDK/dio_qspi/include" "-I$HW/cores/esp32" "-I$HW/variants/esp32s3" "$res/Print.cpp" -o "$res/Print.cpp.o"
cp "$stock/core/core.a" "$res/core.a"
"${CC}ar" rcs "$res/core.a" "$res/Print.cpp.o"
"${CC}ar" p "$res/core.a" Print.cpp.o |cmp "$res/Print.cpp.o" -
python3 "$kit/relink.py" "$P/tools" "$res/linked" --core "$res/core.a"
grep -E '0x42[0-9a-f]{6} +0x[1-9a-f][0-9a-f]* .*core.a\(Print.cpp.o\)' "$res/linked/app.map" > "$res/retained.txt"
grep -F "$res/core.a(Print.cpp.o)" "$res/retained.txt" >/dev/null
python3 - "$kit/stock-inputs.json" "$res/linked/app.bin" <<'CHECK'
import sys,json,hashlib,pathlib
assert json.load(open(sys.argv[1]))['application_sha256']!=hashlib.sha256(pathlib.Path(sys.argv[2]).read_bytes()).hexdigest()
print("Replaced Print.cpp.o retained in flash code. Application differs from stock.")
CHECK
