#pragma once
// Settings (basic + advanced), dialogs, text-entry screen and the first-run wizard.
// Design goal: a new user only has to choose "create/join a group" and type a name.
#include "ui_map.h"

enum { DLG_WELCOME, DLG_SHOWCODE, DLG_HISTORY, DLG_HISTOFF, DLG_CLEAR, DLG_FACTORY, DLG_ABOUT, DLG_RADIO };
enum { ED_NAME, ED_CODE };
enum {
    MI_NAME, MI_SHOWCODE, MI_SAVE, MI_SOUND, MI_BRIGHT, MI_AUTOREPLY, MI_ADVANCED, MI_ABOUT,
    MI_REGION, MI_RANGE, MI_POWER, MI_RELAY, MI_SOS, MI_HISTLOC, MI_CHANGECODE, MI_ANNOUNCE,
    MI_CALIB, MI_CLEAR, MI_FACTORY, MI_INFO
};

static int editTarget = ED_NAME;
static const char* editTitle = "";
static const char* editHint = "";
static const char* editPlaceholder = "";
static char editError[40] = "";

// ---------------------------------------------------------------- navigation helpers
static void backToMenu() { screen = SCR_MENU; kbOpen = false; inMax = MAX_TXT; fullRedraw(); }
static void showDialog(int id) { dlgId = id; screen = SCR_DIALOG; kbOpen = false; fullRedraw(); }

static void startEdit(int target, bool wiz) {
    wizard = wiz; editTarget = target; editError[0] = 0;
    if (target == ED_NAME) {
        editTitle = "Your name"; editHint = "Friends will see this name."; editPlaceholder = "e.g. Anna";
        inMax = NAME_MAX_LEN;
        strncpy(inbuf, wiz ? "" : cfg.name, inMax); inbuf[inMax] = 0;
    } else {
        editTitle = wiz ? "Enter group code" : "New group code";
        editHint = wiz ? "Type the code shown on a friend's device." : "Everyone in your group must use the same.";
        editPlaceholder = "XXXX-XXXX-XXXX";
        inMax = 24; inbuf[0] = 0;
    }
    inlen = strlen(inbuf);
    kbShift = true; kbNum = false; kbOpen = true;
    screen = SCR_EDIT; buildKeys(); fullRedraw();
}
static void cancelEdit() { if (wizard) showDialog(DLG_WELCOME); else backToMenu(); }

static void finishWizard() {
    wizard = false; cfg.configured = true; settingsSave();
    rekeyContacts();
    if (cfg.saveHistory) chatSaveSoon();
    scheduleHello(1500);                       // announce myself to friends in range
    screen = SCR_LIST; kbOpen = false; inMax = MAX_TXT; fullRedraw();
}
static void startWizard() { wizard = true; showDialog(DLG_WELCOME); }

// Called by the keyboard's OK key on the text-entry screen.
static void editDone() {
    if (editTarget == ED_NAME) {
        while (inlen && inbuf[inlen - 1] == ' ') inbuf[--inlen] = 0;
        if (!inlen) { strcpy(editError, "Please enter a name."); dirty |= D_BODY; return; }
        strncpy(cfg.name, inbuf, sizeof cfg.name - 1); cfg.name[sizeof cfg.name - 1] = 0;
        settingsSave();
        scheduleHello(500);
        if (wizard) showDialog(DLG_HISTORY); else backToMenu();
    } else {
        char norm[32]; normalizeCode(inbuf, norm, sizeof norm);
        if (strlen(norm) < 6) { strcpy(editError, "Code is too short (at least 6)."); dirty |= D_BODY; return; }
        showBusy("Setting up secure keys...");
        setGroupCode(norm);
        rekeyContacts();
        scheduleHello(1000);
        if (wizard) startEdit(ED_NAME, true); else backToMenu();
    }
}
static void drawEditBody() {
    ensureSprite(viewH()); spr.fillSprite(C_BG);
    spr.setTextFont(2); spr.setTextDatum(TL_DATUM);
    spr.setTextColor(C_TXT, C_BG); spr.drawString(editTitle, 8, 6);
    spr.setTextColor(C_DIM, C_BG); spr.drawString(editHint, 8, 28);
    if (editError[0]) { spr.setTextColor(C_RED, C_BG); spr.drawString(editError, 8, 54); }
}

// ---------------------------------------------------------------- dialogs
struct DlgDef { const char* title; const char* l[4]; uint8_t nl; const char* b[2]; uint8_t nb; };
static const DlgDef DLGS[] = {
    /* WELCOME  */ { "Welcome!", { "Chat and share your location with", "friends - no phone signal needed.", "", "" }, 2, { "Create a new group", "Join with a group code" }, 2 },
    /* SHOWCODE */ { "Group code", { "Friends type this code on their", "devices to join your group.", "", "" }, 2, { "Next", "" }, 1 },
    /* HISTORY  */ { "Save messages?", { "Keep chats on this device after a", "restart. You can change this later.", "", "" }, 2, { "Yes, save them", "No, don't save" }, 2 },
    /* HISTOFF  */ { "Turn off saving?", { "Saved messages and positions will", "be deleted from this device.", "", "" }, 2, { "Turn off and delete", "Cancel" }, 2 },
    /* CLEAR    */ { "Clear history?", { "All saved messages and positions", "will be deleted.", "", "" }, 2, { "Delete", "Cancel" }, 2 },
    /* FACTORY  */ { "Factory reset?", { "Deletes your name, group code,", "friends and messages.", "", "" }, 2, { "Reset everything", "Cancel" }, 2 },
    /* ABOUT    */ { "About", { "", "", "", "" }, 0, { "Close", "" }, 1 },
    /* RADIO    */ { "Radio changed", { "All friends must use the same", "Region and Range, otherwise they", "cannot hear each other.", "" }, 3, { "OK", "" }, 1 },
};
static void dlgBtnRect(int nb, int i, int& x, int& y, int& w, int& h) {
    x = 20; w = 280; h = 36;
    y = SCR_H - 12 - (nb - i) * 44 + 8;
}
static void drawDialog() {
    const DlgDef& d = DLGS[dlgId];
    tft.fillRect(0, TOP_H, SCR_W, SCR_H - TOP_H, C_BG);
    tft.setTextFont(4); tft.setTextColor(C_TXT, C_BG); tft.setTextDatum(MC_DATUM);
    tft.drawString(d.title, SCR_W / 2, TOP_H + 24);
    int y = TOP_H + 56;
    tft.setTextFont(2); tft.setTextColor(C_DIM, C_BG);
    if (dlgId == DLG_SHOWCODE) {
        char f[32]; formatCode(cfg.code, f, sizeof f);
        tft.setTextFont(4); tft.setTextColor(C_GREEN, C_BG); tft.drawString(f, SCR_W / 2, y + 8);
        y += 38; tft.setTextFont(2); tft.setTextColor(C_DIM, C_BG);
    }
    if (dlgId == DLG_ABOUT) {
        char b[48];
        tft.drawString("LoRa Chat v" FW_VERSION, SCR_W / 2, y);
        snprintf(b, sizeof b, "Device ID: %04X", myId); tft.drawString(b, SCR_W / 2, y + 20);
        snprintf(b, sizeof b, "Free memory: %u KB", (unsigned)(ESP.getFreeHeap() / 1024)); tft.drawString(b, SCR_W / 2, y + 40);
        tft.drawString(sdOk ? "SD card: ready" : "SD card: not found", SCR_W / 2, y + 60);
    }
    for (int i = 0; i < d.nl; i++) tft.drawString(d.l[i], SCR_W / 2, y + i * 20);
    for (int i = 0; i < d.nb; i++) {
        int x, by, w, h; dlgBtnRect(d.nb, i, x, by, w, h);
        const char* label = d.b[i];
        if (dlgId == DLG_SHOWCODE && !wizard) label = "Close";
        bool danger = (i == 0) && (dlgId == DLG_HISTOFF || dlgId == DLG_CLEAR || dlgId == DLG_FACTORY);
        btn(x, by, w, h, label, danger ? 0xA000 : (i == 0 ? C_ACC : C_KEY2));
    }
}
static void dialogAction(int b) {
    switch (dlgId) {
        case DLG_WELCOME:
            if (b == 0) {
                showBusy("Creating your group...");
                char code[16]; generateCode(code);
                setGroupCode(code);
                showDialog(DLG_SHOWCODE);
            } else startEdit(ED_CODE, true);
            break;
        case DLG_SHOWCODE: if (wizard) startEdit(ED_NAME, true); else backToMenu(); break;
        case DLG_HISTORY:  cfg.saveHistory = (b == 0); finishWizard(); break;
        case DLG_HISTOFF:
            if (b == 0) { cfg.saveHistory = false; historyDeleteFiles(); settingsSave(); }
            backToMenu(); break;
        case DLG_CLEAR:   if (b == 0) historyClear(); backToMenu(); break;
        case DLG_FACTORY: if (b == 0) factoryReset(); backToMenu(); break;
        default: backToMenu(); break;
    }
}
static void dialogTap(int x, int y) {
    const DlgDef& d = DLGS[dlgId];
    for (int i = 0; i < d.nb; i++) {
        int bx, by, w, h; dlgBtnRect(d.nb, i, bx, by, w, h);
        if (x >= bx && x < bx + w && y >= by && y < by + h) { dialogAction(i); return; }
    }
}

// ---------------------------------------------------------------- settings menus
struct MenuRow { uint8_t id; bool action; char label[28]; char value[26]; uint16_t col; };
static MenuRow rows[18]; static int nRows = 0;

static void addRow(uint8_t id, const char* label, const char* value, bool action = true, uint16_t col = C_DIM) {
    if (nRows >= 18) return;
    MenuRow& r = rows[nRows++];
    r.id = id; r.action = action; r.col = col;
    strncpy(r.label, label, 27); r.label[27] = 0;
    strncpy(r.value, value, 25); r.value[25] = 0;
}
static void addToggle(uint8_t id, const char* label, bool on) { addRow(id, label, on ? "On" : "Off", true, on ? C_GREEN : C_DIM); }

static void buildMenu() {
    nRows = 0; char b[32];
    if (curMenu == 0) {
        addRow(MI_NAME, "Your name", cfg.name, true, C_TXT);
        addRow(MI_SHOWCODE, "Group code", "Show");
        addToggle(MI_SAVE, "Save messages", cfg.saveHistory);
        addToggle(MI_SOUND, "Sound", cfg.sound);
        static const char* BR[3] = { "Low", "Medium", "High" };
        addRow(MI_BRIGHT, "Brightness", BR[cfg.brightness % 3]);
        addToggle(MI_AUTOREPLY, "Share location when pinged", cfg.autoReply);
        addRow(MI_ADVANCED, "Advanced settings", ">");
        addRow(MI_ABOUT, "About", ">");
    } else {
        addRow(MI_REGION, "Region", REGIONS[cfg.region].name);
        snprintf(b, sizeof b, "%s (SF%d)", RANGES[cfg.range].name, RANGES[cfg.range].sf);
        addRow(MI_RANGE, "Range", b);
        snprintf(b, sizeof b, "%d dBm", cfg.power); addRow(MI_POWER, "TX power", b);
        addToggle(MI_RELAY, "Relay for friends", cfg.relay);
        snprintf(b, sizeof b, "%d min", SOS_MINUTES[cfg.sosIdx % N_SOS]); addRow(MI_SOS, "SOS interval", b);
        addRow(MI_HISTLOC, "History storage", (sdOk && cfg.historyOnSD) ? "SD card" : "Internal flash");
        addRow(MI_CHANGECODE, "Change group code", ">");
        addRow(MI_ANNOUNCE, "Announce myself now", "Send");
        addRow(MI_CALIB, "Calibrate touch", "Start");
        addRow(MI_CLEAR, "Clear history", "Delete", true, C_RED);
        addRow(MI_FACTORY, "Factory reset", "Reset", true, C_RED);
        snprintf(b, sizeof b, "%04X", myId); addRow(MI_INFO, "Device ID", b, false);
        snprintf(b, sizeof b, "rx %lu tx %lu rl %lu", (unsigned long)rxCount, (unsigned long)txCount, (unsigned long)relayCount);
        addRow(MI_INFO, "Packets", b, false);
    }
}
static void drawMenu() {
    ensureSprite(BODY_FULL); spr.fillSprite(C_BG);
    buildMenu();
    int maxM = max(0, nRows * MENU_ROW_H - BODY_FULL);
    menuScroll = constrain(menuScroll, 0, maxM);
    for (int i = 0; i < nRows; i++) {
        int y = i * MENU_ROW_H - menuScroll;
        if (y + MENU_ROW_H < 0 || y >= BODY_FULL) continue;
        spr.drawFastHLine(0, y + MENU_ROW_H - 1, SCR_W, C_TOP);
        spr.setTextFont(2); spr.setTextDatum(ML_DATUM);
        spr.setTextColor(C_TXT, C_BG); spr.drawString(rows[i].label, 12, y + MENU_ROW_H / 2);
        spr.setTextDatum(MR_DATUM); spr.setTextColor(rows[i].col, C_BG);
        spr.drawString(rows[i].value, SCR_W - 12 - (maxM ? 8 : 0), y + MENU_ROW_H / 2);
    }
    if (maxM > 0) {
        int th = max(16, BODY_FULL * BODY_FULL / (nRows * MENU_ROW_H));
        int ty = (int)((long)menuScroll * (BODY_FULL - th) / maxM);
        spr.fillRoundRect(SCR_W - 6, ty, 4, th, 2, C_DIM);
    }
}
static void applyRadio() { settingsApplyRuntime(); radioInit(); }

static void menuTap(int id) {
    switch (id) {
        case MI_NAME:       startEdit(ED_NAME, false); return;
        case MI_SHOWCODE:   wizard = false; showDialog(DLG_SHOWCODE); return;
        case MI_SAVE:
            if (cfg.saveHistory) { showDialog(DLG_HISTOFF); return; }
            cfg.saveHistory = true; chatSaveSoon(); break;
        case MI_SOUND:      cfg.sound = !cfg.sound; break;
        case MI_BRIGHT:     cfg.brightness = (cfg.brightness + 1) % 3; setBL(brightLevel()); break;
        case MI_AUTOREPLY:  cfg.autoReply = !cfg.autoReply; break;
        case MI_ADVANCED:   curMenu = 1; menuScroll = 0; break;
        case MI_ABOUT:      showDialog(DLG_ABOUT); return;
        case MI_REGION:
            cfg.region = (cfg.region + 1) % N_REGIONS;
            cfg.power = REGIONS[cfg.region].defaultPower;
            settingsSave(); applyRadio(); showDialog(DLG_RADIO); return;
        case MI_RANGE:
            cfg.range = (cfg.range + 1) % N_RANGES;
            settingsSave(); applyRadio(); showDialog(DLG_RADIO); return;
        case MI_POWER: {
            int i = 0; for (int k = 0; k < N_POWERS; k++) if (POWERS[k] == cfg.power) i = k;
            cfg.power = POWERS[(i + 1) % N_POWERS];
            settingsSave(); applyRadio(); return;
        }
        case MI_RELAY:      cfg.relay = !cfg.relay; relayEnabled = cfg.relay; break;
        case MI_SOS:        cfg.sosIdx = (cfg.sosIdx + 1) % N_SOS; break;
        case MI_HISTLOC:
            if (!sdOk) return;
            if (cfg.historyOnSD) SD.remove("/msgs.bin"); else LittleFS.remove("/msgs.bin");
            cfg.historyOnSD = !cfg.historyOnSD; chatSaveSoon(); break;
        case MI_CHANGECODE: startEdit(ED_CODE, false); return;
        case MI_ANNOUNCE:   scheduleHello(100); return;
        case MI_CALIB:      calibrateTouchNow(true); fullRedraw(); return;
        case MI_CLEAR:      showDialog(DLG_CLEAR); return;
        case MI_FACTORY:    showDialog(DLG_FACTORY); return;
        default: return;
    }
    settingsSave();
    dirty |= D_BODY;
}
