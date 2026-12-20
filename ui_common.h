#pragma once
// Shared UI constants, state and helpers (ILI9341 320x240 landscape + XPT2046 touch).
#include <TFT_eSPI.h>
#include "chat.h"

#define SCR_W 320
#define SCR_H 240
#define TOP_H 22
#define INP_H 26
#define KB_ROW_H 28
#define KB_H (KB_ROW_H * 4)
#define LIST_ROW_H 38
#define MENU_ROW_H 36
#define BODY_FULL (SCR_H - TOP_H - INP_H)     // 192
#define LINE_H 16
#define FOOT_H 11
#define GAP 6
#define CW 312                                 // content width (scrollbar on the right)
#define TXT_MAXW 214

// RGB565 colours (WhatsApp-like dark theme)
#define C_BG    0x08A3
#define C_TOP   0x2166
#define C_IN    0x2166
#define C_OUT   0x02E9
#define C_SOSBG 0x8800
#define C_TXT   0xFFFF
#define C_DIM   0x84B4
#define C_TICK  0x84B4
#define C_GREEN 0x3EF0
#define C_RED   0xE727
#define C_YEL   0xFE60
#define C_BLUE  0x3C1E
#define C_ACC   0x02E9
#define C_KEY   0x2965
#define C_KEY2  0x18E3
#define C_FIELD 0x1082

static TFT_eSPI tft;
static TFT_eSprite spr(&tft);
#include "map.h"

enum Screen { SCR_LIST, SCR_CHAT, SCR_MAP, SCR_MENU, SCR_EDIT, SCR_DIALOG };
enum { D_TOP = 1, D_BODY = 2, D_BAR = 4, D_KB = 8, D_ALL = 15 };
enum { Z_NONE, Z_TOP, Z_MSG, Z_SB, Z_INP, Z_KB, Z_LIST, Z_SOS, Z_GEAR, Z_MAP, Z_BTN, Z_MENU, Z_DLG };
enum { MM_TARGET, MM_ME, MM_BOTH, MM_FREE };

static Screen screen = SCR_LIST;
static int curC = 0, scroll = 0, listScroll = 0, contentH = 0, maxScroll = 0;
static bool kbOpen = false, kbShift = false, kbNum = false, blink = false;
static char inbuf[MAX_TXT + 1]; static int inlen = 0, inMax = MAX_TXT;
static uint8_t dirty = D_ALL;
static uint32_t lastActivity = 0;
static bool dimmed = false, displayOff = false;
static uint32_t beepOff = 0;
static int mapMode = MM_TARGET, mapZ = 16;
static double freeLat = 0, freeLon = 0, lastClat = 0, lastClon = 0;
static uint32_t lastPing = 0, alarmUntil = 0, alarmToggleAt = 0; static bool alarmTone = false;
static int curMenu = 0, menuScroll = 0;             // 0 = Settings, 1 = Advanced
static int dlgId = 0; static bool wizard = false;

static int viewH() {
    if (screen == SCR_CHAT) return kbOpen ? (SCR_H - TOP_H - INP_H - KB_H) : BODY_FULL;
    if (screen == SCR_EDIT) return SCR_H - TOP_H - INP_H - KB_H;
    return BODY_FULL;
}

// ---------------------------------------------------------------- text metrics
static uint8_t gw[128];
static void initGlyphs() {
    tft.setTextFont(2);
    for (int c = 32; c < 127; c++) { char b[2] = { (char)c, 0 }; gw[c] = tft.textWidth(b, 2); }
    for (int c = 0; c < 32; c++) gw[c] = gw['?'];
    gw[127] = gw['?'];
}
static inline int glyphW(uint8_t c) { return gw[c < 128 ? c : '?']; }
static int textW(const char* s, int n) { int w = 0; for (int i = 0; i < n; i++) w += glyphW((uint8_t)s[i]); return w; }

// Greedy word wrap. Fills start offsets / lengths; returns the number of lines.
static int wrapText(const char* s, int len, int maxW, uint16_t* st, uint8_t* ln, int maxLines) {
    int n = 0, i = 0;
    while (i < len && n < maxLines) {
        int w = 0, j = i, lastSp = -1;
        while (j < len) {
            int cw = glyphW((uint8_t)s[j]);
            if (w + cw > maxW) break;
            w += cw; if (s[j] == ' ') lastSp = j; j++;
        }
        int end;
        if (j >= len) end = len;
        else if (lastSp > i) end = lastSp + 1;
        else end = (j > i) ? j : i + 1;
        st[n] = i; ln[n] = end - i; n++; i = end;
    }
    return n;
}

// ---------------------------------------------------------------- sprite, backlight, sound
static int sprH = 0;
static void ensureSprite(int h) {
    if (sprH == h) return;
    if (sprH) spr.deleteSprite();
    spr.setColorDepth(16);
    if (!spr.createSprite(SCR_W, h)) { spr.setColorDepth(8); spr.createSprite(SCR_W, h); }   // low-RAM fallback
    spr.setSwapBytes(true);
    sprH = h;
}
static uint8_t brightLevel() { static const uint8_t L[3] = { 70, 150, 255 }; return L[cfg.brightness % 3]; }
#if BL_PIN >= 0
static void setBL(uint8_t d) { ledcWrite(0, d); }
#else
static void setBL(uint8_t) {}
#endif
static void tone1(int f) {
#if BUZZ_PIN >= 0
    ledcWriteTone(1, f);
#endif
}
static void beep(int ms) { if (!cfg.sound) return; tone1(2200); beepOff = millis() + ms; }
static void alarmStop() { if (alarmUntil) { alarmUntil = 0; tone1(0); } }
static void alarmTick(uint32_t now) {            // SOS alarm: two-tone warble, always audible
    if (!alarmUntil) return;
    if (timeReached(now, alarmUntil)) { alarmStop(); return; }
    if (timeReached(now, alarmToggleAt)) { alarmToggleAt = now + 350; alarmTone = !alarmTone; tone1(alarmTone ? 2800 : 0); }
}
static void wake() {
    lastActivity = millis();
    if (dimmed || displayOff) { dimmed = displayOff = false; setBL(brightLevel()); dirty = D_ALL; }
}
static void fullRedraw() { tft.fillScreen(C_BG); ensureSprite(viewH()); dirty = D_ALL; }

// ---------------------------------------------------------------- small widgets / formatting
static void btn(int x, int y, int w, int h, const char* t, uint16_t bg) {
    tft.fillRoundRect(x, y, w, h, 5, bg);
    tft.setTextFont(2); tft.setTextDatum(MC_DATUM); tft.setTextColor(C_TXT, bg);
    tft.drawString(t, x + w / 2, y + h / 2);
}
static void showBusy(const char* msg) {
    tft.fillRect(0, TOP_H, SCR_W, SCR_H - TOP_H, C_BG);
    tft.setTextFont(2); tft.setTextDatum(MC_DATUM); tft.setTextColor(C_TXT, C_BG);
    tft.drawString(msg, SCR_W / 2, SCR_H / 2);
}
static void fmtDist(double m, char* b, size_t n) {
    if (m < 1000) snprintf(b, n, "%d m", (int)(m + 0.5)); else snprintf(b, n, "%.2f km", m / 1000.0);
}
static void fmtAge(uint32_t s, char* b, size_t n) {
    if (s < 60) snprintf(b, n, "%us", (unsigned)s);
    else if (s < 3600) snprintf(b, n, "%umin", (unsigned)(s / 60));
    else snprintf(b, n, "%uh", (unsigned)(s / 3600));
}
// Own GPS state for the status line. Returns a colour: green good, yellow so-so, red no fix.
static uint16_t gpsStatus(char* b, size_t n) {
    LocPayload p; bool have = gpsNow(p);
    if (have && !(p.flags & LF_STALE)) {
        snprintf(b, n, "GPS %usat H%.1f", p.sats, p.hdop10 / 10.0);
        return p.hdop10 <= 20 ? C_GREEN : (p.hdop10 <= 50 ? C_YEL : C_RED);
    }
    snprintf(b, n, "GPS searching %usat", p.sats);
    return C_RED;
}
// Touch calibration (stored in NVS). `force` re-runs it.
static void calibrateTouchNow(bool force) {
    Preferences p; p.begin("ui", false);
    uint16_t cal[5]; bool have = p.getBytesLength("tcal") == 10 && p.getBytes("tcal", cal, 10) == 10;
    if (!have || force) {
        tft.fillScreen(C_BG); tft.setTextFont(2); tft.setTextDatum(MC_DATUM); tft.setTextColor(C_TXT, C_BG);
        tft.drawString("Touch the markers in the corners", SCR_W / 2, SCR_H / 2);
        delay(1200);
        tft.calibrateTouch(cal, TFT_MAGENTA, C_BG, 15);
        p.putBytes("tcal", cal, 10);
    }
    tft.setTouch(cal); p.end();
}
