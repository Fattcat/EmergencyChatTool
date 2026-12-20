#pragma once
// Storage: internal SPI flash (LittleFS, wear-levelled) and the optional SD card.
// The ESP32 has no separate EEPROM chip; its "EEPROM" is emulated in the same flash.
#include <LittleFS.h>
#include <SD.h>
#include "settings.h"

static bool sdOk = false;

// The SD card shares the HSPI bus with the LoRa module. Call after radioInit().
static void sdInit() {
    sdOk = SD.begin(SD_CS, loraSPI, 20000000);
    Serial.printf("[sd] %s\n", sdOk ? "ready" : "not found");
}

// Where the message history lives (only used when "Save messages" is on).
static fs::FS& histFS() {
    if (cfg.historyOnSD && sdOk) return SD;
    return LittleFS;
}
static void historyDeleteFiles() {
    LittleFS.remove("/msgs.bin");
    if (sdOk) SD.remove("/msgs.bin");
}
