#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "$0")/.."
working_dir=$PWD/build/arduino
sketch=$working_dir/seed
mkdir -p "$sketch"
make build/factory_data.h
cp build/factory_data.h firmware/src/*.cpp firmware/src/*.h "$sketch/"
touch "$sketch/seed.ino"

"${ARDUINO_CLI:-arduino-cli}" compile \
  --fqbn esp32:esp32:esp32s3:FlashSize=4M,FlashMode=dio,CDCOnBoot=default,USBMode=hwcdc \
  --build-property build.flash_freq=40m --build-property build.img_freq=40m --build-property build.boot_freq=80m \
  --jobs "${SEED_BUILD_JOBS:-4}" --build-path "$working_dir/compiled" "$@" "$sketch"
cp "$working_dir/compiled/seed.ino.bin" build/littleseed.bin
mkdir -p build/flash-profile
cp "$working_dir/compiled/seed.ino.bootloader.bin" build/flash-profile/bootloader.bin
cp "$working_dir/compiled/seed.ino.partitions.bin" build/flash-profile/partitions.bin
