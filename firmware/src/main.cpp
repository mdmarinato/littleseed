#include <Arduino.h>
#include "Engine.h"
#include <M5Cardputer.h>

using namespace mdma;

FirmwareEngine engine;

void setup() {
    // Initialize M5Cardputer (power, I2C, etc.)
    M5Cardputer.begin();
    
    // Initialize serial for debug
    Serial.begin(115200);
    delay(100);
    Serial.println("\n\n=== MDMA-ADV Firmware Starting ===");
    Serial.println("Cardputer ADV Musical Firmware");
    Serial.println("Target: Launcher 3.0.0 OTA");
    Serial.println("Build: " __DATE__ " " __TIME__);
    
    // Initialize engine
    if (!engine.begin()) {
        Serial.println("ERROR: Engine initialization failed!");
        while (1) {
            M5Cardputer.Display.fillScreen(TFT_RED);
            M5Cardputer.Display.setTextColor(TFT_WHITE);
            M5Cardputer.Display.drawString("INIT FAILED", 50, 60);
            delay(1000);
        }
    }
    
    Serial.println("Engine initialized successfully");
    Serial.println("Audio task on Core 1");
    Serial.println("Analysis/UI tasks on Core 0");
    Serial.println("Ready for performance!");
}

void loop() {
    // Main loop runs on Core 0 (Arduino default)
    // Tasks are running on FreeRTOS
    // Just keep alive and handle any non-RTOS work
    
    M5Cardputer.update();
    
    // Check battery periodically
    static uint32_t last_batt = 0;
    if (millis() - last_batt > 5000) {
        last_batt = millis();
        // Battery reading would go here
    }
    
    // Feed watchdog
    vTaskDelay(pdMS_TO_TICKS(100));
}
