#pragma once
// Friends list and chat screen (bubbles, delivery ticks, scrolling).
#include "ui_keyboard.h"

// ---------------------------------------------------------------- friends list
static void drawList() {
    ensureSprite(BODY_FULL);
    spr.fillSprite(C_BG);
    if (nCt == 0) {
        spr.setTextFont(2); spr.setTextDatum(MC_DATUM); spr.setTextColor(C_TXT, C_BG);
        spr.drawString("Looking for friends...", SCR_W / 2, 36);
        spr.setTextColor(C_DIM, C_BG);
        spr.drawString("They appear automatically when they are", SCR_W / 2, 64);
        spr.drawString("in range and use the same group code.", SCR_W / 2, 82);
        spr.fillRoundRect(60, 112, 200, 36, 6, C_ACC);
        spr.setTextColor(C_TXT, C_ACC);
        spr.drawString("Search now", SCR_W / 2, 130);
        return;
    }
    int maxL = max(0, nCt * LIST_ROW_H - BODY_FULL);
    listScroll = constrain(listScroll, 0, maxL);
    for (int i = 0; i < nCt; i++) {
        int y = i * LIST_ROW_H - listScroll;
        if (y + LIST_ROW_H < 0 || y >= BODY_FULL) continue;
        spr.drawFastHLine(56, y + LIST_ROW_H - 1, SCR_W - 56, C_TOP);
        bool sos = lastLoc[i].have && lastLoc[i].sos;
        spr.fillCircle(26, y + 19, 15, sos ? C_RED : C_ACC);
        spr.setTextFont(2); spr.setTextDatum(MC_DATUM); spr.setTextColor(C_TXT, sos ? C_RED : C_ACC);
        char ini[2] = { (char)toupper(ct[i].name[0]), 0 };
        spr.drawString(ini, 26, y + 19);
        spr.setTextDatum(TL_DATUM); spr.setTextColor(C_TXT, C_BG);
        spr.drawString(ct[i].name, 52, y + 3);
        // presence: when this friend was last heard (and how strongly)
        if (ct[i].heardAt) {
            char age[12], b[28]; fmtAge((millis() - ct[i].heardAt) / 1000, age, sizeof age);
            snprintf(b, sizeof b, "%s ago %ddBm", age, ct[i].rssi);
            spr.setTextFont(1); spr.setTextDatum(TR_DATUM); spr.setTextColor(C_GREEN, C_BG);
            spr.drawString(b, SCR_W - (ct[i].unread ? 40 : 10), y + 5);
        }
        int last = -1;
        for (int k = nMsgs - 1; k >= 0; k--) if (msgs[k].contact == i) { last = k; break; }
        if (last >= 0) {
            char b[40]; snprintf(b, sizeof b, "%s%.34s", msgs[last].dir ? "> " : "", msgs[last].text);
            spr.setTextFont(1); spr.setTextDatum(TL_DATUM); spr.setTextColor(C_DIM, C_BG);
            spr.drawString(b, 52, y + 24);
        }
        if (ct[i].unread) {
            spr.fillCircle(SCR_W - 20, y + 19, 10, C_GREEN);
            char b[6]; snprintf(b, sizeof b, "%u", ct[i].unread > 99 ? 99 : ct[i].unread);
            spr.setTextFont(1); spr.setTextDatum(MC_DATUM); spr.setTextColor(0x0000, C_GREEN);
            spr.drawString(b, SCR_W - 20, y + 19);
        }
    }
}

// ---------------------------------------------------------------- chat bubbles
struct Hit { int16_t y0, y1, idx; };
static Hit hits[12]; static int nHits = 0;
static int pillX0 = 0, pillX1 = 0, pillY0 = -1, pillY1 = -1;
static int cidx[MAX_MSGS]; static int cn = 0;

static void ensureLines(Msg& m) {
    if (m.lines) return;
    uint16_t st[12]; uint8_t ln[12];
    m.lines = wrapText(m.text, m.len, TXT_MAXW, st, ln, 12);
    if (!m.lines) m.lines = 1;
}
static inline int msgH(const Msg& m) { return m.lines * LINE_H + 6 + (m.dir ? FOOT_H : 0); }

static void drawTick(int x, int y, uint16_t c) {
    spr.drawLine(x, y + 4, x + 3, y + 7, c);     spr.drawLine(x + 3, y + 7, x + 9, y, c);
    spr.drawLine(x, y + 3, x + 3, y + 6, c);     spr.drawLine(x + 3, y + 6, x + 9, y - 1, c);
}
static int statusW(uint8_t st) { return (st == ST_DELIV || st == ST_READ) ? 15 : 11; }
static void drawStatus(int x, int y, uint8_t st) {
    switch (st) {
        case ST_PENDING:                                                              // clock
            spr.drawCircle(x + 5, y + 4, 4, C_TICK);
            spr.drawLine(x + 5, y + 4, x + 5, y + 2, C_TICK); spr.drawLine(x + 5, y + 4, x + 7, y + 4, C_TICK);
            break;
        case ST_NODE:  drawTick(x, y, C_TICK); break;                                 // 1 tick
        case ST_DELIV: drawTick(x, y, C_TICK); drawTick(x + 5, y, C_TICK); break;     // 2 grey
        case ST_READ:  drawTick(x, y, C_GREEN); drawTick(x + 5, y, C_GREEN); break;   // 2 green
        default:                                                                      // failed
            spr.fillCircle(x + 5, y + 4, 5, C_RED);
            spr.drawFastVLine(x + 5, y + 1, 4, C_TXT); spr.drawPixel(x + 5, y + 7, C_TXT);
    }
}
static void drawBubble(Msg& m, int top, int h) {
    uint16_t st[12]; uint8_t ln[12];
    int nl = wrapText(m.text, m.len, TXT_MAXW, st, ln, 12);
    int tw = 0;
    for (int l = 0; l < nl; l++) tw = max(tw, textW(m.text + st[l], ln[l]));
    int bw = tw + 14; if (m.dir && bw < 56) bw = 56;
    int bx = m.dir ? (CW - 4 - bw) : 6;
    uint16_t col = (m.kind == MK_SOS) ? C_SOSBG : (m.dir ? C_OUT : C_IN);
    spr.fillRoundRect(bx, top, bw, h, 7, col);
    spr.setTextFont(2); spr.setTextDatum(TL_DATUM); spr.setTextColor(C_TXT, col);
    for (int l = 0; l < nl; l++) {
        char b[130]; memcpy(b, m.text + st[l], ln[l]); b[ln[l]] = 0;
        spr.drawString(b, bx + 7, top + 3 + l * LINE_H);
    }
    if (m.dir) drawStatus(bx + bw - 6 - statusW(m.status), top + 3 + nl * LINE_H + 1, m.status);
}

static void drawChat() {
    int V = viewH(); ensureSprite(V);
    cn = 0;
    for (int i = 0; i < nMsgs; i++) if (msgs[i].contact == curC) cidx[cn++] = i;
    int H = GAP;
    for (int k = 0; k < cn; k++) { Msg& m = msgs[cidx[k]]; ensureLines(m); H += msgH(m) + GAP; }
    contentH = H; maxScroll = H > V ? H - V : 0;
    scroll = constrain(scroll, 0, maxScroll);

    spr.fillSprite(C_BG);
    nHits = 0; pillY0 = -1;
    int yb = V + scroll - GAP;                     // walk from the newest message upwards
    int toRead[8]; int nRead = 0;
    for (int k = cn - 1; k >= 0 && yb > 0; k--) {
        int mi = cidx[k]; Msg& m = msgs[mi];
        int h = msgH(m), top = yb - h;
        if (top < V) {
            drawBubble(m, top, h);
            if (nHits < 12) hits[nHits++] = { (int16_t)top, (int16_t)(top + h), (int16_t)mi };
            if (m.dir == 0 && m.status == IN_NEW && !displayOff && nRead < 8) toRead[nRead++] = mi;
        }
        yb = top - GAP;
    }
    if (maxScroll > 0) {                           // scrollbar
        int th = max(16, (int)((long)V * V / H));
        int ty = (int)((long)(maxScroll - scroll) * (V - th) / maxScroll);
        spr.fillRoundRect(CW + 2, 0, 5, V, 2, C_TOP);
        spr.fillRoundRect(CW + 2, ty, 5, th, 2, C_DIM);
    }
    if (scroll > 0 && ct[curC].unread > 0) {       // "new messages" pill
        char b[24]; snprintf(b, sizeof b, "v New (%u)", ct[curC].unread);
        spr.setTextFont(2);
        int w = textW(b, strlen(b)) + 20;
        pillX0 = (CW - w) / 2; pillX1 = pillX0 + w; pillY0 = V - 26; pillY1 = V - 4;
        spr.fillRoundRect(pillX0, pillY0, w, 22, 11, C_GREEN);
        spr.setTextColor(0x0000, C_GREEN); spr.setTextDatum(MC_DATUM);
        spr.drawString(b, CW / 2, pillY0 + 11);
    }
    for (int i = 0; i < nRead; i++) chatMarkRead(toRead[i]);   // shown on screen -> "seen" (green ticks for the sender)
}

// ---------------------------------------------------------------- actions
static void openChat(int c) {
    curC = c; scroll = 0; kbOpen = false; inlen = 0; inbuf[0] = 0; inMax = MAX_TXT;
    screen = SCR_CHAT; fullRedraw();
}
static void toggleKb() { kbOpen = !kbOpen; if (kbOpen) buildKeys(); fullRedraw(); }
static void doSend() {
    if (!inlen) return;
    chatSend(curC, inbuf);
    inlen = 0; inbuf[0] = 0; scroll = 0;
    dirty |= D_BODY | D_BAR;
}
static void setScrollFromY(int y) {                // dragging the scrollbar
    int V = viewH();
    int th = max(16, (int)((long)V * V / max(contentH, 1)));
    int rel = y - TOP_H - th / 2;
    float f = constrain((float)rel / (float)max(V - th, 1), 0.f, 1.f);
    scroll = (int)((1.f - f) * maxScroll);
    dirty |= D_BODY;
}
