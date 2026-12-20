// Headless relay node: place it on a ridge or a hut roof to extend the range of the group.
// It re-broadcasts every LoRa Chat frame it hears (flood + TTL + de-duplication).
// It knows no keys or group codes and cannot read anything - it only sees headers.
// Build: pio run -e repeater -t upload   (EU 868)   |   pio run -e repeater_us -t upload   (US 915)
#include "mesh.h"

void setup() {
    Serial.begin(115200);
    setCpuFrequencyMhz(80);
    btStop();
#if STATUS_LED >= 0
    pinMode(STATUS_LED, OUTPUT);
#endif
    myId = deviceId(0);
    relayEnabled = true;
    if (!radioInit()) {
        while (true) {                       // fast blinking = radio problem
#if STATUS_LED >= 0
            digitalWrite(STATUS_LED, !digitalRead(STATUS_LED));
#endif
            delay(150);
        }
    }
    Serial.printf("[repeater] id=%04X %s ready\n", myId, REGIONS[DEFAULT_REGION].name);
}

void loop() {
    meshLoop();
    static uint32_t t = 0;
    if (millis() - t > 10000) {
        t = millis();
        Serial.printf("[stat] rx=%lu tx=%lu relayed=%lu queue=%d rssi=%d\n",
                      (unsigned long)rxCount, (unsigned long)txCount, (unsigned long)relayCount, txPending(), lastRssi);
    }
    delay(1);
}
