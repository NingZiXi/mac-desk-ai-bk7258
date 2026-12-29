#!/usr/bin/env python3
"""python promo/tools/gifs.py    把屏幕画面做成详情页表格里用的小动图，输出到 promo/publish/oshwhub/。先运行 screens.py。"""
import json, os
from PIL import Image
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..')); src = os.path.join(root, '.work/screens'); out = os.path.join(root, 'publish/oshwhub')
idx = json.load(open(os.path.join(src, 'index.json'))); N = idx['size']; pal = sum(idx['palette'], [])
for name, clip, a, b, step in [('g1-talk', 'mac_talk', 0, 130, 3), ('g2-pet', 'big_pet', 0, 130, 3), ('g3-dizzy', 'big_dizzy', 0, 120, 3), ('g4-muyu', 'muyu', 0, 135, 3), ('g5-sea', 'sea', 60, 150, 3), ('g6-play', 'ufo', 0, 60, 2)]:
    d = open(os.path.join(src, clip + '.bin'), 'rb').read(); fr = []
    for i in range(a, b, step):
        im = Image.frombytes('P', (N, N), d[i * N * N:(i + 1) * N * N]); im.putpalette(pal); fr.append(im.resize((N * 2, N * 2), Image.NEAREST))
    f = os.path.join(out, name + '.gif'); fr[0].save(f, save_all=True, append_images=fr[1:], duration=round(step * 1000 / idx['fps'] / 10) * 10, loop=0, optimize=False)
    print(name, len(fr), os.path.getsize(f) // 1000, 'KB')
