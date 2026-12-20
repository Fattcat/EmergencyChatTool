#pragma once
// Wire protocol: frame header, AES-128-GCM, key derivation (PBKDF2 / HMAC-SHA256)
// and the persistent nonce counter. See docs/PROTOCOL.md.
#include <Arduino.h>
#include <Preferences.h>
#include "mbedtls/gcm.h"
#include "mbedtls/md.h"
#include "config.h"

#pragma pack(push, 1)
struct Hdr {            // 12 bytes. `ttl` is NOT authenticated (relays decrement it).
    uint8_t  net, type, ttl, flags;   // flags = message kind (see MK_* in chat.h)
    uint16_t src, dst;
    uint32_t id;                      // per-sender counter, also the GCM nonce
};
#pragma pack(pop)
static_assert(sizeof(Hdr) == 12, "Hdr size");

enum : uint8_t { T_MSG = 1, T_ACK_DELIV = 2, T_ACK_READ = 3, T_HELLO = 4 };
#define HDR_LEN 12
#define TAG_LEN 8       // truncated GCM tag

static uint16_t myId = 1;   // set at boot from the chip's unique ID

static inline bool timeReached(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

// Device ID: 16-bit hash of the chip's MAC + a salt that a factory reset changes.
// Chance that two of six friends collide is ~0.02 %.
static uint16_t deviceId(uint32_t salt) {
    uint64_t mac = ESP.getEfuseMac();
    uint32_t h = 2166136261u;
    for (int i = 0; i < 8; i++) { h ^= (uint8_t)(mac >> (8 * i)); h *= 16777619u; }
    for (int i = 0; i < 4; i++) { h ^= (uint8_t)(salt >> (8 * i)); h *= 16777619u; }
    uint16_t id = (uint16_t)(h ^ (h >> 16));
    if (id == 0 || id == BROADCAST_ID) id = 1;
    return id;
}

// ---------------------------------------------------------------- key derivation
static bool hmacSha256(const uint8_t* key, size_t kl, const uint8_t* data, size_t dl, uint8_t out[32]) {
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return mbedtls_md_hmac(info, key, kl, data, dl, out) == 0;
}

// PBKDF2-HMAC-SHA256, single 32-byte output block (RFC 8018).
static bool pbkdf2Sha256(const char* pass, const char* salt, uint32_t iters, uint8_t out[32]) {
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_context_t ctx; mbedtls_md_init(&ctx);
    if (mbedtls_md_setup(&ctx, info, 1) != 0) return false;
    uint8_t u[32], t[32];
    const uint8_t one[4] = { 0, 0, 0, 1 };
    mbedtls_md_hmac_starts(&ctx, (const uint8_t*)pass, strlen(pass));
    mbedtls_md_hmac_update(&ctx, (const uint8_t*)salt, strlen(salt));
    mbedtls_md_hmac_update(&ctx, one, 4);
    mbedtls_md_hmac_finish(&ctx, u);
    memcpy(t, u, 32);
    for (uint32_t i = 1; i < iters; i++) {
        mbedtls_md_hmac_reset(&ctx);
        mbedtls_md_hmac_update(&ctx, u, 32);
        mbedtls_md_hmac_finish(&ctx, u);
        for (int j = 0; j < 32; j++) t[j] ^= u[j];
        if ((i & 1023) == 0) yield();
    }
    memcpy(out, t, 32);
    mbedtls_md_free(&ctx);
    return true;
}

// Network key: used for HELLO (friend discovery) frames.
static void deriveNetKey(const uint8_t gk[32], uint8_t out[16]) {
    uint8_t d[32]; const uint8_t label[4] = { 'n', 'e', 't', '1' };
    hmacSha256(gk, 32, label, 4, d); memcpy(out, d, 16);
}
// Pair key: separates traffic between each two friends (everyone in the group can still derive it).
static void derivePairKey(const uint8_t gk[32], uint16_t a, uint16_t b, uint8_t out[16]) {
    uint16_t lo = a < b ? a : b, hi = a < b ? b : a;
    uint8_t m[8] = { 'p', 'a', 'i', 'r', (uint8_t)lo, (uint8_t)(lo >> 8), (uint8_t)hi, (uint8_t)(hi >> 8) };
    uint8_t d[32]; hmacSha256(gk, 32, m, 8, d); memcpy(out, d, 16);
}

// ---------------------------------------------------------------- nonce counter
// Persistent so a nonce is never reused, even after a reboot or crash.
static Preferences meshPrefs;
static uint32_t txCtr = 0;

static void ctrInit() {
    meshPrefs.begin("mesh", false);
    txCtr = meshPrefs.getUInt("ctr", 1000) + 32;
    meshPrefs.putUInt("ctr", txCtr);
}
static uint32_t nextCtr() {
    uint32_t c = ++txCtr;
    if ((c & 7) == 0) meshPrefs.putUInt("ctr", c);   // after a crash the next boot adds +32
    return c;
}

// ---------------------------------------------------------------- AES-128-GCM
static void makeNonce(uint16_t src, uint32_t id, uint8_t n[12]) {
    memset(n, 0, 12);
    n[0] = src & 0xFF; n[1] = src >> 8;
    memcpy(n + 2, &id, 4);
}
static void makeAad(const Hdr& h, uint8_t a[11]) {
    uint16_t s = h.src, d = h.dst; uint32_t i = h.id;
    a[0] = h.net; a[1] = h.type; a[2] = h.flags;
    memcpy(a + 3, &s, 2); memcpy(a + 5, &d, 2); memcpy(a + 7, &i, 4);
}
static bool gcmEnc(const uint8_t* key, const Hdr& h, const uint8_t* in, size_t n, uint8_t* out, uint8_t* tag) {
    uint8_t nonce[12], aad[11];
    makeNonce(h.src, h.id, nonce); makeAad(h, aad);
    mbedtls_gcm_context c; mbedtls_gcm_init(&c);
    bool ok = mbedtls_gcm_setkey(&c, MBEDTLS_CIPHER_ID_AES, key, 128) == 0 &&
              mbedtls_gcm_crypt_and_tag(&c, MBEDTLS_GCM_ENCRYPT, n, nonce, 12, aad, 11, in, out, TAG_LEN, tag) == 0;
    mbedtls_gcm_free(&c);
    return ok;
}
static bool gcmDec(const uint8_t* key, const Hdr& h, const uint8_t* in, size_t n, const uint8_t* tag, uint8_t* out) {
    uint8_t nonce[12], aad[11];
    makeNonce(h.src, h.id, nonce); makeAad(h, aad);
    mbedtls_gcm_context c; mbedtls_gcm_init(&c);
    bool ok = mbedtls_gcm_setkey(&c, MBEDTLS_CIPHER_ID_AES, key, 128) == 0 &&
              mbedtls_gcm_auth_decrypt(&c, n, nonce, 12, aad, 11, tag, TAG_LEN, in, out) == 0;
    mbedtls_gcm_free(&c);
    return ok;
}

// Builds a complete frame. Returns its length, or -1 on failure.
static int buildFrame(uint8_t type, uint16_t dst, uint32_t id, const uint8_t* key,
                      const uint8_t* pl, size_t pln, uint8_t* out, uint8_t flags = 0) {
    Hdr h; h.net = PROTO_MAGIC; h.type = type; h.ttl = MAX_HOPS; h.flags = flags;
    h.src = myId; h.dst = dst; h.id = id;
    memcpy(out, &h, HDR_LEN);
    if (!gcmEnc(key, h, pl, pln, out + HDR_LEN, out + HDR_LEN + pln)) return -1;
    return (int)(HDR_LEN + pln + TAG_LEN);
}
