/**
 * OTA Updater - LAUNCHER 3.0.0 Compatible OTA for Cardputer ADV
 * Handles firmware updates via the M5Stack Launcher store
 */

#ifndef OTA_UPDATER_H
#define OTA_UPDATER_H

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Update.h>
#include <ArduinoJson.h>
#include "system/config_manager.h"
#include <functional>

class OTA_Updater {
public:
    OTA_Updater();
    ~OTA_Updater();
    
    bool begin(Config_Manager* config);
    
    // Check for updates
    bool checkForUpdates();
    
    // Perform update
    bool performUpdate(const String& firmware_url, const String& version, const String& checksum);
    
    // Progress callback
    using ProgressCallback = std::function<void(int progress)>;
    void setProgressCallback(ProgressCallback cb) { progress_cb_ = cb; }
    
    // Status
    bool isComplete() const { return update_complete_; }
    bool wasSuccessful() const { return update_success_; }
    const String& getErrorMessage() const { return error_message_; }
    int getProgress() const { return download_progress_; }
    
    // Version info
    String getCurrentVersion() const { return current_version_; }
    String getLatestVersion() const { return latest_version_; }
    bool isUpdateAvailable() const { return update_available_; }
    
    // Manual trigger
    void triggerUpdateCheck();
    void cancelUpdate();
    
    // Launcher 3.0.0 specific
    bool parseLauncherManifest(const String& manifest_json);
    
private:
    Config_Manager* config_ = nullptr;
    
    // Callbacks
    ProgressCallback progress_cb_;
    
    // State
    bool update_complete_ = false;
    bool update_success_ = false;
    bool update_in_progress_ = false;
    bool update_available_ = false;
    int download_progress_ = 0;
    String error_message_;
    
    // Version tracking
    String current_version_;
    String latest_version_;
    String firmware_url_;
    String firmware_checksum_;
    size_t firmware_size_ = 0;
    
    // Launcher manifest
    struct LauncherManifest {
        String version;
        String url;
        String checksum;
        size_t size;
        String channel;
        String notes;
        bool mandatory;
        uint32_t launcher_min_version;
    };
    LauncherManifest manifest_;
    
    // WiFi
    bool ensureWiFiConnected();
    
    // Download
    bool downloadFirmware();
    bool writeFirmwareToFlash();
    
    // Verification
    bool verifyChecksum(const uint8_t* data, size_t len, const String& expected);
    
    // Rollback
    bool rollbackToFactory();
    
    // HTTP
    static const char* USER_AGENT;
    static const uint32_t HTTP_TIMEOUT_MS;
    static const uint32_t DOWNLOAD_TIMEOUT_MS;
};

#endif // OTA_UPDATER_H