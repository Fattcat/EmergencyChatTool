#pragma once
// Chat core: friends (auto-discovered), messages, delivery states, location ping / SOS,
// and the optional message history. Delivery states: clock / 1 tick / 2 grey / 2 green.
#include "storage.h"
#include "gps.h"

enum { ST_PENDING = 0,   // clock : nobody confirmed yet
       ST_NODE    = 1,   // 1 tick: a relay node heard it and passed it on
       ST_DELIV   = 2,   // 2 grey: the friend's device received it (not yet seen)
       ST_READ    = 3,   // 2 green: it was shown on the friend's screen
       ST_FAILED  = 4 }; // red !  : gave up (tap the bubble to retry)
enum { IN_NEW = 0, IN_READ = 1 };                                  // incoming messages
enum { MK_TEXT = 0, MK_LOCREQ = 1, MK_LOC = 2, MK_SOS = 3 };       // message kind = Hdr.flags

struct Win { uint32_t maxId; uint64_t bm; };                       // anti-replay window (64 ids)
struct Contact {
    char name[16]; uint16_t id; uint8_t key[16];
    Win win; uint16_t unread;
    uint32_t heardAt; int16_t rssi;                                // last time heard (0 = this session never)
};
struct Msg {
    uint32_t id; uint8_t contact, dir, status, len, kind;          // dir: 0 received, 1 sent
    LocPayload loc;                                                // kinds 1..3
    char text[MAX_TXT + 1];
    uint8_t lines, tries; uint32_t nextTry;                        // runtime only
};
struct LastLoc { bool have, sos; LocPayload p; uint32_t rxAt; };   // rxAt == 0 -> restored from history

static Contact ct[MAX_CONTACTS]; static int nCt = 0;
static Msg msgs[MAX_MSGS];       static int nMsgs = 0;
static LastLoc lastLoc[MAX_CONTACTS];
static uint32_t lastReplyAt[MAX_CONTACTS]; static bool replied[MAX_CONTACTS];
static uint32_t chatRev = 0;                                        // bumped on every change -> UI redraws
static volatile bool evNewMsg = false, evSOS = false;
static volatile int sosFrom = -1;
static bool sosActive = false; static uint32_t sosNext = 0;
static Preferences chatPrefs;
static bool storeDirty = false; static uint32_t dirtyFirst = 0, dirtyLast = 0;
static bool helloArmed = false, helloEver = false; static uint32_t helloAt = 0, lastHelloSent = 0;

static void chatSaveSoon() {
    uint32_t n = millis();
    if (!storeDirty) { storeDirty = true; dirtyFirst = n; }
    dirtyLast = n;
}

// ---------------------------------------------------------------- anti-replay window
static int winCheck(const Win& w, uint32_t id) {        // 0 new, 1 duplicate, 2 too old
    if (id > w.maxId) return 0;
    uint32_t d = w.maxId - id;
    if (d >= 64) return 2;
    return ((w.bm >> d) & 1ULL) ? 1 : 0;
}
static void winCommit(Win& w, uint32_t id) {
    if (id > w.maxId) {
        uint32_t s = id - w.maxId;
        w.bm = (s >= 64) ? 0ULL : (w.bm << s);
        w.bm |= 1ULL; w.maxId = id;
    } else {
        w.bm |= (1ULL << (w.maxId - id));
    }
}

// ---------------------------------------------------------------- helpers
static int ctByNode(uint16_t id) { for (int i = 0; i < nCt; i++) if (ct[i].id == id) return i; return -1; }
static void cleanText(char* s, int n) { for (int i = 0; i < n; i++) if ((uint8_t)s[i] < 32 || (uint8_t)s[i] > 126) s[i] = '?'; }
static void recalcUnread() {
    for (int i = 0; i < nCt; i++) ct[i].unread = 0;
    for (int i = 0; i < nMsgs; i++)
        if (msgs[i].dir == 0 && msgs[i].status == IN_NEW && msgs[i].contact < nCt) ct[msgs[i].contact].unread++;
}
// Human-readable bubble text for location messages (the binary payload stays in m.loc).
static void makeLocText(Msg& m) {
    char b[MAX_TXT + 1]; const LocPayload& p = m.loc;
    if (m.kind == MK_LOCREQ) {
        snprintf(b, sizeof b, "%s", m.dir ? "PING: where are you?" : "Locating you (ping)");
    } else {
        const char* pre = (m.kind == MK_SOS) ? "SOS! " : "";
        if (p.flags & LF_VALID) {
            int n = snprintf(b, sizeof b, "%sLOCATION %.5f %.5f", pre, p.lat7 / 1e7, p.lon7 / 1e7);
            if (p.flags & LF_ALT) n += snprintf(b + n, sizeof b - n, " alt %dm", (int)p.alt);
            if (p.flags & LF_STALE) snprintf(b + n, sizeof b - n, " (old %us)", (unsigned)p.ageS);
        } else {
            snprintf(b, sizeof b, "%sLOCATION: no GPS fix (%u sat)", pre, p.sats);
        }
    }
    strncpy(m.text, b, MAX_TXT); m.text[MAX_TXT] = 0;
    m.len = strlen(m.text); m.lines = 0;
}

// ---------------------------------------------------------------- contacts (always stored, tiny)
struct __attribute__((packed)) ContactRec { uint16_t id; char name[16]; };
#define CONTACTS_MAGIC 0x4343

static void contactsSave() {
    File f = LittleFS.open("/contacts.bin", "w");
    if (!f) return;
    uint16_t hdr[2] = { CONTACTS_MAGIC, (uint16_t)nCt };
    f.write((uint8_t*)hdr, 4);
    for (int i = 0; i < nCt; i++) {
        ContactRec r; memset(&r, 0, sizeof r); r.id = ct[i].id; strncpy(r.name, ct[i].name, 15);
        f.write((uint8_t*)&r, sizeof r);
    }
    f.close();
}
static void rekeyContacts() {                 // after the group code changed
    if (!cfg.configured) return;
    for (int i = 0; i < nCt; i++) derivePairKey(cfg.groupKey, myId, ct[i].id, ct[i].key);
}
static void loadWindow(Contact& c) {
    char k[8]; snprintf(k, sizeof k, "w%04X", c.id);
    if (chatPrefs.getBytesLength(k) == sizeof(Win)) chatPrefs.getBytes(k, &c.win, sizeof(Win));
}
static void contactsLoad() {
    File f = LittleFS.open("/contacts.bin", "r");
    if (!f) return;
    uint16_t hdr[2];
    if (f.read((uint8_t*)hdr, 4) != 4 || hdr[0] != CONTACTS_MAGIC) { f.close(); return; }
    for (int i = 0; i < hdr[1] && nCt < MAX_CONTACTS; i++) {
        ContactRec r;
        if (f.read((uint8_t*)&r, sizeof r) != sizeof r) break;
        Contact& c = ct[nCt]; memset(&c, 0, sizeof c);
        c.id = r.id; strncpy(c.name, r.name, 15);
        loadWindow(c);
        nCt++;
    }
    f.close();
}
// Adds a friend (or updates the name of a known one). Returns its index or -1.
static int addContact(uint16_t id, const char* name) {
    if (id == 0 || id == BROADCAST_ID || id == myId) return -1;
    int i = ctByNode(id);
    if (i >= 0) {
        if (name[0] && strncmp(ct[i].name, name, 15) != 0) { strncpy(ct[i].name, name, 15); contactsSave(); chatRev++; }
        return i;
    }
    if (nCt >= MAX_CONTACTS) return -1;
    Contact& c = ct[nCt]; memset(&c, 0, sizeof c);
    strncpy(c.name, name[0] ? name : "Friend", 15);
    c.id = id;
    derivePairKey(cfg.groupKey, myId, id, c.key);
    loadWindow(c);
    nCt++;
    contactsSave(); chatRev++; evNewMsg = true;
    return nCt - 1;
}

// ---------------------------------------------------------------- message history (optional)
struct __attribute__((packed)) MsgRec {
    uint32_t id; uint16_t cid;                    // cid = friend's device ID (who it was from / to)
    uint8_t dir, status, len, kind;
    LocPayload loc; char text[MAX_TXT];
};
#define STORE_MAGIC 0x4C45

static void storeSave() {
    if (cfg.saveHistory) {                        // history is written only if the user enabled it
        File f = histFS().open("/msgs.bin", "w");
        if (f) {
            uint16_t hdr[2] = { STORE_MAGIC, (uint16_t)nMsgs };
            f.write((uint8_t*)hdr, 4);
            for (int i = 0; i < nMsgs; i++) {
                MsgRec r; memset(&r, 0, sizeof r);
                r.id = msgs[i].id; r.cid = ct[msgs[i].contact].id; r.dir = msgs[i].dir;
                r.status = msgs[i].status; r.len = msgs[i].len; r.kind = msgs[i].kind; r.loc = msgs[i].loc;
                memcpy(r.text, msgs[i].text, msgs[i].len);
                f.write((uint8_t*)&r, sizeof r);
            }
            f.close();
        }
    }
    for (int i = 0; i < nCt; i++) {               // security counters are always saved
        char k[8]; snprintf(k, sizeof k, "w%04X", ct[i].id);
        chatPrefs.putBytes(k, &ct[i].win, sizeof(Win));
    }
    storeDirty = false;
}
static void storeLoad() {
    if (!cfg.saveHistory) return;
    File f = histFS().open("/msgs.bin", "r");
    if (!f) return;
    uint16_t hdr[2];
    if (f.read((uint8_t*)hdr, 4) != 4 || hdr[0] != STORE_MAGIC) { f.close(); return; }
    int n = min((int)hdr[1], (int)MAX_MSGS);
    for (int i = 0; i < n; i++) {
        MsgRec r;
        if (f.read((uint8_t*)&r, sizeof r) != sizeof r) break;
        int c = ctByNode(r.cid);
        if (c < 0 || r.len > MAX_TXT || r.kind > MK_SOS) continue;
        Msg& m = msgs[nMsgs++]; memset(&m, 0, sizeof m);
        m.id = r.id; m.contact = c; m.dir = r.dir; m.status = r.status; m.len = r.len;
        m.kind = r.kind; m.loc = r.loc;
        memcpy(m.text, r.text, r.len); m.text[r.len] = 0;
        if (m.dir == 1 && m.status <= ST_NODE) m.status = ST_FAILED;   // unsent at shutdown: tap to retry
    }
    f.close();
}
static void historyClear() {
    nMsgs = 0;
    for (int i = 0; i < nCt; i++) { ct[i].unread = 0; lastLoc[i].have = false; }
    historyDeleteFiles();
    chatRev++;
}

// ---------------------------------------------------------------- init
static void chatInit() {
    chatPrefs.begin("chat", false);
    contactsLoad();
    rekeyContacts();
    storeLoad();
    recalcUnread();
    for (int i = 0; i < nMsgs; i++) {             // last known friend positions from history
        Msg& m = msgs[i];
        if (m.dir == 0 && m.kind >= MK_LOCREQ && (m.loc.flags & LF_VALID))
            lastLoc[m.contact] = { true, m.kind == MK_SOS, m.loc, 0 };
    }
}

// ---------------------------------------------------------------- sending
static int addMsg(const Msg& m) {
    if (nMsgs == MAX_MSGS) {                      // drop the oldest message
        memmove(&msgs[0], &msgs[1], sizeof(Msg) * (MAX_MSGS - 1));
        nMsgs--;
        recalcUnread();
    }
    msgs[nMsgs] = m;
    chatRev++; chatSaveSoon();
    return nMsgs++;
}
static int buildMsgFrame(const Msg& m, uint8_t* fr) {
    const uint8_t* key = ct[m.contact].key; uint16_t dst = ct[m.contact].id;
    if (m.kind == MK_TEXT) return buildFrame(T_MSG, dst, m.id, key, (const uint8_t*)m.text, m.len, fr, 0);
    return buildFrame(T_MSG, dst, m.id, key, (const uint8_t*)&m.loc, sizeof(LocPayload), fr, m.kind);
}
// Location retries always get a NEW id and a fresh position: the same nonce must never encrypt different data.
static void refreshLoc(Msg& m) {
    m.id = nextCtr();
    gpsNow(m.loc);
    if (m.kind == MK_SOS) m.loc.flags |= LF_SOS;
    makeLocText(m);
    chatRev++; chatSaveSoon();
}
static void queueMsgFrame(int i) {
    Msg& m = msgs[i];
    if (m.kind >= MK_LOC && m.tries > 0) refreshLoc(m);
    uint8_t fr[200];
    int n = buildMsgFrame(m, fr);
    if (n > 0) txEnqueue(fr, n, 0);
    m.tries++;
    m.nextTry = millis() + RETRY_BASE_MS * m.tries;
}
static int chatSend(int c, const char* txt) {
    if (c < 0 || c >= nCt) return -1;
    size_t L = strlen(txt);
    while (L && txt[L - 1] == ' ') L--;
    while (L && *txt == ' ') { txt++; L--; }
    if (L == 0 || L > MAX_TXT) return -1;
    Msg m; memset(&m, 0, sizeof m);
    m.id = nextCtr(); m.contact = c; m.dir = 1; m.status = ST_PENDING; m.len = L; m.kind = MK_TEXT;
    memcpy(m.text, txt, L); m.text[L] = 0; cleanText(m.text, L);
    int i = addMsg(m);
    queueMsgFrame(i);
    return i;
}
// MK_LOCREQ (ping, carries MY position) / MK_LOC (reply) / MK_SOS
static int chatSendLoc(int c, uint8_t kind) {
    if (c < 0 || c >= nCt) return -1;
    Msg m; memset(&m, 0, sizeof m);
    m.id = nextCtr(); m.contact = c; m.dir = 1; m.status = ST_PENDING; m.kind = kind;
    gpsNow(m.loc);
    if (kind == MK_SOS) m.loc.flags |= LF_SOS;
    makeLocText(m);
    int i = addMsg(m);
    queueMsgFrame(i);
    return i;
}
static void chatResend(int i) {
    Msg& m = msgs[i];
    m.status = ST_PENDING; m.tries = 0;
    if (m.kind >= MK_LOC) refreshLoc(m); else m.id = nextCtr();   // new id: the replay window is only 64 ids
    queueMsgFrame(i);
    chatRev++; chatSaveSoon();
}

// SOS: one bubble per friend, refreshed every round (history does not fill up).
static void sosRound() {
    for (int c = 0; c < nCt; c++) {
        int idx = -1;
        for (int i = 0; i < nMsgs; i++) if (msgs[i].dir == 1 && msgs[i].contact == c && msgs[i].kind == MK_SOS) idx = i;
        if (idx >= 0) {
            Msg& m = msgs[idx];
            m.status = ST_PENDING; m.tries = 0;
            refreshLoc(m);
            queueMsgFrame(idx);
        } else chatSendLoc(c, MK_SOS);
    }
}
static uint32_t sosPeriodMs() { return (uint32_t)SOS_MINUTES[cfg.sosIdx % N_SOS] * 60000UL; }
static void sosStart() { sosActive = true; sosRound(); sosNext = millis() + sosPeriodMs(); chatRev++; }
static void sosStop()  { sosActive = false; chatRev++; }

static void sendAck(int c, uint8_t type, uint32_t ackedId) {
    uint8_t fr[40];
    int n = buildFrame(type, ct[c].id, nextCtr(), ct[c].key, (uint8_t*)&ackedId, 4, fr);
    if (n <= 0) return;
    txEnqueue(fr, n, random(20, 150));
    if (type == T_ACK_READ) txEnqueue(fr, n, 25000);   // identical copy later: insurance against a lost "seen"
}
// Called by the UI when a message was actually shown on screen.
static void chatMarkRead(int i) {
    Msg& m = msgs[i];
    if (m.dir != 0 || m.status != IN_NEW) return;
    m.status = IN_READ;
    if (ct[m.contact].unread) ct[m.contact].unread--;
    sendAck(m.contact, T_ACK_READ, m.id);
    chatRev++; chatSaveSoon();
}
static void bumpStatus(Msg& m, uint8_t st) {
    if (m.status == ST_FAILED || m.status < st) {
        m.status = st;
        if (st >= ST_DELIV) m.nextTry = 0;
        chatRev++; chatSaveSoon();
    }
}

// ---------------------------------------------------------------- friend discovery (HELLO)
static void scheduleHello(uint32_t inMs) {
    uint32_t now = millis();
    if (!helloArmed || (int32_t)(now + inMs - helloAt) < 0) { helloAt = now + inMs; helloArmed = true; }
}
static void sendHello() {
    size_t L = strlen(cfg.name);
    if (L > NAME_MAX_LEN) L = NAME_MAX_LEN;
    helloArmed = false;
    if (!L || !cfg.configured) return;
    uint8_t fr[64];
    int n = buildFrame(T_HELLO, BROADCAST_ID, nextCtr(), netKey, (const uint8_t*)cfg.name, L, fr, 0);
    if (n > 0) txEnqueue(fr, n, random(0, 500));
    lastHelloSent = millis(); helloEver = true;
    // Look for friends often while the list is empty, rarely afterwards.
    helloAt = lastHelloSent + (nCt ? 1800000UL : 120000UL) + random(0, 60000);
    helloArmed = true;
}
static void handleHello(const Hdr& h, const uint8_t* raw, size_t n) {
    size_t pl = n - HDR_LEN - TAG_LEN;
    if (pl == 0 || pl > NAME_MAX_LEN || h.dst != BROADCAST_ID) return;
    uint8_t plain[NAME_MAX_LEN + 1];
    if (!gcmDec(netKey, h, raw + HDR_LEN, pl, raw + HDR_LEN + pl, plain)) return;   // wrong group: ignore
    char nm[NAME_MAX_LEN + 1]; memcpy(nm, plain, pl); nm[pl] = 0; cleanText(nm, pl);
    bool isNew = ctByNode(h.src) < 0;
    int c = addContact(h.src, nm);
    if (c < 0) return;
    ct[c].heardAt = millis(); ct[c].rssi = lastRssi;
    if (isNew) scheduleHello(random(1000, 5000));    // introduce myself to the newcomer quickly
}

// ---------------------------------------------------------------- receiving
static void onLocationReceived(int c, uint8_t kind, const LocPayload& lp) {
    uint32_t now = millis();
    if (lp.flags & LF_VALID) lastLoc[c] = { true, kind == MK_SOS, lp, now };
    evNewMsg = true;
    if (kind == MK_LOCREQ) {
        if (cfg.autoReply && (!replied[c] || timeReached(now, lastReplyAt[c] + LOC_REPLY_MIN_GAP_MS))) {
            replied[c] = true; lastReplyAt[c] = now;
            chatSendLoc(c, MK_LOC);                  // answer the ping with my position
        }
    } else {
        // A position came back -> my ping is fulfilled (green double tick on the ping bubble).
        for (int i = nMsgs - 1; i >= 0; i--)
            if (msgs[i].dir == 1 && msgs[i].contact == c && msgs[i].kind == MK_LOCREQ && msgs[i].status != ST_READ) {
                bumpStatus(msgs[i], ST_READ); break;
            }
        if (kind == MK_SOS) { sosFrom = c; evSOS = true; }
    }
}

static void chatOnFrame(const Hdr& h, const uint8_t* raw, size_t n) {
    if (!cfg.configured) return;
    if (h.type == T_HELLO) { handleHello(h, raw, n); return; }
    if (h.flags > MK_SOS) return;
    int c = ctByNode(h.src);
    if (c < 0) return;                               // unknown sender: wait for its HELLO
    int w = winCheck(ct[c].win, h.id);
    if (w == 2) return;                              // replayed / too old
    size_t pl = n - HDR_LEN - TAG_LEN;
    if (pl > MAX_TXT) return;
    uint8_t plain[MAX_TXT + 1];
    if (!gcmDec(ct[c].key, h, raw + HDR_LEN, pl, raw + HDR_LEN + pl, plain)) return;   // bad tag: drop
    if (w == 0) { winCommit(ct[c].win, h.id); chatSaveSoon(); }
    ct[c].heardAt = millis(); ct[c].rssi = lastRssi;

    if (h.type == T_MSG) {
        if (w == 1) {                                // duplicate (sender missed our ACK): ACK again
            for (int i = nMsgs - 1; i >= 0; i--)
                if (msgs[i].dir == 0 && msgs[i].contact == c && msgs[i].id == h.id) {
                    sendAck(c, T_ACK_DELIV, h.id);
                    if (msgs[i].status == IN_READ && msgs[i].kind != MK_LOCREQ) sendAck(c, T_ACK_READ, h.id);
                    break;
                }
            return;
        }
        Msg m; memset(&m, 0, sizeof m);
        m.id = h.id; m.contact = c; m.dir = 0; m.status = IN_NEW; m.kind = h.flags;
        if (m.kind == MK_TEXT) {
            m.len = pl; memcpy(m.text, plain, pl); m.text[pl] = 0; cleanText(m.text, pl);
        } else {
            if (pl != sizeof(LocPayload)) return;
            memcpy(&m.loc, plain, sizeof(LocPayload));
            makeLocText(m);
            if (m.kind == MK_LOCREQ) m.status = IN_READ;   // system note, nothing to "display"
        }
        addMsg(m);
        if (m.status == IN_NEW) ct[c].unread++;
        sendAck(c, T_ACK_DELIV, h.id);
        if (m.kind == MK_TEXT) evNewMsg = true;
        else onLocationReceived(c, m.kind, m.loc);
    } else if (h.type == T_ACK_DELIV || h.type == T_ACK_READ) {
        if (pl != 4 || w == 1) return;
        uint32_t aid; memcpy(&aid, plain, 4);
        for (int i = nMsgs - 1; i >= 0; i--)
            if (msgs[i].dir == 1 && msgs[i].contact == c && msgs[i].id == aid) {
                // A ping turns green only when a position actually arrives, not on "seen".
                if (!(msgs[i].kind == MK_LOCREQ && h.type == T_ACK_READ))
                    bumpStatus(msgs[i], h.type == T_ACK_READ ? ST_READ : ST_DELIV);
                break;
            }
    }
}

// Implicit ACK: I heard my own frame relayed by a node. The frame must be byte-identical
// (except the TTL) to the one I would build, so it cannot be spoofed.
static void chatOnEcho(const Hdr& h, const uint8_t* raw, size_t n) {
    if (h.type != T_MSG) return;
    for (int i = nMsgs - 1; i >= 0; i--) {
        Msg& m = msgs[i];
        if (m.dir == 1 && m.id == h.id) {
            if (m.status != ST_PENDING && m.status != ST_FAILED) return;
            uint8_t fr[200];
            int fn = buildMsgFrame(m, fr);
            if (fn == (int)n && memcmp(fr, raw, 2) == 0 && memcmp(fr + 3, raw + 3, n - 3) == 0)
                bumpStatus(m, ST_NODE);
            return;
        }
    }
}

// ---------------------------------------------------------------- housekeeping
static void chatLoop() {
    uint32_t now = millis();
    static uint32_t last = 0;
    if (now - last < 500) return;
    last = now;
    for (int i = 0; i < nMsgs; i++) {
        Msg& m = msgs[i];
        if (m.dir != 1 || m.nextTry == 0) continue;
        if (m.status > ST_NODE) { m.nextTry = 0; continue; }
        if (!timeReached(now, m.nextTry)) continue;
        if (m.tries >= MAX_TRIES) { m.status = ST_FAILED; m.nextTry = 0; chatRev++; chatSaveSoon(); }
        else queueMsgFrame(i);
    }
    if (cfg.configured && helloArmed && timeReached(now, helloAt) && (!helloEver || now - lastHelloSent > 20000)) sendHello();
    if (sosActive && timeReached(now, sosNext)) { sosRound(); sosNext = now + sosPeriodMs(); }
    // Debounced flash writes: wait 5 s after the last change, at most 60 s overall.
    if (storeDirty && (now - dirtyLast > 5000 || now - dirtyFirst > 60000)) storeSave();
}

// Wipes name, group code, friends and history, then restarts with a new device ID.
// The nonce counter is deliberately kept so nonces are never reused.
static void factoryReset() {
    Preferences p; p.begin("cfg", false); p.clear(); p.putUInt("salt", esp_random()); p.end();
    chatPrefs.clear();
    LittleFS.remove("/contacts.bin");
    historyDeleteFiles();
    delay(200);
    ESP.restart();
}
