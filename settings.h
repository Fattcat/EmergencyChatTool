#pragma once
// User settings (stored in NVS) and group-code helpers.
// Everything here is changed on the device; nothing needs editing in source files.
#include <Preferences.h>
#include "mesh.h"

struct Settings {
    bool    configured;           // first-run wizard finished
    char    name[16];             // shown to friends
    char    code[32];             // group code (normalised, upper case)
    uint8_t groupKey[32];         // PBKDF2 of the code
    bool    saveHistory;          // keep messages across restarts (off by default)
    bool    historyOnSD;          // store history on the SD card instead of internal flash
    bool    sound, autoReply, relay;
    uint8_t brightness;           // 0 low, 1 medium, 2 high
    uint8_t region, range, sosIdx;
    int8_t  power;                // dBm
    uint32_t idSalt;              // changed by factory reset -> new device ID
};
static Settings cfg;
static uint8_t netKey[16];        // derived from groupKey, used for HELLO frames

static const char* CODE_ALPHABET = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";   // no 0/O/1/I

static void settingsDefaults() {
    memset(&cfg, 0, sizeof cfg);
    cfg.sound = true; cfg.autoReply = true; cfg.relay = true;
    cfg.brightness = 2;
    cfg.region = DEFAULT_REGION; cfg.range = DEFAULT_RANGE; cfg.sosIdx = 1;
    cfg.power = REGIONS[DEFAULT_REGION].defaultPower;
}

static void settingsSave() {
    Preferences p; p.begin("cfg", false);
    p.putBool("conf", cfg.configured);
    p.putString("name", cfg.name);
    p.putString("code", cfg.code);
    p.putBytes("gk", cfg.groupKey, 32);
    p.putBool("hist", cfg.saveHistory); p.putBool("histsd", cfg.historyOnSD);
    p.putBool("snd", cfg.sound); p.putBool("auto", cfg.autoReply); p.putBool("relay", cfg.relay);
    p.putUChar("bri", cfg.brightness); p.putUChar("reg", cfg.region);
    p.putUChar("rng", cfg.range); p.putUChar("sos", cfg.sosIdx);
    p.putChar("pwr", cfg.power); p.putUInt("salt", cfg.idSalt);
    p.end();
}

static void settingsLoad() {
    settingsDefaults();
    Preferences p; p.begin("cfg", false);
    cfg.configured  = p.getBool("conf", false);
    strncpy(cfg.name, p.getString("name", "").c_str(), sizeof cfg.name - 1);
    strncpy(cfg.code, p.getString("code", "").c_str(), sizeof cfg.code - 1);
    p.getBytes("gk", cfg.groupKey, 32);
    cfg.saveHistory = p.getBool("hist", false);
    cfg.historyOnSD = p.getBool("histsd", false);
    cfg.sound       = p.getBool("snd", true);
    cfg.autoReply   = p.getBool("auto", true);
    cfg.relay       = p.getBool("relay", true);
    cfg.brightness  = p.getUChar("bri", 2) % 3;
    cfg.region      = p.getUChar("reg", DEFAULT_REGION); if (cfg.region >= N_REGIONS) cfg.region = DEFAULT_REGION;
    cfg.range       = p.getUChar("rng", DEFAULT_RANGE);  if (cfg.range >= N_RANGES) cfg.range = DEFAULT_RANGE;
    cfg.sosIdx      = p.getUChar("sos", 1);              if (cfg.sosIdx >= N_SOS) cfg.sosIdx = 1;
    cfg.power       = p.getChar("pwr", REGIONS[cfg.region].defaultPower);
    cfg.idSalt      = p.getUInt("salt", 0);
    p.end();
    if (cfg.configured) deriveNetKey(cfg.groupKey, netKey);
}

// Pushes settings into the radio layer. Call radioInit() afterwards to re-tune the radio.
static void settingsApplyRuntime() {
    rcfg.freqMHz = REGIONS[cfg.region].freqMHz;
    rcfg.dutyPct = REGIONS[cfg.region].dutyPct;
    rcfg.sf      = RANGES[cfg.range].sf;
    rcfg.powerDbm = cfg.power;
    relayEnabled = cfg.relay;
    myId = deviceId(cfg.idSalt);
}

// ---------------------------------------------------------------- group code
static void normalizeCode(const char* in, char* out, size_t n) {
    size_t k = 0;
    for (; *in && k + 1 < n; in++) {
        char c = toupper((unsigned char)*in);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out[k++] = c;
    }
    out[k] = 0;
}
static void formatCode(const char* code, char* out, size_t n) {   // ABCDEFGHJKLM -> ABCD-EFGH-JKLM
    size_t k = 0;
    for (size_t i = 0; code[i] && k + 2 < n; i++) {
        if (i && i % 4 == 0) out[k++] = '-';
        out[k++] = code[i];
    }
    out[k] = 0;
}
static void generateCode(char* out13) {                           // 12 chars x 5 bits = 60 bits
    for (int i = 0; i < 12; i++) out13[i] = CODE_ALPHABET[esp_random() & 31];
    out13[12] = 0;
}
// Derives all keys from the code (about a second) and stores them.
static void setGroupCode(const char* raw) {
    normalizeCode(raw, cfg.code, sizeof cfg.code);
    pbkdf2Sha256(cfg.code, "LoRaChat-v1", 10000, cfg.groupKey);
    deriveNetKey(cfg.groupKey, netKey);
    settingsSave();
}
