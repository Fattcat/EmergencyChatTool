#pragma once
// GPS (u-blox NEO-6M): NMEA via TinyGPSPlus and a compact 15-byte location payload.
#include <Arduino.h>
#include <TinyGPSPlus.h>
#include "config.h"

#pragma pack(push, 1)
struct LocPayload {
    int32_t  lat7, lon7;     // degrees * 1e7
    int16_t  alt;            // metres above sea level (GPS altitude: roughly +-10-25 m)
    uint8_t  sats, hdop10;   // satellites in use, HDOP * 10
    uint16_t ageS;           // age of the fix in seconds when the payload was built
    uint8_t  flags;
};
#pragma pack(pop)
static_assert(sizeof(LocPayload) == 15, "LocPayload size");
enum { LF_VALID = 1, LF_SOS = 2, LF_STALE = 4, LF_ALT = 8 };

static TinyGPSPlus gps;
static HardwareSerial gpsSerial(1);
static LocPayload gpsLast;
static uint32_t gpsLastAt = 0;
static bool gpsEver = false;

static void ubxSend(uint8_t cls, uint8_t id, const uint8_t* pl, uint16_t len) {
    uint8_t a = 0, b = 0;
    auto add = [&](uint8_t v) { a += v; b += a; };
    uint8_t hdr[6] = { 0xB5, 0x62, cls, id, (uint8_t)(len & 0xFF), (uint8_t)(len >> 8) };
    gpsSerial.write(hdr, 6);
    add(cls); add(id); add(len & 0xFF); add(len >> 8);
    for (uint16_t i = 0; i < len; i++) { gpsSerial.write(pl[i]); add(pl[i]); }
    gpsSerial.write(a); gpsSerial.write(b);
}

static void gpsInit() {
    gpsSerial.setRxBufferSize(1024);     // the map blocks the loop for a while; do not drop NMEA
    gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX, GPS_TX);
#if GPS_TX >= 0
    // UBX-CFG-NAV5: dynamic model 3 = pedestrian (written from memory; if the module
    // rejects it, it simply keeps its default model).
    uint8_t nav5[36] = { 0 };
    nav5[0] = 0x01;      // mask: apply dynModel
    nav5[2] = 3;         // pedestrian
    delay(200);
    ubxSend(0x06, 0x24, nav5, 36);
#endif
}

static void gpsLoop() {
    int n = 0;
    while (gpsSerial.available() && n++ < 512) gps.encode(gpsSerial.read());
    static uint32_t t = 0;
    if (millis() - t < 500) return;
    t = millis();
    if (gps.location.isValid() && gps.location.age() < 3000) {
        LocPayload p; memset(&p, 0, sizeof p);
        p.lat7 = (int32_t)lround(gps.location.lat() * 1e7);
        p.lon7 = (int32_t)lround(gps.location.lng() * 1e7);
        p.flags = LF_VALID;
        if (gps.altitude.isValid()) {
            p.alt = (int16_t)constrain((int)lround(gps.altitude.meters()), -500, 9000);
            p.flags |= LF_ALT;
        }
        p.sats = gps.satellites.isValid() ? (uint8_t)min(255, (int)gps.satellites.value()) : 0;
        p.hdop10 = gps.hdop.isValid() ? (uint8_t)constrain((int)lround(gps.hdop.hdop() * 10.0), 0, 255) : 255;
        gpsLast = p; gpsLastAt = millis(); gpsEver = true;
    }
}

// Current (or last known) position. Returns true if any position exists, even a stale one.
static bool gpsNow(LocPayload& p) {
    memset(&p, 0, sizeof p);
    if (!gpsEver) {
        p.sats = gps.satellites.isValid() ? (uint8_t)min(255, (int)gps.satellites.value()) : 0;
        p.hdop10 = 255;
        return false;
    }
    p = gpsLast;
    uint32_t age = (millis() - gpsLastAt) / 1000;
    p.ageS = (uint16_t)min((uint32_t)65535, age);
    if (age > 5) p.flags |= LF_STALE;
    return true;
}
