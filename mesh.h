#pragma once
// Mesh / radio layer: LoRa driver, TX queue, flood relay and duty-cycle limiter.
#include <SPI.h>
#include <RadioLib.h>
#include "protocol.h"

struct RadioCfg { float freqMHz; uint8_t sf; int8_t powerDbm; uint8_t dutyPct; };
static RadioCfg rcfg = {
    REGIONS[DEFAULT_REGION].freqMHz, RANGES[DEFAULT_RANGE].sf,
    REGIONS[DEFAULT_REGION].defaultPower, REGIONS[DEFAULT_REGION].dutyPct
};
static bool relayEnabled = true;

// ---------------------------------------------------------------- TX queue
struct TxItem { bool used; uint8_t len; uint32_t notBefore; uint8_t data[160]; };
static TxItem txq[TXQ_SIZE];

static bool txEnqueue(const uint8_t* d, size_t n, uint32_t delayMs) {
    if (n > sizeof(txq[0].data)) return false;
    for (auto& q : txq) {
        if (!q.used) {
            q.used = true; q.len = n; memcpy(q.data, d, n);
            q.notBefore = millis() + delayMs;
            return true;
        }
    }
    return false;   // queue full
}
static int txPending() { int c = 0; for (auto& q : txq) if (q.used) c++; return c; }

// ---------------------------------------------------------------- radio
static SPIClass loraSPI(HSPI);
#ifdef LORA_SX1262
static SX1262 radio = new Module(LORA_NSS, LORA_IRQ, LORA_RST, LORA_AUX, loraSPI);
#else
static SX1276 radio = new Module(LORA_NSS, LORA_IRQ, LORA_RST, LORA_AUX, loraSPI);
#endif

static volatile bool radioIrq = false;
static bool txBusy = false, spiStarted = false;
static uint32_t txStartedAt = 0, nextTxAt = 0;
static int lastRssi = 0; static float lastSnr = 0;
static uint32_t rxCount = 0, txCount = 0, relayCount = 0;

typedef void (*FrameCb)(const Hdr&, const uint8_t*, size_t);
static FrameCb onForMe = nullptr;   // frame addressed to me, or a broadcast
static FrameCb onEcho  = nullptr;   // I heard my own frame relayed by someone else (implicit ACK)

static void IRAM_ATTR onRadioIrq() { radioIrq = true; }

// (Re)initialises the radio from `rcfg`. Also used to apply changed settings.
static bool radioInit() {
    if (!spiStarted) { loraSPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS); spiStarted = true; }
#ifdef LORA_SX1262
    int st = radio.begin(rcfg.freqMHz, LORA_BW_KHZ, rcfg.sf, LORA_CR, LORA_SYNC,
                         rcfg.powerDbm, LORA_PREAMBLE, LORA_TCXO_V);
    radio.setDio2AsRfSwitch(true);   // E22 and similar; modules with TXEN/RXEN pins need extra handling
#else
    int st = radio.begin(rcfg.freqMHz, LORA_BW_KHZ, rcfg.sf, LORA_CR, LORA_SYNC,
                         rcfg.powerDbm, LORA_PREAMBLE);
#endif
    if (st != RADIOLIB_ERR_NONE) { Serial.printf("[radio] init failed: %d\n", st); return false; }
    radio.setPacketReceivedAction(onRadioIrq);
    txBusy = false; radioIrq = false;
    st = radio.startReceive();
    if (st != RADIOLIB_ERR_NONE) { Serial.printf("[radio] RX start failed: %d\n", st); return false; }
    return true;
}

// ---------------------------------------------------------------- relay duplicate suppression
struct Seen { uint16_t src; uint32_t id; uint32_t t; };
static Seen seenTab[48]; static uint8_t seenPos = 0;

static bool seenCheckAdd(uint16_t src, uint32_t id, uint32_t now) {
    for (auto& s : seenTab)
        if (s.t && s.src == src && s.id == id && (now - s.t) < DEDUPE_MS) return true;
    seenTab[seenPos] = { src, id, now | 1 };
    seenPos = (seenPos + 1) % 48;
    return false;
}

// ---------------------------------------------------------------- received frame handling
static void meshOnFrame(const uint8_t* buf, size_t n) {
    if (n < HDR_LEN + TAG_LEN) return;
    Hdr h; memcpy(&h, buf, HDR_LEN);
    if (h.net != PROTO_MAGIC) return;
    if (h.type < T_MSG || h.type > T_HELLO) return;

    if (h.src == myId) {                          // someone relayed my frame -> "a node has it"
        if (onEcho) onEcho(h, buf, n);
        return;
    }
    if (h.dst == myId) {                          // addressed to me: deliver, never relay
        if (onForMe) onForMe(h, buf, n);
        return;
    }
    // Broadcast or somebody else's frame: de-duplicate first.
    if (seenCheckAdd(h.src, h.id, millis())) return;
    if (h.dst == BROADCAST_ID && onForMe) onForMe(h, buf, n);

    if (!relayEnabled || h.ttl == 0) return;
    uint8_t out[255]; memcpy(out, buf, n);
    out[2] = h.ttl - 1;
    // Weaker signal (= farther from the sender) relays sooner: better coverage, fewer collisions.
    int snr = constrain((int)lastSnr, -15, 10);
    uint32_t d = map(snr, -15, 10, RELAY_MIN_MS, RELAY_MAX_MS) + random(0, 250);
    if (txEnqueue(out, n, d)) relayCount++;
}

// ---------------------------------------------------------------- transmit
static void tryStartTx(uint32_t now) {
    if (!timeReached(now, nextTxAt)) return;
    int best = -1;
    for (int i = 0; i < TXQ_SIZE; i++)
        if (txq[i].used && timeReached(now, txq[i].notBefore)) { best = i; break; }
    if (best < 0) return;
    TxItem& q = txq[best];
    uint32_t airMs = radio.getTimeOnAir(q.len) / 1000;
    int st = radio.startTransmit(q.data, q.len);
    if (st == RADIOLIB_ERR_NONE) {
        txBusy = true; txStartedAt = now;
        uint8_t dc = rcfg.dutyPct ? rcfg.dutyPct : 100;
        nextTxAt = now + airMs * (100 / dc) + 1;   // duty-cycle off-time
        txCount++; q.used = false;
#if STATUS_LED >= 0
        digitalWrite(STATUS_LED, HIGH);
#endif
    } else {
        radio.startReceive();
        q.notBefore = now + 500;
    }
}

static void meshLoop() {
    uint32_t now = millis();
    if (radioIrq) {
        radioIrq = false;
        if (txBusy) {
            radio.finishTransmit(); txBusy = false; radio.startReceive();
#if STATUS_LED >= 0
            digitalWrite(STATUS_LED, LOW);
#endif
        } else {
            size_t n = radio.getPacketLength();
            if (n > 0 && n <= 255) {
                uint8_t buf[255];
                if (radio.readData(buf, n) == RADIOLIB_ERR_NONE) {
                    lastRssi = (int)radio.getRSSI(); lastSnr = radio.getSNR(); rxCount++;
                    meshOnFrame(buf, n);
                }
            }
            radio.startReceive();
        }
    }
    if (txBusy && now - txStartedAt > 5000) {     // watchdog: lost TX-done interrupt
        radio.finishTransmit(); txBusy = false; radio.startReceive();
    }
    if (!txBusy) tryStartTx(now);
}
