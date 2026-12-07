/**
 * Audio Output - I2S DMA Audio for Cardputer ADV
 * ESP32-S3 I2S with DMA double buffering
 */

#ifndef AUDIO_OUTPUT_H
#define AUDIO_OUTPUT_H

#include <Arduino.h>
#include <driver/i2s.h>
#include "engine/fm_engine.h"

class Audio_Output {
public:
    Audio_Output();
    ~Audio_Output();
    
    bool begin(FM_Engine* engine);
    void stop();
    
    // I2S configuration
    bool configureI2S(uint32_t sample_rate = 44100, uint8_t bits = 16);
    
    // Volume control (0-127)
    void setVolume(uint8_t volume);
    uint8_t getVolume() const { return volume_; }
    
    // Mute
    void setMute(bool mute);
    bool isMuted() const { return muted_; }
    
    // Headphone detection (GPIO)
    bool isHeadphoneConnected() const;
    
    // Get audio stats
    uint32_t getUnderrunCount() const { return underrun_count_; }
    float getCurrentLoad() const;
    
private:
    FM_Engine* fm_engine_ = nullptr;
    
    // I2S pins for Cardputer ADV (ESP32-S3)
    static constexpr int I2S_BCLK = 4;   // GPIO4 - BCLK
    static constexpr int I2S_WS = 5;     // GPIO5 - WS/LRCK
    static constexpr int I2S_DOUT = 6;   // GPIO6 - DOUT
    static constexpr int I2S_DIN = 7;    // GPIO7 - DIN (not used for output)
    static constexpr int HP_DETECT = 8;  // GPIO8 - Headphone detect
    
    // DMA buffers
    static constexpr size_t DMA_BUFFER_COUNT = 4;
    static constexpr size_t DMA_BUFFER_LEN = 256; // samples per channel
    static constexpr size_t DMA_BUFFER_BYTES = DMA_BUFFER_LEN * 2 * 2; // stereo 16-bit
    
    int16_t* dma_buffers_[DMA_BUFFER_COUNT];
    size_t current_buffer_ = 0;
    
    // Volume control (applied in software before DMA)
    uint8_t volume_ = 100;
    bool muted_ = false;
    
    // Statistics
    uint32_t underrun_count_ = 0;
    uint32_t total_blocks_ = 0;
    uint32_t last_underrun_time_ = 0;
    
    // I2S driver handle
    i2s_chan_handle_t tx_handle_ = nullptr;
    
    // Static callback for I2S DMA
    static bool IRAM_ATTR i2sCallback(i2s_chan_handle_t handle, i2s_event_data_t* event, void* user_ctx);
    void handleTXDone(i2s_event_data_t* event);
    
    // Fill DMA buffer with audio data
    void fillBuffer(int16_t* buffer, size_t frames);
};

#endif // AUDIO_OUTPUT_H