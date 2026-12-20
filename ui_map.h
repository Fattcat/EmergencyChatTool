#pragma once
// Map screen: friend (red) and me (blue) on the offline map, distance, bearing, altitude, accuracy.
#include "ui_chat.h"

static void drawMap() {
    ensureSprite(BODY_FULL);
    const int W = SCR_W, H = BODY_FULL, PH = 34;
    LastLoc& L = lastLoc[curC];
    LocPayload me; bool haveMe = gpsNow(me) && (me.flags & LF_VALID);
    double tlat = 0, tlon = 0, mlat = 0, mlon = 0;
    bool haveT = L.have;
    if (haveT) { tlat = L.p.lat7 / 1e7; tlon = L.p.lon7 / 1e7; }
    if (haveMe) { mlat = me.lat7 / 1e7; mlon = me.lon7 / 1e7; }

    double clat = 0, clon = 0; bool ok = true;
    if (mapMode == MM_FREE) { clat = freeLat; clon = freeLon; }
    else if (mapMode == MM_BOTH && haveT && haveMe) {            // fit both points on screen
        clat = (tlat + mlat) / 2; clon = (tlon + mlon) / 2;
        for (int z = MAP_ZMAX; z >= MAP_ZMIN; z--) {
            mapZ = z;
            double dx = fabs(lon2px(tlon, z) - lon2px(mlon, z)), dy = fabs(lat2py(tlat, z) - lat2py(mlat, z));
            if (dx < W - 70 && dy < H - PH - 40) break;
        }
    }
    else if (mapMode == MM_ME && haveMe) { clat = mlat; clon = mlon; }
    else if (haveT) { clat = tlat; clon = tlon; }
    else if (haveMe) { clat = mlat; clon = mlon; }
    else ok = false;

    if (!ok) {
        spr.fillSprite(C_BG);
        spr.setTextFont(2); spr.setTextDatum(MC_DATUM); spr.setTextColor(C_DIM, C_BG);
        spr.drawString("No position yet", W / 2, 60);
        spr.drawString("Press PING or wait for a GPS fix", W / 2, 84);
        return;
    }
    lastClat = clat; lastClon = clon;
    bool tiles = mapDrawTiles(clat, clon, mapZ);
    if (!tiles) {
        spr.setTextFont(1); spr.setTextDatum(TL_DATUM); spr.setTextColor(C_DIM);
        spr.drawString(sdOk ? "Map: no tiles for this area" : "Map: SD card not found", 6, 6);
    }

    double dist = 0, brg = 0;
    if (haveT && haveMe) {
        dist = TinyGPSPlus::distanceBetween(mlat, mlon, tlat, tlon);   // straight-line (great-circle) distance
        brg  = TinyGPSPlus::courseTo(mlat, mlon, tlat, tlon);
    }
    int mx = 0, my = 0, tx = 0, ty = 0;
    if (haveMe) mapPt(mlat, mlon, mx, my);
    if (haveT) mapPt(tlat, tlon, tx, ty);
    int errM = max(3, (int)(L.p.hdop10 * 0.3 + 0.5));                  // rough error estimate: ~3 x HDOP

    if (haveT && haveMe) dashedLine(mx, my, tx, ty, 0xFFFF);
    if (haveMe) {
        int r = (int)(max(3, (int)(me.hdop10 * 0.3 + 0.5)) / mPerPx(mlat, mv.z));
        if (r >= 4) spr.drawCircle(mx, my, min(r, 150), C_BLUE);
        spr.fillCircle(mx, my, 7, 0xFFFF); spr.fillCircle(mx, my, 5, C_BLUE);
    }
    if (haveT) {
        int r = (int)(errM / mPerPx(tlat, mv.z));
        if (r >= 4) spr.drawCircle(tx, ty, min(r, 150), C_RED);
        spr.fillCircle(tx, ty, 8, 0xFFFF); spr.fillCircle(tx, ty, 6, C_RED);
        spr.setTextFont(2); spr.setTextDatum(TL_DATUM); spr.setTextColor(0xFFFF);
        spr.drawString(ct[curC].name, tx + 10, ty - 8);
    }
    mapScaleBar(clat, 8, H - PH - 8);

    // info panel
    spr.fillRect(0, H - PH, W, PH, C_TOP);
    char l1[64], l2[90];
    const char* nm = ct[curC].name;
    if (haveT && haveMe) {
        char d[16]; fmtDist(dist, d, sizeof d);
        snprintf(l1, sizeof l1, "%s%s  %s  %s %d", L.sos ? "SOS " : "", nm, d, TinyGPSPlus::cardinal(brg), (int)(brg + 0.5));
    }
    else if (haveT) snprintf(l1, sizeof l1, "%s (no GPS fix on this device)", nm);
    else snprintf(l1, sizeof l1, "%s: no position - press PING", nm);
    spr.setTextFont(2); spr.setTextDatum(TL_DATUM); spr.setTextColor(L.sos ? C_RED : C_TXT, C_TOP);
    spr.drawString(l1, 6, H - PH + 1);
    if (haveT) {
        char age[12], alt[28];
        if (L.rxAt) fmtAge((millis() - L.rxAt) / 1000 + L.p.ageS, age, sizeof age); else strcpy(age, "?");
        if (L.p.flags & LF_ALT) {
            if (haveMe && (me.flags & LF_ALT)) snprintf(alt, sizeof alt, "alt %dm (dv %+dm)", (int)L.p.alt, (int)L.p.alt - (int)me.alt);
            else snprintf(alt, sizeof alt, "alt %dm", (int)L.p.alt);
        } else strcpy(alt, "alt --");
        snprintf(l2, sizeof l2, "%s ~+-%dm %usat H%.1f age %s%s", alt, errM, L.p.sats, L.p.hdop10 / 10.0, age,
                 (L.p.flags & LF_STALE) ? " OLD" : "");
        spr.setTextFont(1); spr.setTextColor(C_DIM, C_TOP);
        spr.drawString(l2, 6, H - 14);
    }
}

static void mapPan(int dx, int dy) {
    if (mapMode != MM_FREE) { freeLat = lastClat; freeLon = lastClon; mapMode = MM_FREE; }
    double cx = lon2px(freeLon, mapZ) - dx, cy = lat2py(freeLat, mapZ) - dy;
    freeLon = px2lon(cx, mapZ); freeLat = constrain(py2lat(cy, mapZ), -84.0, 84.0);
}

// PING button label follows the state of the latest ping to this friend.
static const char* pingLabel() {
    for (int i = nMsgs - 1; i >= 0; i--) {
        if (msgs[i].contact != curC) continue;
        if (msgs[i].dir == 1 && msgs[i].kind == MK_LOCREQ) {
            switch (msgs[i].status) {
                case ST_PENDING: return "Sending";
                case ST_NODE:    return "At node";
                case ST_DELIV:   return "Delivered";
                case ST_FAILED:  return "Retry";
            }
        }
        break;
    }
    return "PING";
}
static void drawMapBar(int y) {
    tft.fillRect(0, y, SCR_W, INP_H, C_TOP);
    const char* ml = mapMode == MM_TARGET ? "Friend" : mapMode == MM_ME ? "Me" : mapMode == MM_BOTH ? "Both" : "Free";
    const char* pl = pingLabel();
    btn(4, y + 2, 88, INP_H - 4, pl, strcmp(pl, "PING") == 0 ? C_ACC : C_KEY2);
    btn(96, y + 2, 110, INP_H - 4, ml, C_KEY2);
    btn(210, y + 2, 48, INP_H - 4, "-", C_KEY);
    btn(262, y + 2, 54, INP_H - 4, "+", C_KEY);
}
static void mapButton(int x) {
    if (x < 94) { if (millis() - lastPing > 3000) { lastPing = millis(); chatSendLoc(curC, MK_LOCREQ); } }
    else if (x < 208) mapMode = (mapMode == MM_TARGET) ? MM_ME : (mapMode == MM_ME) ? MM_BOTH : MM_TARGET;
    else if (x < 262) { mapZ = max(MAP_ZMIN, mapZ - 1); if (mapMode == MM_BOTH) mapMode = MM_TARGET; }
    else { mapZ = min(MAP_ZMAX, mapZ + 1); if (mapMode == MM_BOTH) mapMode = MM_TARGET; }
    dirty |= D_BODY | D_BAR;
}
static void openMap(int c) {
    curC = c; kbOpen = false; screen = SCR_MAP;
    mapMode = lastLoc[c].have ? MM_TARGET : MM_ME;
    setCpuFrequencyMhz(240);                 // faster JPEG decoding; back to 80 MHz when leaving the map
    fullRedraw();
}
static void leaveMap() { setCpuFrequencyMhz(80); screen = SCR_CHAT; fullRedraw(); }
