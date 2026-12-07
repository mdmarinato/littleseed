/**
 * Config Manager Implementation - Persistent configuration storage for Cardputer ADV
 * Uses SPIFFS for filesystem storage
 */

#include "system/config_manager.h"
#include <SPIFFS.h>
#include <ArduinoJson.h>

Config_Manager::Config_Manager() {
    // Constructor
}

Config_Manager::~Config_Manager() {
    if (dirty_) save();
}

bool Config_Manager::begin() {
    if (!SPIFFS.begin(true)) {
        return false;
    }
    
    ensurePresetDir();
    load();
    applyDefaults();
    
    return true;
}

void Config_Manager::update(uint32_t now_ms) {
    // Debounced save
    if (dirty_ && now_ms - last_save_ >= SAVE_INTERVAL_MS) {
        save();
        last_save_ = now_ms;
    }
}

template<typename T>
bool Config_Manager::get(const char* key, T& value) const {
    // This is a template - explicit specializations below
    return false;
}

template<typename T>
bool Config_Manager::set(const char* key, const T& value) {
    // This is a template - explicit specializations below
    return false;
}

bool Config_Manager::getBool(const char* key, bool default_value) const {
    if (config_doc_[key].is<bool>()) {
        return config_doc_[key].as<bool>();
    }
    return default_value;
}

void Config_Manager::setBool(const char* key, bool value) {
    config_doc_[key] = value;
    dirty_ = true;
}

int Config_Manager::getInt(const char* key, int default_value) const {
    if (config_doc_[key].is<int>()) {
        return config_doc_[key].as<int>();
    }
    return default_value;
}

void Config_Manager::setInt(const char* key, int value) {
    config_doc_[key] = value;
    dirty_ = true;
}

float Config_Manager::getFloat(const char* key, float default_value) const {
    if (config_doc_[key].is<float>()) {
        return config_doc_[key].as<float>();
    }
    return default_value;
}

void Config_Manager::setFloat(const char* key, float value) {
    config_doc_[key] = value;
    dirty_ = true;
}

String Config_Manager::getString(const char* key, const String& default_value) const {
    if (config_doc_[key].is<const char*>()) {
        return String(config_doc_[key].as<const char*>());
    }
    return default_value;
}

void Config_Manager::setString(const char* key, const String& value) {
    config_doc_[key] = value.c_str();
    dirty_ = true;
}

void Config_Manager::factoryReset() {
    config_doc_.clear();
    applyDefaults();
    save();
}

bool Config_Manager::save() {
    File file = SPIFFS.open(CONFIG_FILE, "w");
    if (!file) return false;
    
    // Create backup first
    if (SPIFFS.exists(CONFIG_FILE)) {
        SPIFFS.remove(BACKUP_FILE);
        SPIFFS.rename(CONFIG_FILE, BACKUP_FILE);
    }
    
    size_t written = serializeJson(config_doc_, file);
    file.close();
    
    if (written > 0) {
        dirty_ = false;
        last_save_ = millis();
        return true;
    }
    return false;
}

bool Config_Manager::load() {
    if (!SPIFFS.exists(CONFIG_FILE)) {
        return false;
    }
    
    File file = SPIFFS.open(CONFIG_FILE, "r");
    if (!file) return false;
    
    DeserializationError error = deserializeJson(config_doc_, file);
    file.close();
    
    return error == DeserializationError::Ok;
}

bool Config_Manager::exportToFile(const char* filename) {
    File file = SPIFFS.open(filename, "w");
    if (!file) return false;
    
    size_t written = serializeJsonPretty(config_doc_, file);
    file.close();
    
    return written > 0;
}

bool Config_Manager::importFromFile(const char* filename) {
    if (!SPIFFS.exists(filename)) return false;
    
    File file = SPIFFS.open(filename, "r");
    if (!file) return false;
    
    JsonDocument new_doc;
    DeserializationError error = deserializeJson(new_doc, file);
    file.close();
    
    if (error != DeserializationError::Ok) return false;
    
    config_doc_ = new_doc;
    dirty_ = true;
    save();
    
    return true;
}

void Config_Manager::applyDefaults() {
    // Firmware info
    if (!config_doc_.containsKey("fw_version")) config_doc_["fw_version"] = "1.0.0";
    if (!config_doc_.containsKey("launcher_version")) config_doc_["launcher_version"] = 30000;
    
    // OTA settings
    if (!config_doc_.containsKey("ota_auto_check")) config_doc_["ota_auto_check"] = true;
    if (!config_doc_.containsKey("ota_url")) config_doc_["ota_url"] = "https://ota.cardputer-adv.com";
    
    // Audio settings
    if (!config_doc_.containsKey("master_volume")) config_doc_["master_volume"] = 0.8;
    if (!config_doc_.containsKey("sample_rate")) config_doc_["sample_rate"] = 44100;
    
    // MIDI settings
    if (!config_doc_.containsKey("midi_usb_device")) config_doc_["midi_usb_device"] = true;
    if (!config_doc_.containsKey("midi_usb_host")) config_doc_["midi_usb_host"] = true;
    if (!config_doc_.containsKey("midi_ble")) config_doc_["midi_ble"] = true;
    if (!config_doc_.containsKey("midi_thru")) config_doc_["midi_thru"] = false;
    if (!config_doc_.containsKey("midi_channel")) config_doc_["midi_channel"] = 0; // Omni
    
    // UI settings
    if (!config_doc_.containsKey("ui_brightness")) config_doc_["ui_brightness"] = 200;
    if (!config_doc_.containsKey("ui_timeout")) config_doc_["ui_timeout"] = 30000;
    
    // Power settings
    if (!config_doc_.containsKey("auto_sleep")) config_doc_["auto_sleep"] = true;
    if (!config_doc_["sleep_timeout"]) config_doc_["sleep_timeout"] = 300000; // 5 min
    
    dirty_ = true;
}

void Config_Manager::ensurePresetDir() {
    if (!SPIFFS.exists(PRESET_DIR)) {
        SPIFFS.mkdir(PRESET_DIR);
    }
}