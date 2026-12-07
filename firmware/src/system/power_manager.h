/**
 * Power Manager - Battery, Sleep, USB Power Management for Cardputer ADV
 */

#ifndef POWER_MANAGER_H
#define POWER_MANAGER_H

#include <Arduino.h>
#include <driver/adc.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_pm.h>
#include <functional>

class Power_Manager {
public:
    Power_Manager();
    ~Power_Manager();
    
    bool begin();
    void update(uint32_t now_ms);
    
    // Battery
    float getBatteryVoltage() const { return battery_voltage_; }
    uint8_t getBatteryPercentage() const { return battery_percent_; }
    bool isCharging() const { return charging_; }
    bool isUSBPowered() const { return usb_powered_; }
    
    // Sleep
    void enterLightSleep(uint32_t duration_ms = 0);
    void enterDeepSleep(uint32_t duration_ms = 0);
    void enterDeepSleepWithWakeup(uint32_t duration_ms, uint64_t wakeup_gpio_mask);
    
    // Power management
    void setCPUFrequency(int freq_mhz);
    void enableAutoLightSleep(bool enable);
    void setLightSleepThreshold(uint32_t idle_ms);
    
    // Callbacks
    using BatteryCallback = std::function<void(float voltage, uint8_t percent, bool charging)>;
    using SleepCallback = std::function<void()>;
    using WakeupCallback = std::function<void(esp_sleep_wakeup_cause_t cause)>;
    
    void setBatteryCallback(BatteryCallback cb) { battery_cb_ = cb; }
    void setSleepCallback(SleepCallback cb) { sleep_cb_ = cb; }
    void setWakeupCallback(WakeupCallback cb) { wakeup_cb_ = cb; }
    
    // Status
    esp_sleep_wakeup_cause_t getWakeupCause() const { return wakeup_cause_; }
    uint32_t getSleepTimeMs() const { return sleep_time_ms_; }
    
    // Low power modes
    void enableModemSleep(bool enable);
    void enableBluetoothSleep(bool enable);
    
private:
    // Hardware pins (Cardputer ADV)
    static constexpr int BATTERY_ADC_PIN = 1;  // GPIO1 - Battery voltage divider
    static constexpr int USB_DETECT_PIN = 2;   // GPIO2 - USB power detect
    static constexpr int CHG_STAT_PIN = 3;     // GPIO3 - Charge status
    static constexpr int POWER_HOLD_PIN = 4;   // GPIO4 - Power hold (keep on)
    
    // ADC calibration
    static constexpr float ADC_ATTEN = ADC_ATTEN_DB_11; // 0-3.3V range
    static constexpr float VOLTAGE_DIVIDER_RATIO = 2.0f; // 100k/100k divider
    static constexpr int ADC_SAMPLES = 64;
    
    // Battery curves (LiPo 3.7V)
    static constexpr float BATTERY_MAX_VOLTAGE = 4.2f;
    static constexpr float BATTERY_MIN_VOLTAGE = 3.0f;
    static constexpr float BATTERY_LOW_THRESHOLD = 3.3f;
    
    // State
    float battery_voltage_ = 0.0f;
    uint8_t battery_percent_ = 0;
    bool charging_ = false;
    bool usb_powered_ = false;
    bool low_battery_ = false;
    
    esp_sleep_wakeup_cause_t wakeup_cause_ = ESP_SLEEP_WAKEUP_UNDEFINED;
    uint32_t sleep_time_ms_ = 0;
    
    // Power management
    bool auto_light_sleep_ = false;
    uint32_t light_sleep_threshold_ = 5000; // ms
    uint32_t last_activity_ms_ = 0;
    
    // Callbacks
    BatteryCallback battery_cb_;
    SleepCallback sleep_cb_;
    WakeupCallback wakeup_cb_;
    
    // Private methods
    void readBattery();
    void checkUSBPower();
    void checkChargeStatus();
    void updateBatteryPercentage();
    void handleLowBattery();
    void configureWakeupSources();
    
    // ADC
    adc_oneshot_unit_handle_t adc_handle_ = nullptr;
    adc_cali_handle_t adc_cali_handle_ = nullptr;
    bool adc_calibrated_ = false;
};

#endif // POWER_MANAGER_H