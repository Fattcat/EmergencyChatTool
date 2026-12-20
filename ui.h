#pragma once
// UI entry point: top bar, bottom bar, touch handling, init and the UI loop.
#include "ui_menu.h"

static void onKeySend() { if (screen == SCR_EDIT) editDone(); else doSend(); }

// ---------------------------------------------------------------- top bar
static void drawTop() {
    tft.fillRect(0, 0, SCR_W, TOP_H, C_TOP);
    tft.setTextFont(2); tft.setTextDatum(ML_DATUM); tft.setTextColor(C_TXT, C_TOP);
    bool back = (screen == SCR_CHAT || screen == SCR_MAP || screen == SCR_MENU || screen == SCR_EDIT);
    if (back) {
        tft.drawLine(15, 5, 8, 11, C_TXT); tft.drawLine(8, 11, 15, 17, C_TXT);
        tft.drawLine(16, 5, 9, 11, C_TXT); tft.drawLine(9, 11, 16, 17, C_TXT);
    }
    const char* title = "LoRa Chat";
    if (screen == SCR_CHAT || screen == SCR_MAP) title = ct[curC].name;
    else if (screen == SCR_MENU) title = curMenu ? "Advanced settings" : "Settings";
    else if (screen == SCR_EDIT) title = editTitle;
    tft.drawString(title, back ? 28 : 8, TOP_H / 2);

    char b[32];
    if (screen == SCR_MAP) {
        uint16_t col = gpsStatus(b, sizeof b);
        tft.setTextColor(col, C_TOP); tft.setTextDatum(MR_DATUM); tft.drawString(b, SCR_W - 6, TOP_H / 2);
        return;
    }
    if (screen != SCR_LIST && screen != SCR_CHAT) return;
    if (rxCount) snprintf(b, sizeof b, "%s %ddBm", (txBusy || txPending()) ? "TX" : "RX", lastRssi);
    else snprintf(b, sizeof b, "%s --", (txBusy || txPending()) ? "TX" : "RX");
    tft.setTextColor(C_DIM, C_TOP); tft.setTextDatum(MR_DATUM);
    if (screen == SCR_LIST) {
        tft.drawString(b, SCR_W - 92, TOP_H / 2);
        int gx = SCR_W - 72;                                   // gear icon = settings
        tft.drawCircle(gx, 11, 6, C_TXT); tft.fillCircle(gx, 11, 2, C_TXT);
        tft.drawFastHLine(gx - 9, 11, 4, C_TXT); tft.drawFastHLine(gx + 6, 11, 4, C_TXT);
        tft.drawFastVLine(gx, 1, 4, C_TXT);      tft.drawFastVLine(gx, 18, 4, C_TXT);
        tft.fillRoundRect(SCR_W - 56, 2, 52, TOP_H - 4, 5, sosActive ? 0xFFFF : 0xA000);
        tft.setTextColor(sosActive ? 0xA000 : 0xFFFF, sosActive ? 0xFFFF : 0xA000); tft.setTextDatum(MC_DATUM);
        tft.drawString(sosActive ? "STOP" : "SOS", SCR_W - 30, TOP_H / 2);
    } else {
        tft.drawString(b, SCR_W - 38, TOP_H / 2);
        int cx = SCR_W - 18;                                   // pin icon = open the map
        tft.fillCircle(cx, 9, 6, C_RED); tft.fillTriangle(cx - 5, 11, cx + 5, 11, cx, 20, C_RED); tft.fillCircle(cx, 9, 2, C_TOP);
    }
}

// ---------------------------------------------------------------- bottom bar
static void drawBar() {
    int y = (screen == SCR_CHAT || screen == SCR_EDIT) ? TOP_H + viewH() : TOP_H + BODY_FULL;
    switch (screen) {
        case SCR_CHAT: drawInputBar(y, "Type a message...", "Send"); return;
        case SCR_EDIT: drawInputBar(y, editPlaceholder, "OK"); return;
        case SCR_MAP:  drawMapBar(y); return;
        case SCR_LIST:
        case SCR_MENU: {
            tft.fillRect(0, y, SCR_W, INP_H, C_TOP);
            char b[80];
            if (screen == SCR_LIST && sosActive) {
                snprintf(b, sizeof b, "SOS ACTIVE - sending position every %d min", SOS_MINUTES[cfg.sosIdx % N_SOS]);
                tft.setTextColor(C_RED, C_TOP);
            } else if (screen == SCR_LIST) {
                snprintf(b, sizeof b, "You: %s   ID %04X   %s", cfg.name, myId, REGIONS[cfg.region].name);
                tft.setTextColor(C_DIM, C_TOP);
            } else {
                snprintf(b, sizeof b, "Tap a row to change it");
                tft.setTextColor(C_DIM, C_TOP);
            }
            tft.setTextFont(1); tft.setTextDatum(ML_DATUM);
            tft.drawString(b, 6, y + INP_H / 2);
            return;
        }
        default: return;
    }
}

// ---------------------------------------------------------------- touch
static bool tDown = false, tMoved = false, swallow = false;
static int tx0, ty0, tx1, ty1, tLastY, tLastX, zone = Z_NONE;
static uint32_t tLastSeen = 0, tPoll = 0, tDownAt = 0;

static void onDown(int x, int y) {
    tLastY = y; tLastX = x; tMoved = false; zone = Z_NONE; pressedKey = -1;
    alarmStop();
    if (screen == SCR_DIALOG) { zone = Z_DLG; return; }
    if (y < TOP_H) {
        if (screen == SCR_LIST && x >= SCR_W - 58) zone = Z_SOS;
        else if (screen == SCR_LIST && x >= SCR_W - 86) zone = Z_GEAR;
        else zone = Z_TOP;
        return;
    }
    if (screen == SCR_LIST) { if (y < TOP_H + BODY_FULL) zone = Z_LIST; return; }
    if (screen == SCR_MENU) { if (y < TOP_H + BODY_FULL) zone = Z_MENU; return; }
    if (screen == SCR_MAP)  { zone = (y < TOP_H + BODY_FULL) ? Z_MAP : Z_BTN; return; }
    int V = viewH();                                  // chat and text-entry screens
    if (y < TOP_H + V) {
        if (screen == SCR_CHAT) {
            zone = (x >= SCR_W - 34 && maxScroll > 0) ? Z_SB : Z_MSG;
            if (zone == Z_SB) setScrollFromY(y);
        }
    }
    else if (y < TOP_H + V + INP_H) zone = Z_INP;
    else if (kbOpen) {
        zone = Z_KB;
        int k = keyAt(x, y);
        if (k >= 0) { pressKey(k); if (k < nKeys && screen != SCR_DIALOG) { pressedKey = k; drawKey(k, true); } }
    }
}
static void onMove(int x, int y) {
    if (abs(y - ty0) > 8 || abs(x - tx0) > 8) tMoved = true;
    int dy = y - tLastY, dx = x - tLastX;
    if (zone == Z_MSG && tMoved) { scroll += dy; tLastY = y; dirty |= D_BODY; }
    else if (zone == Z_SB) setScrollFromY(y);
    else if (zone == Z_LIST && tMoved) { listScroll -= dy; tLastY = y; dirty |= D_BODY; }
    else if (zone == Z_MENU && tMoved) { menuScroll -= dy; tLastY = y; dirty |= D_BODY; }
    else if (zone == Z_MAP && tMoved) { mapPan(dx, dy); tLastX = x; tLastY = y; dirty |= D_BODY; }
}
static void tapMsg(int x, int y) {
    int ys = y - TOP_H;
    if (pillY0 >= 0 && x >= pillX0 && x <= pillX1 && ys >= pillY0 && ys <= pillY1) { scroll = 0; dirty |= D_BODY; return; }
    for (int i = 0; i < nHits; i++)
        if (ys >= hits[i].y0 && ys < hits[i].y1) {
            Msg& m = msgs[hits[i].idx];
            if (m.dir == 1 && m.status == ST_FAILED) { chatResend(hits[i].idx); dirty |= D_BODY; }
            else if (m.kind >= MK_LOCREQ) openMap(curC);          // tap a location bubble = open the map
            return;
        }
}
static void onUp(int x, int y) {
    switch (zone) {
        case Z_TOP:
            if (tMoved) break;
            if (x < 52 && screen == SCR_MAP) leaveMap();
            else if (x < 52 && screen == SCR_CHAT) { screen = SCR_LIST; kbOpen = false; fullRedraw(); }
            else if (x < 52 && screen == SCR_EDIT) cancelEdit();
            else if (x < 52 && screen == SCR_MENU) {
                if (curMenu == 1) { curMenu = 0; menuScroll = 0; dirty |= D_BODY | D_TOP; }
                else { screen = SCR_LIST; fullRedraw(); }
            }
            else if (screen == SCR_CHAT && x >= SCR_W - 44) openMap(curC);
            break;
        case Z_GEAR: if (!tMoved) { curMenu = 0; menuScroll = 0; screen = SCR_MENU; fullRedraw(); } break;
        case Z_SOS:  if (!tMoved && sosActive) { sosStop(); dirty |= D_TOP | D_BAR; } break;   // starting needs a 1.5 s hold
        case Z_INP:  if (!tMoved) { if (x >= SCR_W - 60) onKeySend(); else if (screen == SCR_CHAT) toggleKb(); } break;
        case Z_KB:   if (pressedKey >= 0 && pressedKey < nKeys) drawKey(pressedKey, false); pressedKey = -1; break;
        case Z_MSG:  if (!tMoved) tapMsg(x, y); break;
        case Z_LIST:
            if (tMoved) break;
            if (nCt == 0) { int ys = y - TOP_H; if (x >= 60 && x <= 260 && ys >= 112 && ys <= 148) scheduleHello(100); }
            else { int r = (y - TOP_H + listScroll) / LIST_ROW_H; if (r >= 0 && r < nCt) openChat(r); }
            break;
        case Z_MENU:
            if (!tMoved) { int r = (y - TOP_H + menuScroll) / MENU_ROW_H; if (r >= 0 && r < nRows && rows[r].action) menuTap(rows[r].id); }
            break;
        case Z_BTN:  if (!tMoved) mapButton(x); break;
        case Z_MAP:  dirty |= D_BODY; break;
        case Z_DLG:  dialogTap(x, y); break;
    }
    zone = Z_NONE;
}
static void touchPoll(uint32_t now) {
    if (now - tPoll < 10) return;
    tPoll = now;
    uint16_t x, y;
    bool t = tft.getTouch(&x, &y, 500);
    if (t) {
        tLastSeen = now;
        if (!tDown) {
            tDown = true; tx0 = tx1 = x; ty0 = ty1 = y; tDownAt = now;
            if (displayOff || dimmed) { wake(); swallow = true; }     // the first touch only wakes the screen
            else { lastActivity = now; onDown(x, y); }
        } else {
            tx1 = x; ty1 = y;
            if (!swallow) {
                lastActivity = now; onMove(x, y);
                if (zone == Z_KB && pressedKey >= 0 && keys[pressedKey].kind == K_BKSP && inlen && timeReached(now, bkspNext)) {
                    inbuf[--inlen] = 0; bkspNext = now + 70; dirty |= D_BAR;          // hold Del to repeat
                }
                if (zone == Z_SOS && !sosActive && !tMoved && now - tDownAt >= 1500) { // SOS: hold 1.5 s
                    sosStart(); beep(400); zone = Z_NONE; dirty |= D_TOP | D_BAR | D_BODY;
                }
            }
        }
    } else if (tDown && now - tLastSeen > 60) {
        tDown = false;
        if (swallow) swallow = false; else onUp(tx1, ty1);
    }
}

// ---------------------------------------------------------------- init + loop
static void uiInit() {
    tft.init(); tft.setRotation(1); tft.fillScreen(C_BG);
#if BL_PIN >= 0
    ledcSetup(0, 5000, 8); ledcAttachPin(BL_PIN, 0); ledcWrite(0, brightLevel());
#endif
#if BUZZ_PIN >= 0
    ledcSetup(1, 2000, 8); ledcAttachPin(BUZZ_PIN, 1); ledcWriteTone(1, 0);
#endif
    initGlyphs();
    tft.setTextDatum(MC_DATUM); tft.setTextColor(C_TXT, C_BG);
    tft.setTextFont(4); tft.drawString("LoRa Chat", SCR_W / 2, 100);
    tft.setTextFont(2); tft.setTextColor(C_DIM, C_BG);
    tft.drawString("v" FW_VERSION, SCR_W / 2, 130);
    tft.drawString("Hold the screen now to recalibrate touch", SCR_W / 2, 205);
    bool force = false; uint32_t t0 = millis();
    while (millis() - t0 < 1500) { uint16_t x, y; if (tft.getTouch(&x, &y, 500)) force = true; delay(10); }
    calibrateTouchNow(force);
    memset(inbuf, 0, sizeof inbuf);
    lastActivity = millis();
    fullRedraw();
}
static void uiFatal(const char* msg) {
    tft.fillScreen(C_BG); tft.setTextFont(2); tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_RED, C_BG); tft.drawString(msg, SCR_W / 2, SCR_H / 2);
    while (true) delay(1000);
}
static void uiLoop() {
    uint32_t now = millis();
    touchPoll(now);

    static uint32_t seenRev = 0, lastBody = 0, blinkAt = 0, topAt = 0, mapAt = 0, listAt = 0; static int topSig = 0;
    if (chatRev != seenRev) { seenRev = chatRev; dirty |= D_BODY; if (screen == SCR_MAP) dirty |= D_BAR; }
    if (evNewMsg) { evNewMsg = false; if (cfg.configured) { wake(); beep(80); } }
    if (evSOS) {                                  // SOS received: wake, open the map on the sender, sound the alarm
        evSOS = false; wake();
        if (sosFrom >= 0 && sosFrom < nCt) {
            if (screen == SCR_MAP) setCpuFrequencyMhz(80);
            openMap(sosFrom); mapMode = MM_BOTH;
        }
        alarmUntil = now + 15000; alarmToggleAt = now;
    }
    if (now - topAt > 700) {
        topAt = now;
        int sig = lastRssi * 7 + (txBusy ? 1 : 0) + txPending() * 3 + (int)rxCount * 13 + (sosActive ? 5 : 0);
        if (screen == SCR_MAP) { char b[24]; sig += (int)gpsStatus(b, sizeof b) + (int)strlen(b) * 31; }
        if (sig != topSig) { topSig = sig; dirty |= D_TOP; if (screen == SCR_LIST) dirty |= D_BAR; }
    }
    if (screen == SCR_MAP && !tDown && now - mapAt > 5000) { mapAt = now; dirty |= D_BODY; }     // refresh own position
    if (screen == SCR_LIST && now - listAt > 10000) { listAt = now; dirty |= D_BODY; }          // refresh "last heard" ages
    if ((screen == SCR_CHAT || screen == SCR_EDIT) && kbOpen && now - blinkAt > 500) { blinkAt = now; blink = !blink; dirty |= D_BAR; }

    if (!displayOff) {
        if (dirty & D_TOP) { drawTop(); dirty &= ~D_TOP; }
        uint32_t gap = (screen == SCR_MAP) ? 400 : 20;          // decoding map tiles is expensive
        if ((dirty & D_BODY) && now - lastBody >= gap) {
            switch (screen) {
                case SCR_CHAT:   drawChat();     spr.pushSprite(0, TOP_H); break;
                case SCR_MAP:    drawMap();      spr.pushSprite(0, TOP_H); break;
                case SCR_LIST:   drawList();     spr.pushSprite(0, TOP_H); break;
                case SCR_MENU:   drawMenu();     spr.pushSprite(0, TOP_H); break;
                case SCR_EDIT:   drawEditBody(); spr.pushSprite(0, TOP_H); break;
                case SCR_DIALOG: drawDialog(); break;
            }
            dirty &= ~D_BODY; lastBody = millis();
        }
        if (dirty & D_BAR) { drawBar(); dirty &= ~D_BAR; }
        if ((dirty & D_KB) && kbOpen && (screen == SCR_CHAT || screen == SCR_EDIT)) { drawKeyboard(); dirty &= ~D_KB; }
        else if (dirty & D_KB) dirty &= ~D_KB;
    }

    // Power saving: dim after 20 s, backlight off after 90 s (any touch or new message wakes it).
    if (!displayOff && !dimmed && now - lastActivity > 20000) { dimmed = true; setBL(30); }
    if (!displayOff && now - lastActivity > 90000) { displayOff = true; setBL(0); }
#if BUZZ_PIN >= 0
    if (beepOff && timeReached(now, beepOff)) { tone1(0); beepOff = 0; }
#endif
    alarmTick(now);
}
