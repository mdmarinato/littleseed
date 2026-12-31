#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "$0")/.."
working_dir=$PWD/build/arduino
usb_mode=hwcdc
artifact=littleseed
profile_dir=flash-profile
extra=()
if [[ "${SEED_USB_MIDI_PROBE:-0}" == 1 ]]; then
  working_dir=$PWD/build/arduino-usb-midi-probe
  usb_mode=default
  artifact=littleseed-usb-midi-probe
  profile_dir=flash-profile-usb-midi-probe
  for arg in "$@"; do
    if [[ "$arg" == *compiler.cpp.extra_flags* ]]; then
      echo 'USB MIDI probe owns compiler.cpp.extra_flags; do not combine profiles.' >&2
      exit 2
    fi
  done
  extra=(--build-property compiler.cpp.extra_flags=-DSEED_USB_MIDI_PROBE)
fi
sketch=$working_dir/seed
mkdir -p "$sketch"
make build/factory_data.h
cp build/factory_data.h firmware/src/*.cpp firmware/src/*.h "$sketch/"
touch "$sketch/seed.ino"

"${ARDUINO_CLI:-arduino-cli}" compile \
  --fqbn "esp32:esp32:esp32s3:FlashSize=4M,FlashMode=dio,CDCOnBoot=default,USBMode=$usb_mode" \
  --build-property build.flash_freq=40m --build-property build.img_freq=40m --build-property build.boot_freq=80m \
  --jobs "${SEED_BUILD_JOBS:-4}" --build-path "$working_dir/compiled" "${extra[@]}" "$@" "$sketch"
cp "$working_dir/compiled/seed.ino.bin" "build/$artifact.bin"
mkdir -p "build/$profile_dir"
cp "$working_dir/compiled/seed.ino.bootloader.bin" "build/$profile_dir"/bootloader.bin
cp "$working_dir/compiled/seed.ino.partitions.bin" "build/$profile_dir"/partitions.bin
