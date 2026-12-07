#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "$0")/.."
working_dir=$PWD/build/arduino
sketch=$working_dir/seed
mkdir -p "$sketch"
cp firmware/src/main.cpp firmware/src/terminal.cpp firmware/src/terminal.h "$sketch/"
touch "$sketch/seed.ino"

"${ARDUINO_CLI:-arduino-cli}" compile \
  --fqbn esp32:esp32:esp32s3:FlashSize=8M,CDCOnBoot=cdc,USBMode=hwcdc \
  --jobs "${SEED_BUILD_JOBS:-4}" --build-path "$working_dir/compiled" "$@" "$sketch"
cp "$working_dir/compiled/seed.ino.bin" build/little-seed-cardputer-adv.bin
