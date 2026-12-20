#pragma once
// Offline map: tiles at /tiles/{z}/{x}/{y}.jpg (256 px, baseline JPEG) on the SD card.
// Included from ui_common.h AFTER `spr` is defined. See docs/MAPS.md.
#include <TJpg_Decoder.h>
#include <math.h>

#define TILE_BUF_MAX 49152

static uint8_t* tileBuf = nullptr;
struct MapView { double x0, y0; int z; };
static MapView mv = { 0, 0, 16 };

static inline double worldSize(int z) { return 256.0 * (double)(1UL << z); }
static double lon2px(double lon, int z) { return (lon + 180.0) / 360.0 * worldSize(z); }
static double lat2py(double lat, int z) {
    double s = sin(lat * M_PI / 180.0);
    return (0.5 - log((1.0 + s) / (1.0 - s)) / (4.0 * M_PI)) * worldSize(z);
}
static double px2lon(double x, int z) { return x / worldSize(z) * 360.0 - 180.0; }
static double py2lat(double y, int z) {
    double n = M_PI - 2.0 * M_PI * y / worldSize(z);
    return 180.0 / M_PI * atan(0.5 * (exp(n) - exp(-n)));
}
static double mPerPx(double lat, int z) { return 156543.03392 * cos(lat * M_PI / 180.0) / (double)(1UL << z); }

// JPEG decoder output -> sprite, clipped (block coordinates may be negative or past the edge)
static bool tjOut(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bmp) {
    int SW = spr.width(), SH = spr.height();
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = (x + (int)w > SW) ? SW : x + (int)w;
    int y1 = (y + (int)h > SH) ? SH : y + (int)h;
    if (x0 >= x1 || y0 >= y1) return true;
    for (int yy = y0; yy < y1; yy++) spr.pushImage(x0, yy, x1 - x0, 1, bmp + (yy - y) * (int)w + (x0 - x));
    return true;
}

static void mapInit() {
    TJpgDec.setJpgScale(1);
    TJpgDec.setCallback(tjOut);
    if (sdOk) tileBuf = (uint8_t*)malloc(TILE_BUF_MAX);
}

static int loadTile(int z, int x, int y) {
    if (!sdOk || !tileBuf) return 0;
    char p[40]; snprintf(p, sizeof p, "/tiles/%d/%d/%d.jpg", z, x, y);
    File f = SD.open(p);
    if (!f) return 0;
    size_t n = f.size();
    if (n == 0 || n > TILE_BUF_MAX) { f.close(); return 0; }
    size_t r = f.read(tileBuf, n);
    f.close();
    return r == n ? (int)n : 0;
}

// Draws the tiles around the centre into the sprite. Returns true if at least one tile exists.
static bool mapDrawTiles(double clat, double clon, int z) {
    int W = spr.width(), H = spr.height();
    mv.x0 = lon2px(clon, z) - W / 2.0;
    mv.y0 = lat2py(clat, z) - H / 2.0;
    mv.z = z;
    spr.fillSprite(0x2104);
    int n = 1 << z;
    int tx0 = (int)floor(mv.x0 / 256.0), tx1 = (int)floor((mv.x0 + W - 1) / 256.0);
    int ty0 = (int)floor(mv.y0 / 256.0), ty1 = (int)floor((mv.y0 + H - 1) / 256.0);
    int found = 0;
    for (int ty = ty0; ty <= ty1; ty++) {
        for (int tx = tx0; tx <= tx1; tx++) {
            if (tx < 0 || tx >= n || ty < 0 || ty >= n) continue;
            int px = (int)lround(tx * 256.0 - mv.x0), py = (int)lround(ty * 256.0 - mv.y0);
            int len = loadTile(z, tx, ty);
            if (len) { TJpgDec.drawJpg(px, py, tileBuf, len); found++; }
            else { spr.fillRect(px, py, 256, 256, 0x18C3); spr.drawRect(px, py, 256, 256, 0x39E7); }
            meshLoop();            // keep the radio serviced while decoding
        }
    }
    return found > 0;
}

static void mapPt(double lat, double lon, int& px, int& py) {
    px = (int)lround(lon2px(lon, mv.z) - mv.x0);
    py = (int)lround(lat2py(lat, mv.z) - mv.y0);
}
static void dashedLine(int x0, int y0, int x1, int y1, uint16_t c) {
    double dx = x1 - x0, dy = y1 - y0, len = sqrt(dx * dx + dy * dy);
    if (len < 1) return;
    int steps = min(600, (int)(len / 10));
    for (int i = 0; i < steps; i++) {
        double a = (i * 10.0) / len, b = (i * 10.0 + 6.0) / len; if (b > 1) b = 1;
        spr.drawLine(x0 + (int)(dx * a), y0 + (int)(dy * a), x0 + (int)(dx * b), y0 + (int)(dy * b), c);
    }
}
static void mapScaleBar(double lat, int xo, int yo) {
    static const int cand[] = { 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    double mpp = mPerPx(lat, mv.z);
    int best = cand[0];
    for (int c : cand) if (c / mpp <= 100) best = c;
    int w = (int)(best / mpp);
    spr.drawFastHLine(xo, yo, w, 0xFFFF); spr.drawFastVLine(xo, yo - 3, 7, 0xFFFF); spr.drawFastVLine(xo + w, yo - 3, 7, 0xFFFF);
    char b[12]; if (best >= 1000) snprintf(b, sizeof b, "%d km", best / 1000); else snprintf(b, sizeof b, "%d m", best);
    spr.setTextFont(1); spr.setTextDatum(TL_DATUM); spr.setTextColor(0xFFFF);
    spr.drawString(b, xo + 2, yo - 11);
}
