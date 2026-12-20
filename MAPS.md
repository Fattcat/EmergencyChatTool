# Offline maps

The device reads **standard XYZ tiles** from the SD card. No special format, no internet at runtime.

```
SD card (FAT32)
└── tiles/
    └── 16/              zoom level
        └── 35412/       x
            └── 22740.jpg    y   (256 x 256, baseline JPEG, up to ~48 kB)
```

## Which zoom levels?

| Zoom | Metres per pixel (at 49° N) | Good for |
|:---:|:---:|---|
| 13 | ~9.9 | overview of the region |
| 14 | ~4.9 | |
| 15 | ~2.5 | |
| 16 | ~1.2 | hiking (recommended) |
| 17 | ~0.6 | finding someone close by |

The firmware accepts zoom 12-18 (`MAP_ZMIN` / `MAP_ZMAX` in `config.h`). A GPS fix is good to a few metres, so zoom 17 is already finer than the GPS itself.

## How many tiles will I need?

Roughly `(area width / tile width) × (area height / tile height)` per zoom level. A tile covers about `256 × metres-per-pixel` metres: ~310 m at zoom 16, ~150 m at zoom 17 (at 49° N). A 10 × 10 km area at zoom 16 is about 33 × 33 ≈ 1100 tiles, each 15-40 kB, so a few tens of MB. Every extra zoom level multiplies the count by four.

## Creating tiles

> ⚖️ **Respect the terms of your map source.** As far as I know, the public OpenStreetMap tile servers do **not** allow bulk downloading. Render your own tiles from OSM data or use a source that explicitly allows offline use.

### Option A: QGIS (recommended)

1. Download an OSM extract of your region (for example from Geofabrik) and open it in [QGIS](https://qgis.org), or load any other layers you are allowed to use (hiking trails, contour lines…).
2. Style the map so it is readable on a small screen (thicker roads, high contrast, no tiny labels).
3. Menu **Processing → Toolbox → Raster tools → Generate XYZ tiles (Directory)**.
4. Set the extent, the minimum and maximum zoom, tile size **256**, format PNG or JPG, and an output folder.

### Option B: any other tool

Anything that produces `{z}/{x}/{y}.png` or `.jpg` (Slippy-map layout, **not** TMS) will do.

## Converting for the device

```bash
pip install pillow
python tools/tiles_to_sd.py qgis_output/ tiles/
```

The script writes baseline JPEGs with a size limit (default 40 kB; the device buffer is 48 kB). **Progressive JPEGs do not work** with the decoder, which is why the conversion step exists.

Copy the resulting `tiles` folder to the **root of a FAT32 SD card**.

## Troubleshooting

| Symptom | Cause |
|---|---|
| "SD card not found" | Wiring (SCK 14, MISO 16, MOSI 17, CS 4), card not FAT32, display SDO pin connected |
| "no tiles for this area" | Wrong folder layout, or the area/zoom is not covered. Try the zoom buttons |
| Grey squares with a frame | That single tile is missing or larger than 48 kB |
| Map is shifted | Tiles are TMS (flipped Y). Re-export as XYZ / Slippy |
| Redraw feels slow | Decoding 4-6 tiles takes a fraction of a second. The CPU is switched to 240 MHz on the map screen. Use smaller JPEGs |
