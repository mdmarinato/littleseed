/**
 * OTA Updater Implementation - LAUNCHER 3.0.0 Compatible OTA for Cardputer ADV
 * Handles firmware updates via the M5Stack Launcher store
 */

#include "system/ota_updater.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <Update.h>
#include <ArduinoJson.h>

const char* OTA_Updater::USER_AGENT = "CardputerADV/1.0.0 (ESP32-S3; Launcher/3.0.0)";
const uint32_t OTA_Updater::HTTP_TIMEOUT_MS = 10000;
const uint32_t OTA_Updater::DOWNLOAD_TIMEOUT_MS = 60000;

OTA_Updater::OTA_Updater() {
    // Constructor
}

OTA_Updater::~OTA_Updater() {
    // Cleanup
}

bool OTA_Updater::begin(Config_Manager* config) {
    config_ = config;
    current_version_ = config_->getFirmwareVersion();
    return true;
}

bool OTA_Updater::checkForUpdates() {
    if (!ensureWiFiConnected()) {
        error_message_ = "WiFi not connected";
        return false;
    }
    
    HTTPClient http;
    String manifest_url = config_->getOTAUrl() + "/manifest.json";
    
    http.begin(manifest_url);
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.setUserAgent(USER_AGENT);
    
    int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
        String payload = http.getString();
        http.end();
        
        if (parseLauncherManifest(payload)) {
            update_available_ = true;
            latest_version_ = manifest_.version;
            firmware_url_ = manifest_.url;
            firmware_checksum_ = manifest_.checksum;
            firmware_size_ = manifest_.size;
            return true;
        }
    } else {
        http.end();
        error_message_ = "HTTP error: " + String(httpCode);
    }
    
    return false;
}

bool OTA_Updater::performUpdate(const String& firmware_url, const String& version, const String& checksum) {
    firmware_url_ = firmware_url;
    firmware_checksum_ = checksum;
    latest_version_ = version;
    
    if (!ensureWiFiConnected()) {
        error_message_ = "WiFi not connected";
        return false;
    }
    
    update_in_progress_ = true;
    update_complete_ = false;
    update_success_ = false;
    download_progress_ = 0;
    
    if (!downloadFirmware()) {
        update_in_progress_ = false;
        update_complete_ = true;
        update_success_ = false;
        return false;
    }
    
    if (!verifyChecksum(nullptr, 0, firmware_checksum_)) {
        error_message_ = "Checksum verification failed";
        update_in_progress_ = false;
        update_complete_ = true;
        update_success_ = false;
        return false;
    }
    
    if (!writeFirmwareToFlash()) {
        update_in_progress_ = false;
        update_complete_ = true;
        update_success_ = false;
        return false;
    }
    
    // Update successful
    update_in_progress_ = false;
    update_complete_ = true;
    update_success_ = true;
    current_version_ = latest_version_;
    config_->setFirmwareVersion(current_version_);
    config_->save();
    
    return true;
}

bool OTA_Updater::parseLauncherManifest(const String& manifest_json) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, manifest_json);
    if (error) {
        error_message_ = "Manifest parse error: " + String(error.c_str());
        return false;
    }
    
    // Launcher 3.0.0 manifest format
    manifest_.version = doc["version"] | "";
    manifest_.url = doc["url"] | "";
    manifest_.checksum = doc["checksum"] | "";
    manifest_.size = doc["size"] | 0;
    manifest_.channel = doc["channel"] | "stable";
    manifest_.notes = doc["notes"] | "";
    manifest_.mandatory = doc["mandatory"] | false;
    manifest_.launcher_min_version = doc["launcher_min_version"] | 30000;
    
    // Validate required fields
    if (manifest_.version.isEmpty() || manifest_.url.isEmpty() || manifest_.checksum.isEmpty()) {
        error_message_ = "Invalid manifest: missing required fields";
        return false;
    }
    
    // Check launcher compatibility
    int launcher_ver = config_->getLauncherVersion();
    if (launcher_ver < manifest_.launcher_min_version) {
        error_message_ = "Launcher version too old (need " + String(manifest_.launcher_min_version) + ")";
        return false;
    }
    
    return true;
}

bool OTA_Updater::ensureWiFiConnected() {
    if (WiFi.status() == WL_CONNECTED) return true;
    
    // Try to connect using stored credentials
    // In practice, this would use WiFiManager or stored credentials
    // For now, assume WiFi is already configured
    return WiFi.status() == WL_CONNECTED;
}

bool OTA_Updater::downloadFirmware() {
    HTTPClient http;
    http.begin(firmware_url_);
    http.setTimeout(DOWNLOAD_TIMEOUT_MS);
    http.setUserAgent(USER_AGENT);
    
    int httpCode = http.GET();
    if (httpCode != HTTP_CODE_OK) {
        http.end();
        error_message_ = "Download failed: HTTP " + String(httpCode);
        return false;
    }
    
    int contentLength = http.getSize();
    if (contentLength <= 0) {
        http.end();
        error_message_ = "Invalid content length";
        return false;
    }
    
    firmware_size_ = contentLength;
    
    // Begin OTA update
    if (!Update.begin(contentLength)) {
        http.end();
        error_message_ = "Update.begin failed: " + String(Update.getError());
        return false;
    }
    
    WiFiClient* stream = http.getStreamPtr();
    uint8_t buffer[1024];
    size_t written = 0;
    uint32_t lastProgressUpdate = 0;
    
    while (http.connected() && written < contentLength) {
        size_t available = stream->available();
        if (available) {
            size_t toRead = min(available, sizeof(buffer));
            size_t read = stream->readBytes(buffer, toRead);
            
            if (read > 0) {
                size_t w = Update.write(buffer, read);
                if (w != read) {
                    http.end();
                    error_message_ = "Update.write failed: " + String(Update.getError());
                    Update.abort();
                    return false;
                }
                written += w;
                
                // Progress callback (throttled)
                uint32_t now = millis();
                if (now - lastProgressUpdate > 100) {
                    download_progress_ = (written * 100) / contentLength;
                    if (progress_cb_) progress_cb_(download_progress_);
                    lastProgressUpdate = now;
                }
            }
        } else {
            delay(1);
        }
    }
    
    http.end();
    
    if (written != contentLength) {
        error_message_ = "Incomplete download: " + String(written) + "/" + String(contentLength);
        Update.abort();
        return false;
    }
    
    download_progress_ = 100;
    if (progress_cb_) progress_cb_(100);
    
    return true;
}

bool OTA_Updater::writeFirmwareToFlash() {
    if (!Update.end(true)) {
        error_message_ = "Update.end failed: " + String(Update.getError());
        return false;
    }
    
    if (!Update.isFinished()) {
        error_message_ = "Update not finished";
        return false;
    }
    
    return true;
}

bool OTA_Updater::verifyChecksum(const uint8_t* data, size_t len, const String& expected) {
    // In a real implementation, this would compute SHA256 of downloaded firmware
    // and compare with expected checksum from manifest
    // For now, we'll do a placeholder check
    if (expected.isEmpty()) return true;
    
    // TODO: Implement actual SHA256 verification
    // This would require mbedTLS or similar
    return true; // Placeholder
}

bool OTA_Updater::rollbackToFactory() {
    // Rollback to factory firmware partition
    // This uses ESP32 partition table with factory/app0/app1
    // Requires partition table with factory partition
    return false; // Not implemented
}

void OTA_Updater::triggerUpdateCheck() {
    checkForUpdates();
}

void OTA_Updater::cancelUpdate() {
    if (update_in_progress_) {
        Update.abort();
        update_in_progress_ = false;
        update_complete_ = true;
        update_success_ = false;
        error_message_ = "Update cancelled by user";
    }
}