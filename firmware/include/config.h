#pragma once

// MDMA-ADV Configuration
// All compile-time constants for the firmware

#ifndef MDMA_ADV_CONFIG_H
#define MDMA_ADV_CONFIG_H

// Version
#define MDMA_ADV_VERSION_MAJOR 1
#define MDMA_ADV_VERSION_MINOR 0
#define MDMA_ADV_VERSION_PATCH 0
#define MDMA_ADV_VERSION_STRING "1.0.0"

// Audio Configuration
#define AUDIO_SAMPLE_RATE     22050
#define AUDIO_BLOCK_SIZE      128
#define AUDIO_DMA_BUFFERS     4
#define AUDIO_ENABLE_MIC      true

// Granular Configuration
#define CFG_GRAIN_MAX_SECONDS     2.0f
#define CFG_GRAIN_BUFFER_SAMPLES  (int)(AUDIO_SAMPLE_RATE * CFG_GRAIN_MAX_SECONDS)
#define CFG_GRAIN_MAX_GRAINS      16

// Karplus-Strong Configuration
#define CFG_KS_DELAY_MAX          512
#define CFG_KS_NUM_VOICES         2

// FM Configuration
#define CFG_FM_NUM_VOICES         4
#define CFG_FM_NUM_OPERATORS      4
#define CFG_FM_ALGORITHMS         8
#define CFG_FM_SINE_LUT_SIZE      2048

// Drone Configuration
#define CFG_DRONE_NUM_OSCS        6

// Bytebeat Configuration
#define CFG_BYTEBEAT_RPN_MAX_TOKENS  128
#define CFG_BYTEBEAT_STACK_SIZE      32
#define CFG_BYTEBEAT_DEFAULT_RATE    8000

// Cellular Automaton Configuration
#define CFG_CA_WIDTH              16
#define CFG_CA_HEIGHT             8
#define CFG_CA_MAX_STATES         2

// Sequencer Configuration
#define CFG_SEQ_PPQN              24
#define CFG_SEQ_TICKS_PER_STEP    6
#define CFG_SEQ_MAX_STEPS         16
#define CFG_SEQ_MAX_PATTERNS      8

// DJ Assist Configuration
#define CFG_DJ_FFT_SIZE           4096
#define CFG_DJ_HOP_SIZE           110
#define CFG_DJ_DECIMATED_RATE     11025
#define CFG_DJ_CHROMA_DECAY_TAU   8.0f
#define CFG_DJ_BPM_MIN            70.0f
#define CFG_DJ_BPM_MAX            180.0f
#define CFG_DJ_CONFIDENCE_THRESHOLD 0.6f

// Modulation Matrix
#define CFG_MOD_MATRIX_SLOTS      8
#define CFG_MOD_SOURCES           16

// UI Configuration
#define CFG_UI_FPS                30
#define CFG_UI_HEADER_HEIGHT      12
#define CFG_UI_FOOTER_HEIGHT      13

// Memory Thresholds
#define CFG_HEAP_WARN_THRESHOLD   40000
#define CFG_HEAP_CRITICAL_THRESHOLD 20000

// Sync Configuration
#define CFG_SYNC_BLE_MIDI_NAME    "MDMA-ADV"
#define CFG_SYNC_MIDI_UART_BAUD   31250

// Storage Paths
#define CFG_STORAGE_PATCHES_DIR   "/mdma-adv/patches"
#define CFG_STORAGE_CONFIG_FILE   "/mdma-adv/config.json"

// Pin definitions (from M5Stack Cardputer ADV docs)
#define PIN_I2C_SDA           8
#define PIN_I2C_SCL           9
#define PIN_I2S_SCLK          41
#define PIN_I2S_ASDOUT        46
#define PIN_I2S_LRCK          43
#define PIN_I2S_DSDIN         42

// Task Priorities
#define TASK_PRIO_AUDIO       20
#define TASK_PRIO_UI          5
#define TASK_PRIO_ANALYSIS    3

// Task Stack Sizes (bytes)
#define TASK_STACK_AUDIO      8192
#define TASK_STACK_UI         8192
#define TASK_STACK_ANALYSIS   4096

#endif // MDMA_ADV_CONFIG_H