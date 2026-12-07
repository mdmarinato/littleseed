/**
 * Audio Output Implementation
 */

#include "audio_output.h"
#include <driver/i2s.h>
#include <esp_log.h>
#include <cstring>

static const char* TAG = "AUDIO_OUT";

Audio_Output::Audio_Output() {
    for (int i = 0; i < DMA_BUFFER_COUNT; i++) {
        dma_buffers_[i] = nullptr;
    }
}

Audio_Output::~Audio_Output() {
    stop();
}

bool Audio_Output::begin(FM_Engine* engine) {
    fm_engine_ = engine;
    
    ESP_LOGI(TAG, "Initializing I2S audio output...");
    
    // Allocate DMA buffers in internal RAM (DMA requirement)
    for (int i = 0; i < DMA_BUFFER_COUNT; i++) {
        dma_buffers_[i] = (int16_t*)heap_caps_malloc(DMA_BUFFER_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!dma_buffers_[i]) {
            ESP_LOGE(TAG, "Failed to allocate DMA buffer %d", i);
            // Free already allocated
            for (int j = 0; j < i; j++) {
                heap_caps_free(dma_buffers_[j]);
                dma_buffers_[j] = nullptr;
            }
            return false;
        }
        memset(dma_buffers_[i], 0, DMA_BUFFER_BYTES);
    }
    
    // Configure I2S
    if (!configureI2S()) {
        return false;
    }
    
    // Initialize headphone detect pin
    pinMode(HP_DETECT, INPUT_PULLUP);
    
    // Pre-fill first buffers
    for (int i = 0; i < DMA_BUFFER_COUNT; i++) {
        fillBuffer(dma_buffers_[i], DMA_BUFFER_LEN);
    }
    
    // Start I2S
    esp_err_t err = i2s_channel_enable(tx_handle_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable I2S channel: %s", esp_err_to_name(err));
        return false;
    }
    
    // Write initial buffers
    size_t bytes_written;
    for (int i = 0; i < DMA_BUFFER_COUNT; i++) {
        err = i2s_channel_write(tx_handle_, dma_buffers_[i], DMA_BUFFER_BYTES, &bytes_written, 100);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Initial buffer write failed: %s", esp_err_to_name(err));
        }
    }
    
    ESP_LOGI(TAG, "Audio output started at 44.1kHz stereo 16-bit");
    return true;
}

void Audio_Output::stop() {
    if (tx_handle_) {
        i2s_channel_disable(tx_handle_);
        i2s_del_channel(tx_handle_);
        tx_handle_ = nullptr;
    }
    
    for (int i = 0; i < DMA_BUFFER_COUNT; i++) {
        if (dma_buffers_[i]) {
            heap_caps_free(dma_buffers_[i]);
            dma_buffers_[i] = nullptr;
        }
    }
    
    ESP_LOGI(TAG, "Audio output stopped");
}

bool Audio_Output::configureI2S(uint32_t sample_rate, uint8_t bits) {
    // I2S channel configuration for TX
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true; // Auto clear on underrun
    
    esp_err_t err = i2s_new_channel(&chan_cfg, &tx_handle_, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create I2S channel: %s", esp_err_to_name(err));
        return false;
    }
    
    // Standard I2S configuration
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = I2S_BCLK,
            .ws = I2S_WS,
            .dout = I2S_DOUT,
            .din = I2S_DIN,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            }
        }
    };
    
    err = i2s_channel_init_std_mode(tx_handle_, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init I2S std mode: %s", esp_err_to_name(err));
        return false;
    }
    
    // Register callback
    i2s_event_callbacks_t cbs = {
        .on_recv = nullptr,
        .on_recv_q_ovf = nullptr,
        .on_sent = i2sCallback,
        .on_send_q_ovf = nullptr,
    };
    
    err = i2s_channel_register_event_callback(tx_handle_, &cbs, this);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register I2S callback: %s", esp_err_to_name(err));
        return false;
    }
    
    return true;
}

void Audio_Output::setVolume(uint8_t volume) {
    volume_ = volume;
}

void Audio_Output::setMute(bool mute) {
    muted_ = mute;
}

bool Audio_Output::isHeadphoneConnected() const {
    // Active low detection (pullup enabled)
    return digitalRead(HP_DETECT) == LOW;
}

float Audio_Output::getCurrentLoad() const {
    if (total_blocks_ == 0) return 0.0f;
    return (float)underrun_count_ / total_blocks_ * 100.0f;
}

// ============================================================================
// I2S DMA Callback (IRAM_ATTR - must be in IRAM!)
// ============================================================================

bool IRAM_ATTR Audio_Output::i2sCallback(i2s_chan_handle_t handle, i2s_event_data_t* event, void* user_ctx) {
    Audio_Output* self = static_cast<Audio_Output*>(user_ctx);
    if (self && event) {
        self->handleTXDone(event);
    }
    return false; // Don't yield (in ISR context)
}

void Audio_Output::handleTXDone(i2s_event_data_t* event) {
    total_blocks_++;
    
    // Check for underrun
    if (event->dma_buf == nullptr) {
        underrun_count_++;
        last_underrun_time_ = millis();
        return;
    }
    
    // Fill next buffer
    int16_t* next_buffer = dma_buffers_[current_buffer_];
    fillBuffer(next_buffer, DMA_BUFFER_LEN);
    
    // Write to I2S (non-blocking from callback perspective)
    size_t bytes_written;
    esp_err_t err = i2s_channel_write(tx_handle_, next_buffer, DMA_BUFFER_BYTES, &bytes_written, 0);
    if (err != ESP_OK) {
        underrun_count_++;
    }
    
    current_buffer_ = (current_buffer_ + 1) % DMA_BUFFER_COUNT;
}

void Audio_Output::fillBuffer(int16_t* buffer, size_t frames) {
    if (!fm_engine_ || muted_) {
        memset(buffer, 0, frames * 2 * sizeof(int16_t));
        return;
    }
    
    // Process audio through FM engine
    int16_t* left = buffer;
    int16_t* right = buffer + frames;
    
    fm_engine_->processAudioBlock(left, right, frames);
    
    // Apply volume (0-127 -> 0.0-1.0)
    if (volume_ < 127) {
        float vol_scale = volume_ / 127.0f;
        for (size_t i = 0; i < frames; i++) {
            left[i] = (int16_t)(left[i] * vol_scale);
            right[i] = (int16_t)(right[i] * vol_scale);
        }
    }
}