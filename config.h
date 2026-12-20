#pragma once
// Hardware pins and compile-time constants.
//
// End users do NOT need to edit this file: name, group code and radio options
// are configured on the device itself (first-run wizard + Settings screen).
#include <Arduino.h>

#define FW_VERSION "1.0.0"

// ---------------------------------------------------------------- LoRa module (on HSPI)
// Default is an SX1276 (RFM95W, 868/915 MHz). Uncomment for an SX1262 module (e.g. E22-900M22S).
// #define LORA_SX1262
#define LORA_SCK    14
#define LORA_MISO   16
#define LORA_MOSI   17
#define LORA_NSS    25
#define LORA_RST    32
#define LORA_IRQ    34   // SX1276: DIO0 | SX1262: DIO1
#define LORA_AUX    35   // SX1276: DIO1 | SX1262: BUSY
#define LORA_TCXO_V 0.0f // SX1262 only: TCXO voltage (e.g. 1.8f), 0 = none

// Fixed LoRa parameters. Every device in a network must use the same values.
#define LORA_BW_KHZ   125.0f
#define LORA_CR       5          // coding rate 4/5
#define LORA_SYNC     0x12       // private network sync word
#define LORA_PREAMBLE 12

// ---------------------------------------------------------------- other pins (-1 = not fitted)
#define STATUS_LED 2
#ifndef BL_PIN
#define BL_PIN     21    // display backlight (PWM). Use -1 if the LED pin is tied to 3V3
#endif
#define BUZZ_PIN   22    // passive piezo buzzer
#define GPS_RX     36    // <- NEO-6M TX (GPIO36 is input-only, which is fine for RX)
#define GPS_TX     13    // -> NEO-6M RX (optional; used to select "pedestrian" mode)
#define GPS_BAUD   9600
#define SD_CS      4     // SD card shares the HSPI bus with the LoRa module

// ---------------------------------------------------------------- presets (selected in Settings)
struct RegionPreset { const char* name; float freqMHz; uint8_t dutyPct; int8_t defaultPower; };
static const RegionPreset REGIONS[] = {
    { "EU 868", 869.525f,  10, 14 },   // EU: 10 % duty cycle, 14 dBm (25 mW) is safe
    { "US 915", 915.000f, 100, 20 },   // US/AU/...: no duty-cycle limiter here
};
#define N_REGIONS 2

struct RangePreset { const char* name; uint8_t sf; };
static const RangePreset RANGES[] = {
    { "Fast",     7 },
    { "Balanced", 9 },
    { "Long",    11 },
    { "Maximum", 12 },
};
#define N_RANGES 4

static const int8_t POWERS[] = { 10, 14, 17, 20 };   // dBm
#define N_POWERS 4
static const uint8_t SOS_MINUTES[] = { 1, 3, 5, 10 };
#define N_SOS 4

#ifndef DEFAULT_REGION
#define DEFAULT_REGION 0   // 0 = EU 868, 1 = US 915
#endif
#ifndef DEFAULT_RANGE
#define DEFAULT_RANGE  1   // index into RANGES (Balanced)
#endif

// ---------------------------------------------------------------- protocol / limits
#define PROTO_MAGIC          0x5A
#define BROADCAST_ID         0xFFFF
#define NAME_MAX_LEN         12
#define MAX_TXT              120       // characters per message
#define MAX_HOPS             4         // relay TTL
#define MAX_TRIES            4         // sends before a message is marked failed
#define RETRY_BASE_MS        25000UL   // retry after 25 s, 50 s, 75 s ...
#define DEDUPE_MS            15000UL   // relay duplicate-suppression window
#define TXQ_SIZE             12
#define RELAY_MIN_MS         200
#define RELAY_MAX_MS         1500
#define MAX_CONTACTS         12
#define MAX_MSGS             200
#define LOC_REPLY_MIN_GAP_MS 20000UL   // auto-reply to location pings: max 1 per 20 s per friend
#define MAP_ZMIN             12
#define MAP_ZMAX             18
