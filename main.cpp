// LoRa Chat: off-grid chat, "find my friend" location ping and SOS. No WiFi, no Bluetooth, no internet.
#include "ui.h"

// Handy serial commands for debugging (115200 baud):
//   s = radio/memory stats, g = GPS wiring check, w = reset anti-replay windows
static void serialCmd() {
    while (Serial.available()) {
        char c = Serial.read();
        if (c == 'w') {
            for (int i = 0; i < nCt; i++) ct[i].win = { 0, 0 };
            chatSaveSoon();
            Serial.println("[chat] replay windows reset");
        } else if (c == 's') {
            Serial.printf("[stat] rx=%lu tx=%lu relay=%lu queue=%d msgs=%d friends=%d heap=%u id=%04X\n",
                          (unsigned long)rxCount, (unsigned long)txCount, (unsigned long)relayCount,
                          txPending(), nMsgs, nCt, ESP.getFreeHeap(), myId);
        } else if (c == 'g') {
            Serial.printf("[gps] chars=%lu sentences_with_fix=%lu bad_checksum=%lu sats=%u fix=%d hdop=%.1f\n",
                          (unsigned long)gps.charsProcessed(), (unsigned long)gps.sentencesWithFix(),
                          (unsigned long)gps.failedChecksum(),
                          gps.satellites.isValid() ? (unsigned)gps.satellites.value() : 0,
                          (int)gps.location.isValid(), gps.hdop.isValid() ? gps.hdop.hdop() : -1.0);
        }
    }
}

void setup() {
    Serial.begin(115200);
    setCpuFrequencyMhz(80);      // saves power; the map screen temporarily raises it to 240 MHz
    btStop();                    // Bluetooth off; WiFi is never started
#if STATUS_LED >= 0
    pinMode(STATUS_LED, OUTPUT);
#endif
    LittleFS.begin(true);
    settingsLoad();
    settingsApplyRuntime();
    ctrInit();
    uiInit();                    // splash + touch calibration
    gpsInit();
    if (!radioInit()) uiFatal("LoRa module not found - check wiring");
    sdInit();                    // after radioInit(): shares the HSPI bus, LoRa NSS is already high
    mapInit();
    chatInit();
    onForMe = chatOnFrame;
    onEcho  = chatOnEcho;
    if (!cfg.configured) startWizard();      // first start: create or join a group
    else scheduleHello(random(3000, 10000)); // tell friends in range that I am here
    Serial.printf("[boot] %s id=%04X friends=%d messages=%d heap=%u\n", cfg.name, myId, nCt, nMsgs, ESP.getFreeHeap());
}

void loop() {
    meshLoop();
    gpsLoop();
    chatLoop();
    uiLoop();
    serialCmd();
    delay(1);
}
