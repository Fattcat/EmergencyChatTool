#!/usr/bin/env python3
"""Convert XYZ map tiles into the format the firmware reads.

Output: baseline JPEG, 256x256, at most ~40 kB per tile (TJpg_Decoder cannot read progressive JPEG).

Input : a folder laid out as {z}/{x}/{y}.png|jpg  (e.g. QGIS "Generate XYZ tiles")
Output: tiles/{z}/{x}/{y}.jpg  -> copy the whole `tiles` folder to the root of a FAT32 SD card

Usage : python tiles_to_sd.py INPUT_DIR OUTPUT_DIR [MAX_BYTES]
Needs : pip install pillow
"""
import io
import os
import sys

from PIL import Image


def main() -> None:
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)
    src, dst = sys.argv[1], sys.argv[2]
    max_bytes = int(sys.argv[3]) if len(sys.argv) > 3 else 40000
    done = skipped = 0

    for root, _, files in os.walk(src):
        for name in files:
            base, ext = os.path.splitext(name)
            if ext.lower() not in (".png", ".jpg", ".jpeg") or not base.isdigit():
                continue
            parts = os.path.relpath(root, src).split(os.sep)
            if len(parts) != 2 or not all(p.isdigit() for p in parts):
                continue
            z, x = parts
            img = Image.open(os.path.join(root, name)).convert("RGB")
            if img.size != (256, 256):
                img = img.resize((256, 256), Image.LANCZOS)

            data = None
            for quality in (85, 75, 65, 55, 45, 35):
                buf = io.BytesIO()
                img.save(buf, "JPEG", quality=quality, progressive=False, optimize=False)
                if buf.tell() <= max_bytes:
                    data = buf.getvalue()
                    break
            if data is None:
                skipped += 1
                print(f"skipped (too large even at low quality): {z}/{x}/{base}")
                continue

            out_dir = os.path.join(dst, z, x)
            os.makedirs(out_dir, exist_ok=True)
            with open(os.path.join(out_dir, base + ".jpg"), "wb") as out:
                out.write(data)
            done += 1

    print(f"done: {done} tiles written, {skipped} skipped")


if __name__ == "__main__":
    main()
