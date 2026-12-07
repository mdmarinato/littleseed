#pragma once

#include <cstdint>
#include <cstring>
#include <SPIFFS.h>
#include <SD.h>

namespace mdma {

class Storage {
public:
    Storage() : sd_mounted_(false), spiffs_mounted_(false) {}

    bool begin() {
        // Mount SPIFFS for config/presets
        spiffs_mounted_ = SPIFFS.begin(true);
        if (!spiffs_mounted_) {
            // SPIFFS might not be formatted
        }

        // Mount SD card for samples/recordings
        sd_mounted_ = SD.begin();
        
        return spiffs_mounted_ || sd_mounted_;
    }

    // Config/presets on SPIFFS (small, frequent writes)
    bool read_config(const char* path, void* buf, size_t len) {
        if (!spiffs_mounted_) return false;
        File f = SPIFFS.open(path, "r");
        if (!f) return false;
        size_t n = f.read((uint8_t*)buf, len);
        f.close();
        return n == len;
    }

    bool write_config(const char* path, const void* buf, size_t len) {
        if (!spiffs_mounted_) return false;
        File f = SPIFFS.open(path, "w");
        if (!f) return false;
        size_t n = f.write((const uint8_t*)buf, len);
        f.close();
        return n == len;
    }

    // Samples/recordings on SD (large, sequential)
    bool read_sample(const char* path, void* buf, size_t len, size_t offset = 0) {
        if (!sd_mounted_) return false;
        File f = SD.open(path, "r");
        if (!f) return false;
        if (!f.seek(offset)) { f.close(); return false; }
        size_t n = f.read((uint8_t*)buf, len);
        f.close();
        return n == len;
    }

    // Open file for streaming (granular engine)
    File open_sample_stream(const char* path) {
        if (!sd_mounted_) return File();
        return SD.open(path, "r");
    }

    bool write_recording(const char* path, const void* buf, size_t len) {
        if (!sd_mounted_) return false;
        File f = SD.open(path, "w");
        if (!f) return false;
        size_t n = f.write((const uint8_t*)buf, len);
        f.close();
        return n == len;
    }

    bool append_recording(const char* path, const void* buf, size_t len) {
        if (!sd_mounted_) return false;
        File f = SD.open(path, "a");
        if (!f) return false;
        size_t n = f.write((const uint8_t*)buf, len);
        f.close();
        return n == len;
    }

    // List files
    int list_samples(char* names[], int max_names, size_t max_name_len) {
        if (!sd_mounted_) return 0;
        File root = SD.open("/samples");
        if (!root || !root.isDirectory()) return 0;
        
        int count = 0;
        File f = root.openNextFile();
        while (f && count < max_names) {
            if (!f.isDirectory()) {
                strncpy(names[count], f.name(), max_name_len - 1);
                names[count][max_name_len - 1] = '\0';
                count++;
            }
            f = root.openNextFile();
        }
        root.close();
        return count;
    }

    // Space info
    uint32_t spiffs_free() const { return spiffs_mounted_ ? SPIFFS.totalBytes() - SPIFFS.usedBytes() : 0; }
    uint32_t spiffs_total() const { return spiffs_mounted_ ? SPIFFS.totalBytes() : 0; }
    uint64_t sd_free() const { return sd_mounted_ ? SD.totalBytes() - SD.usedBytes() : 0; }
    uint64_t sd_total() const { return sd_mounted_ ? SD.totalBytes() : 0; }

    bool has_sd() const { return sd_mounted_; }
    bool has_spiffs() const { return spiffs_mounted_; }

private:
    bool sd_mounted_;
    bool spiffs_mounted_;
};

} // namespace mdma