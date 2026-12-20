#pragma once
// On-screen QWERTY keyboard (letters / numbers+symbols, Shift) and the text input bar.
// Used by the chat screen and by the text-entry screen (name, group code).
#include "ui_common.h"

enum { K_CHAR, K_SHIFT, K_BKSP, K_MODE, K_SEND };
struct Key { int16_t x, y, w, h; uint8_t kind; char ch; char label[6]; };
static Key keys[44]; static int nKeys = 0, pressedKey = -1;
static uint32_t bkspNext = 0;

static void onKeySend();   // defined in ui.h: sends the chat message or confirms the entry

static void addKey(int x, int y, int w, uint8_t kind, char ch, const char* label) {
    Key& k = keys[nKeys++];
    k.x = x; k.y = y; k.w = w; k.h = KB_ROW_H; k.kind = kind; k.ch = ch;
    strncpy(k.label, label, 5); k.label[5] = 0;
}
static void buildKeys() {
    nKeys = 0;
    int y0 = SCR_H - KB_H;
    const char* r1 = kbNum ? "1234567890" : "qwertyuiop";
    const char* r2 = kbNum ? "@#$%&-+()/" : "asdfghjkl";
    const char* r3 = kbNum ? "*\"':;!?"   : "zxcvbnm";
    auto up = [&](char c) { return (!kbNum && kbShift) ? (char)toupper(c) : c; };
    for (int i = 0; r1[i]; i++) addKey(i * 32, y0, 32, K_CHAR, up(r1[i]), "");
    int n2 = strlen(r2), x2 = (SCR_W - n2 * 32) / 2;
    for (int i = 0; i < n2; i++) addKey(x2 + i * 32, y0 + KB_ROW_H, 32, K_CHAR, up(r2[i]), "");
    if (!kbNum) addKey(0, y0 + 2 * KB_ROW_H, 40, K_SHIFT, 0, "Shft");
    else        addKey(0, y0 + 2 * KB_ROW_H, 40, K_CHAR, '=', "");
    for (int i = 0; i < 7; i++) addKey(40 + i * 32, y0 + 2 * KB_ROW_H, 32, K_CHAR, up(r3[i]), "");
    addKey(264, y0 + 2 * KB_ROW_H, 56, K_BKSP, 0, "Del");
    int y4 = y0 + 3 * KB_ROW_H;
    addKey(0, y4, 48, K_MODE, 0, kbNum ? "abc" : "123");
    addKey(48, y4, 32, K_CHAR, ',', "");
    addKey(80, y4, 144, K_CHAR, ' ', "");
    addKey(224, y4, 32, K_CHAR, '.', "");
    addKey(256, y4, 64, K_SEND, 0, screen == SCR_EDIT ? "OK" : "Send");
    pressedKey = -1;
}
static void drawKey(int i, bool pr) {
    Key& k = keys[i];
    uint16_t bg = pr ? C_ACC : (k.kind == K_CHAR ? C_KEY : C_KEY2);
    if (k.kind == K_SHIFT && kbShift) bg = C_ACC;
    if (k.kind == K_SEND && !pr) bg = C_ACC;
    tft.fillRoundRect(k.x + 2, k.y + 2, k.w - 4, k.h - 4, 5, bg);
    tft.setTextFont(2); tft.setTextDatum(MC_DATUM); tft.setTextColor(C_TXT, bg);
    char b[2]; const char* t = k.label;
    if (k.kind == K_CHAR && k.ch != ' ') { b[0] = k.ch; b[1] = 0; t = b; }
    if (t && t[0]) tft.drawString(t, k.x + k.w / 2, k.y + k.h / 2);
}
static void drawKeyboard() { for (int i = 0; i < nKeys; i++) drawKey(i, false); }
static int keyAt(int x, int y) {
    for (int i = 0; i < nKeys; i++)
        if (x >= keys[i].x && x < keys[i].x + keys[i].w && y >= keys[i].y && y < keys[i].y + keys[i].h) return i;
    return -1;
}
static void pressKey(int i) {
    Key& k = keys[i];
    switch (k.kind) {
        case K_CHAR:
            if (inlen < inMax) { inbuf[inlen++] = k.ch; inbuf[inlen] = 0; }
            if (kbShift && !kbNum && k.ch != ' ') { kbShift = false; buildKeys(); dirty |= D_KB; }   // one-shot Shift
            break;
        case K_SHIFT: kbShift = !kbShift; buildKeys(); dirty |= D_KB; break;
        case K_MODE:  kbNum = !kbNum; kbShift = false; buildKeys(); dirty |= D_KB; break;
        case K_BKSP:  if (inlen) inbuf[--inlen] = 0; bkspNext = millis() + 450; break;
        case K_SEND:  onKeySend(); break;
    }
    dirty |= D_BAR;
}

// Text field + confirm button at vertical position y.
static void drawInputBar(int y, const char* placeholder, const char* okLabel) {
    tft.fillRect(0, y, SCR_W, INP_H, C_TOP);
    tft.fillRoundRect(4, y + 3, SCR_W - 68, INP_H - 6, 5, C_FIELD);
    int avail = SCR_W - 68 - 12 - 34, start = 0;
    while (start < inlen && textW(inbuf + start, inlen - start) > avail) start++;   // show the tail
    tft.setTextFont(2); tft.setTextDatum(ML_DATUM);
    if (inlen == 0) { tft.setTextColor(C_DIM, C_FIELD); tft.drawString(placeholder, 10, y + INP_H / 2); }
    else { tft.setTextColor(C_TXT, C_FIELD); tft.drawString(inbuf + start, 10, y + INP_H / 2); }
    if (kbOpen && blink) {
        int cx = 10 + textW(inbuf + start, inlen - start) + 1;
        tft.drawFastVLine(cx, y + 6, INP_H - 12, C_TXT);
    }
    char cnt[10]; snprintf(cnt, sizeof cnt, "%d", inMax - inlen);
    tft.setTextFont(1); tft.setTextDatum(MR_DATUM);
    tft.setTextColor(inlen > inMax - 5 ? C_RED : C_DIM, C_FIELD);
    tft.drawString(cnt, SCR_W - 68, y + INP_H / 2);
    uint16_t bc = inlen ? C_ACC : C_KEY2;
    tft.fillRoundRect(SCR_W - 60, y + 3, 56, INP_H - 6, 5, bc);
    tft.setTextFont(2); tft.setTextDatum(MC_DATUM); tft.setTextColor(C_TXT, bc);
    tft.drawString(okLabel, SCR_W - 32, y + INP_H / 2);
}
