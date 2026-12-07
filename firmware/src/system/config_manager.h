/**
 * Config Manager - Persistent configuration storage for Cardputer ADV
 * Uses SPIFFS for filesystem storage
 */

#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <Arduino.h>
#include <SPIFFS.h>
#include <ArduinoJson.h>
#include <map>
#include <string>

class Config_Manager {
public:
    Config_Manager();
    ~Config_Manager();
    
    bool begin();
    void update(uint32_t now_ms);
    
    // Generic get/set
    template<typename T>
    bool get(const char* key, T& value) const;
    
    template<typename T>
    bool set(const char* key, const T& value);
    
    // Typed accessors
    bool getBool(const char* key, bool default_value = false) const;
    void setBool(const char* key, bool value);
    
    int getInt(const char* key, int default_value = 0) const;
    void setInt(const char* key, int value);
    
    float getFloat(const char* key, float default_value = 0.0f) const;
    void setFloat(const char* key, float value);
    
    String getString(const char* key, const String& default_value = "") const;
    void setString(const char* key, const String& value);
    
    // Preset path
    const char* getPresetPath() const { return preset_path_; }
    
    // Factory reset
    void factoryReset();
    
    // Save/Load
    bool save();
    bool load();
    
    // Export/Import (for backup)
    bool exportToFile(const char* filename);
    bool importFromFile(const char* filename);
    
    // OTA settings
    bool getOTAAutoCheck() const { return getBool("ota_auto_check", true); }
    void setOTAAutoCheck(bool enabled) { setBool("ota_auto_check", enabled); }
    
    String getOTAUrl() const { return getString("ota_url", "https://ota.cardputer-adv.com"); }
    void setOTAUrl(const String& url) { setString("ota_url", url); }
    
    // Version info
    String getFirmwareVersion() const { return getString("fw_version", "1.0.0"); }
    void setFirmwareVersion(const String& version) { setString("fw_version", version); }
    
    // Launcher compatibility
    int getLauncherVersion() const { return getInt("launcher_version", 30000); }
    
private:
    static constexpr const char* CONFIG_FILE = "/config.json";
    static constexpr const char* BACKUP_FILE = "/config_backup.json";
    static constexpr const char* PRESET_DIR = "/presets";
    
    char preset_path_[64] = PRESET_DIR;
    
    // In-memory config cache
    JsonDocument config_doc_;
    std::map<String, String> string_cache_;
    
    bool dirty_ = false;
    uint32_t last_save_ = 0;
    static constexpr uint32_t SAVE_INTERVAL_MS = 5000; // Debounce saves
    
    // Default configuration
    void applyDefaults();
    void ensurePresetDir();
};

#endif // CONFIG_MANAGER_H