#!/usr/bin/env python3
"""Turn the output of `ap_cmd lcd dump` in a serial log into a PNG: fb_dump.py log out.png"""
import re, sys
from PIL import Image

img = Image.new("RGB", (460, 460))
rows = 0
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.search(r"FB (\d+)((?: \d+:\d+:[0-9a-f]{4})+)", line)
    if not m:
        continue
    rows += 1
    y = int(m[1])
    for x, n, c in re.findall(r"(\d+):(\d+):([0-9a-f]{4})", m[2]):
        c = int(c, 16)
        rgb = ((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)
        for i in range(int(x), min(int(x) + int(n), 460)):
            if y < 460:
                img.putpixel((i, y), rgb)
img.save(sys.argv[2])
print(rows, "lines, bbox", img.getbbox())
