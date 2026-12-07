/**
 * Power Manager Implementation - Battery, Sleep, USB Power Management for Cardputer ADV
 */

#include "system/power_manager.h"
#include <driver/adc.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_pm.h>
#include <esp_adc_cal.h>

Power_Manager::Power_Manager() {
    // Constructor
}

Power_Manager::~Power_Manager() {
    if (adc_handle_) {
        adc_oneshot_del_unit(adc_handle_);
    }
    if (adc_cali_handle_) {
        adc_cali_delete_scheme_curve_fitting(adc_cali_handle_);
    }
}

bool Power_Manager::begin() {
    // Configure ADC for battery reading
    adc_oneshot_unit_init_cfg_t init_cfg = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    esp_err_t err = adc_oneshot_new_unit(&init_cfg, &adc_handle_);
    if (err != ESP_OK) return false;
    
    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_12,
    };
    err = adc_oneshot_config_channel(adc_handle_, BATTERY_ADC_PIN, &chan_cfg);
    if (err != ESP_OK) return false;
    
    // Calibration
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_12,
    };
    err = adc_cali_create_scheme_curve_fitting(&cali_cfg, &adc_cali_handle_);
    if (err == ESP_OK) {
        adc_calibrated_ = true;
    }
    
    // Configure GPIO for USB detect, charge status, power hold
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << USB_DETECT_PIN) | (1ULL << CHG_STAT_PIN) | (1ULL << POWER_HOLD_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    
    // Enable power hold to keep device on
    gpio_set_level(POWER_HOLD_PIN, 1);
    
    // Initial readings
    readBattery();
    checkUSBPower();
    checkChargeStatus();
    updateBatteryPercentage();
    
    // Get wakeup cause
    wakeup_cause_ = esp_sleep_get_wakeup_cause();
    
    // Configure wakeup sources
    configureWakeupSources();
    
    return true;
}

void Power_Manager::update(uint32_t now_ms) {
    // Read battery periodically
    static uint32_t last_battery_read = 0;
    if (now_ms - last_battery_read >= 5000) { // Every 5 seconds
        readBattery();
        checkUSBPower();
        checkChargeStatus();
        updateBatteryPercentage();
        last_battery_read = now_ms;
        
        if (battery_cb_) {
            battery_cb_(battery_voltage_, battery_percent_, charging_);
        }
        
        handleLowBattery();
    }
    
    // Auto light sleep
    if (auto_light_sleep_ && !usb_powered_) {
        if (now_ms - last_activity_ms_ >= light_sleep_threshold_) {
            enterLightSleep(0);
            last_activity_ms_ = now_ms;
        }
    }
}

void Power_Manager::readBattery() {
    int adc_raw = 0;
    int sum = 0;
    for (int i = 0; i < ADC_SAMPLES; i++) {
        int raw;
        if (adc_oneshot_read(adc_handle_, BATTERY_ADC_PIN, &raw) == ESP_OK) {
            sum += raw;
        }
    }
    adc_raw = sum / ADC_SAMPLES;
    
    int voltage_mv = 0;
    if (adc_calibrated_) {
        adc_cali_raw_to_voltage(adc_cali_handle_, adc_raw, &voltage_mv);
    } else {
        // Approximate conversion for 12-bit ADC with 11dB attenuation
        voltage_mv = (adc_raw * 3300) / 4095;
    }
    
    // Apply voltage divider ratio
    battery_voltage_ = (voltage_mv * VOLTAGE_DIVIDER_RATIO) / 1000.0f;
}

void Power_Manager::checkUSBPower() {
    usb_powered_ = (gpio_get_level(USB_DETECT_PIN) == 1);
}

void Power_Manager::checkChargeStatus() {
    // CHG_STAT_PIN: LOW = charging, HIGH = not charging (or full)
    charging_ = (gpio_get_level(CHG_STAT_PIN) == 0);
}

void Power_Manager::updateBatteryPercentage() {
    // LiPo battery curve approximation
    if (battery_voltage_ >= BATTERY_MAX_VOLTAGE) {
        battery_percent_ = 100;
    } else if (battery_voltage_ <= BATTERY_MIN_VOLTAGE) {
        battery_percent_ = 0;
    } else {
        // Linear approximation with voltage curve correction
        float range = BATTERY_MAX_VOLTAGE - BATTERY_MIN_VOLTAGE;
        float pos = battery_voltage_ - BATTERY_MIN_VOLTAGE;
        battery_percent_ = (uint8_t)((pos / range) * 100);
        
        // Apply curve correction for more accurate percentage
        if (battery_voltage_ > 4.0) battery_percent_ = 100 - (4.2 - battery_voltage_) * 50;
        else if (battery_voltage_ > 3.7) battery_percent_ = 75 + (battery_voltage_ - 3.7) * 100;
        else if (battery_voltage_ > 3.5) battery_percent_ = 25 + (battery_voltage_ - 3.5) * 250;
        else battery_percent_ = (battery_voltage_ - 3.0) * 50;
        
        if (battery_percent_ > 100) battery_percent_ = 100;
    }
    
    low_battery_ = (battery_voltage_ < BATTERY_LOW_THRESHOLD);
}

void Power_Manager::handleLowBattery() {
    if (low_battery_ && !usb_powered_ && !charging_) {
        // Show warning, reduce CPU frequency, prepare for sleep
        setCPUFrequency(80); // Reduce to 80MHz
        
        if (battery_voltage_ < BATTERY_MIN_VOLTAGE + 0.1f) {
            // Critical - enter deep sleep
            showMessage("Critical Battery", "Entering deep sleep");
            delay(2000);
            enterDeepSleep(0);
        }
    }
}

void Power_Manager::configureWakeupSources() {
    // Configure GPIO wakeup for buttons
    // BtnA = GPIO37, BtnB = GPIO38 (Cardputer ADV typical)
    uint64_t wakeup_mask = (1ULL << 37) | (1ULL << 38);
    esp_sleep_enable_ext1_wakeup(wakeup_mask, ESP_EXT1_WAKEUP_ANY_HIGH);
}

void Power_Manager::enterLightSleep(uint32_t duration_ms) {
    if (sleep_cb_) sleep_cb_();
    
    if (duration_ms > 0) {
        esp_sleep_enable_timer_wakeup(duration_ms * 1000);
    }
    
    esp_light_sleep_start();
    
    // After wakeup
    wakeup_cause_ = esp_sleep_get_wakeup_cause();
    if (wakeup_cb_) wakeup_cb_(wakeup_cause_);
}

void Power_Manager::enterDeepSleep(uint32_t duration_ms) {
    if (sleep_cb_) sleep_cb_();
    
    // Save state to RTC memory if needed
    
    if (duration_ms > 0) {
        esp_sleep_enable_timer_wakeup(duration_ms * 1000);
    }
    
    // Keep power hold active during deep sleep
    gpio_hold_en(GPIO_NUM_4);
    gpio_deep_sleep_hold_en();
    
    esp_deep_sleep_start();
}

void Power_Manager::enterDeepSleepWithWakeup(uint32_t duration_ms, uint64_t wakeup_gpio_mask) {
    if (sleep_cb_) sleep_cb_();
    
    if (duration_ms > 0) {
        esp_sleep_enable_timer_wakeup(duration_ms * 1000);
    }
    
    if (wakeup_gpio_mask) {
        esp_sleep_enable_ext1_wakeup(wakeup_gpio_mask, ESP_EXT1_WAKEUP_ANY_HIGH);
    }
    
    gpio_hold_en(GPIO_NUM_4);
    gpio_deep_sleep_hold_en();
    
    esp_deep_sleep_start();
}

void Power_Manager::setCPUFrequency(int freq_mhz) {
    // Set CPU frequency using esp_pm_configure
    esp_pm_config_t pm_config = {
        .max_freq_mhz = freq_mhz,
        .min_freq_mhz = freq_mhz,
        .light_sleep_enable = true
    };
    esp_pm_configure(&pm_config);
}

void Power_Manager::enableAutoLightSleep(bool enable) {
    auto_light_sleep_ = enable;
}

void Power_Manager::setLightSleepThreshold(uint32_t idle_ms) {
    light_sleep_threshold_ = idle_ms;
}

void Power_Manager::enableModemSleep(bool enable) {
    if (enable) {
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    } else {
        esp_wifi_set_ps(WIFI_PS_NONE);
    }
}

void Power_Manager::enableBluetoothSleep(bool enable) {
    // Bluetooth modem sleep handled by ESP32 automatically when enabled
    // This is a placeholder for any BT-specific sleep configuration
}