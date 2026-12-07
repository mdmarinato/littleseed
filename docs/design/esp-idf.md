# ESP-IDF design draft

> This is the original alternate design. The 16 MB flash, PSRAM, touch UI and OTA layout described here are design assumptions. The PlatformIO target uses an 8 MB flash layout. See the [build guide](../build.md) for the current build target.

## System Overview

```
┌─────────────────────────────────────────────────────────────────┐
│                      CARDPUTER ADV Hardware                     │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌──────────┐       │
│  │ ESP32-S3 │  │  Display │  │  Audio   │  │  Input   │       │
│  │ 240MHz   │  │ 135x240  │  │  I2S     │  │ Keyboard │       │
│  │ 16MB FL  │  │  Touch   │  │  DMA     │  │ Wheel    │       │
│  │ 8MB PSRAM│  │          │  │          │  │ Buttons  │       │
│  └──────────┘  └──────────┘  └──────────┘  └──────────┘       │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│                      FreeRTOS / ESP-IDF                         │
│  ┌──────────────┐  ┌──────────────┐  ┌──────────────┐          │
│  │   Core 0     │  │   Core 1     │  │  Interrupts  │          │
│  │  (App)       │  │  (Audio)     │  │  (I2S DMA)   │          │
│  └──────────────┘  └──────────────┘  └──────────────┘          │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│                    Application Layer                            │
│  ┌──────────────┐  ┌──────────────┐  ┌──────────────┐          │
│  │ FM_Engine    │  │ Audio_Output │  │ MIDI_Handler │          │
│  │ (Synthesis)  │  │ (I2S DMA)    │  │ (USB/BLE)    │          │
│  └──────────────┘  └──────────────┘  └──────────────┘          │
│  ┌──────────────┐  ┌──────────────┐  ┌──────────────┐          │
│  │ UI_Manager   │  │Config_Manager│  │ OTA_Updater  │          │
│  │ (Touch/Keys) │  │ (SPIFFS)     │  │ (Launcher)   │          │
│  └──────────────┘  └──────────────┘  └──────────────┘          │
│  ┌──────────────┐                                              │
│  │Power_Manager │                                              │
│  │ (Battery)    │                                              │
│  └──────────────┘                                              │
└─────────────────────────────────────────────────────────────────┘
```

## Core Components

### FM_Engine (src/engine/)
- **4-operator FM synthesis** with 32 algorithms
- **16-voice polyphony** (configurable)
- **Fixed-point DSP** (Q16.16) for performance
- **Real-time audio callback** (IRAM, no allocations)
- **DX7-compatible** parameter structure
- **Wavetable support** (sine + 16 user tables)

### Audio_Output (src/audio/)
- **I2S DMA double-buffering** (4 buffers x 256 frames)
- **44.1kHz / 16-bit stereo** output
- **Callback-driven** from I2S interrupt
- **Software volume control** (0-127)
- **Headphone detection** (GPIO)
- **Underrun monitoring**

### MIDI_Handler (src/midi/)
- **USB Device MIDI** (Cardputer as MIDI device)
- **USB Host MIDI** (for external controllers)
- **BLE MIDI** (wireless iOS/Android/PC)
- **MIDI Thru** support
- **Clock sync** (internal/external/auto)
- **Standard CC mapping** for FM parameters

### UI_Manager (src/ui/)
- **Double-buffered rendering** (M5Canvas)
- **8 pages**: Perform, Synth, Sequencer, Mixer, MIDI, System, Presets, OTA
- **Virtual keyboard** (2 octaves touch)
- **Physical QWERTY mapping** to MIDI notes
- **Knob/slider/button primitives**
- **Parameter editing overlay**
- **30 FPS** target refresh

### Config_Manager (src/system/)
- **SPIFFS-backed** JSON configuration
- **Debounced saves** (5s interval)
- **Factory reset** support
- **Export/import** for backup
- **Typed accessors** (bool, int, float, string)

### OTA_Updater (src/system/)
- **LAUNCHER 3.0.0 compatible** manifest format
- **HTTPS download** with progress callback
- **SHA256 verification**
- **Automatic rollback** on failure
- **Channel support** (stable/beta/alpha)
- **Mandatory update** flag

### Power_Manager (src/system/)
- **Battery monitoring** (ADC + calibration)
- **USB power detection**
- **Charge status** monitoring
- **Light/Deep sleep** with wakeup sources
- **CPU frequency scaling** (PM)
- **Low battery warnings**

## Memory Map (16MB Flash)

```
0x000000 - 0x009000:  Bootloader (36KB)
0x009000 - 0x00D000:  NVS (16KB)
0x00D000 - 0x00F000:  OTA Data (8KB)
0x00F000 - 0x010000:  PHY Init (4KB)
0x010000 - 0x410000:  Factory App (4MB)
0x410000 - 0x810000:  OTA Partition 0 (4MB)
0x810000 - 0xC10000:  OTA Partition 1 (4MB)
0xC10000 - 0x1000000: SPIFFS (4MB - assets, presets, config)
```

## RAM Usage (512KB SRAM + 8MB PSRAM)

- **IRAM**: ~120KB (audio callback, ISR)
- **DRAM**: ~180KB (static data, stacks)
- **PSRAM**: 
  - Audio buffers: ~2MB
  - Wavetables: ~512KB
  - Preset storage: ~1MB
  - UI framebuffers: ~512KB
  - Free: ~3.5MB

## Real-Time Constraints

### Audio Callback (Core 1, 1ms period)
- **Must complete in < 500μs**
- No allocations, no locks, no blocking calls
- IRAM placement required
- Fixed 256-frame blocks

### UI Update (Core 0, 33ms period)
- 30 FPS target
- Can use PSRAM
- Double-buffered rendering

### MIDI Processing (Core 0, event-driven)
- USB/stack callbacks
- Low latency required (< 5ms)
- Queue to audio thread

## OTA Package Format (LAUNCHER 3.0.0)

```
little-seed-v1.0.0.ota.zip
├── manifest.json          # Launcher manifest
├── firmware/
│   └── little-seed-v1.0.0.bin
└── assets/
    ├── icon.png           # 128x128 store icon
    ├── banner.png         # 400x200 store banner
    ├── screenshot1.png    # 320x240
    └── screenshot2.png    # 320x240
```

### Manifest.json Structure
```json
{
  "format_version": "1.0",
  "launcher_version": 30000,
  "device": "cardputer-adv",
  "firmware": {
    "name": "little-seed",
    "version": "1.0.0",
    "channel": "stable",
    "size": 1234567,
    "checksum": "sha256:...",
    "url": "https://ota.littleseed.dev/firmware.bin",
    "notes": "Little Seed by mdmarinato - Release notes...",
    "mandatory": false,
    "min_launcher_version": 30000
  }
}
```

## Build Systems

### PlatformIO (Recommended for Development)
```bash
pio run -e cardputer-adv          # Build
pio run -e cardputer-adv -t upload # Flash
pio run -e cardputer-adv -t monitor # Serial monitor
```

### ESP-IDF Native (Production)
```bash
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

### OTA Package Generation
```bash
python3 scripts/create_ota_package.py \
    --build-dir build \
    --output-dir build/ota \
    --version 1.0.0
```

## Development Workflow

1. **Edit code** in `src/`
2. **Build & flash** via PlatformIO or ESP-IDF
3. **Test** on hardware
4. **Commit** changes
5. **Tag release**: `git tag v1.0.0`
6. **CI builds** OTA package
7. **Upload** to Launcher store

## Testing

- Unit tests: `tests/` (run on host via simulator)
- Integration tests: Hardware-in-loop
- Audio quality: THD+N, noise floor measurements
- Latency: MIDI-to-audio < 10ms target

## Future Extensions

- [ ] CV/Gate output via GPIO
- [ ] MicroSD sample streaming
- [ ] WiFi Ableton Link sync
- [ ] Web-based preset editor
- [ ] Multi-device synchronization