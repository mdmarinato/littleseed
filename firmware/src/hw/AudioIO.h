#pragma once

#include <cstdint>
#include <M5Cardputer.h>
#include "../../include/config.h"

namespace mdma {

class AudioIO {
public:
    AudioIO() : initialized_(false), volume_(255) {}

    bool begin() {
        // Initialize M5Cardputer audio
        M5Cardputer.begin();
        
        // Configure I2S for ES8311
        // M5.Speaker handles output, M5.Mic handles input
        // Both share same sample rate (22050 Hz) - set by M5Cardputer.begin()
        
        // Configure speaker
        M5.Speaker.begin();
        M5.Speaker.setVolume(volume_);
        
        // Configure mic
        M5.Mic.begin();
        
        initialized_ = true;
        return true;
    }

    void end() {
        M5.Speaker.end();
        M5.Mic.end();
        initialized_ = false;
    }

    // Write audio block to speaker (blocking until DMA accepts)
    size_t writeBlock(const int16_t* mono, size_t n) {
        if (!initialized_) return 0;
        
        // M5.Speaker.playRaw expects mono 16-bit samples
        // It handles DMA buffering internally
        M5.Speaker.playRaw(mono, n, AUDIO_SAMPLE_RATE, true, 1); // 1 = mono
        
        return n;
    }

    // Read audio block from mic (non-blocking)
    size_t readBlock(int16_t* mono, size_t n) {
        if (!initialized_ || !AUDIO_ENABLE_MIC) return 0;
        
        // M5.Mic.record fills the buffer
        size_t read = M5.Mic.record(mono, n);
        
        return read;
    }

    void setVolume(uint8_t v) {
        volume_ = v;
        if (initialized_) {
            M5.Speaker.setVolume(v);
        }
    }

    uint8_t getVolume() const { return volume_; }

    bool isInitialized() const { return initialized_; }

    // Get RMS of last mic buffer (for DJ analysis)
    float getMicRms() {
        if (!initialized_ || !AUDIO_ENABLE_MIC) return 0;
        
        // Read a small buffer for RMS calculation
        int16_t buf[128];
        size_t n = M5.Mic.record(buf, 128);
        if (n == 0) return 0;
        
        float sum_sq = 0;
        for (size_t i = 0; i < n; ++i) {
            float s = buf[i] / 32768.0f;
            sum_sq += s * s;
        }
        return sqrtf(sum_sq / n);
    }

private:
    bool initialized_;
    uint8_t volume_;
};

} // namespace mdma