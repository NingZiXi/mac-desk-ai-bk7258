#!/usr/bin/env python3
"""python promo/tools/badges.py    两个平台详情页开头的标题条和徽章条。立创页面里图片各占一行，所以一排徽章要做成一张图。先运行 screens.py。"""
import base64, io, json, os
from PIL import Image
from playwright.sync_api import sync_playwright
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..')); src = os.path.join(root, '.work/screens')
idx = json.load(open(os.path.join(src, 'index.json'))); N = idx['size']; d = open(os.path.join(src, 'big_wink.bin'), 'rb').read()
im = Image.frombytes('P', (N, N), d[30 * N * N:31 * N * N]); im.putpalette(sum(idx['palette'], [])); b = io.BytesIO(); im.convert('RGB').save(b, 'PNG'); face = base64.b64encode(b.getvalue()).decode()
SETS = {'oshwhub': [('主控', 'BK7258', '#e8503f'), ('屏幕', 'AMOLED 460×460', '#e8503f'), ('外壳', '3D 打印', '#e8503f'), ('嘉立创EDA', '专业版', '#4a6cf7'), ('固件', 'v1.1.0', '#2e9e5b'), ('硬件许可', 'CERN-OHL-S-2.0', '#57534a'), ('外壳许可', 'CC BY-SA 4.0', '#57534a'), ('固件许可', 'MIT', '#57534a')],
        'makerworld': [('支撑', '树状', '#e8503f'), ('零件', '4 个', '#e8503f'), ('材料', 'PLA', '#e8503f'), ('层高', '0.20 mm', '#e8503f'), ('打印', '已验证', '#2e9e5b'), ('许可', 'CC BY-SA 4.0', '#57534a')]}
css = '*{margin:0;box-sizing:border-box}body{background:#fff;font-family:"Noto Sans SC";width:1260px}.t{height:110px;display:flex;justify-content:center;align-items:center;gap:20px;font-weight:900;font-size:58px;color:#1b1a18}.t img{width:84px;height:84px;border-radius:18px;background:#000;padding:5px}.b{display:flex;flex-wrap:wrap;justify-content:center;gap:12px 10px;padding:8px 60px}.b span{display:flex;border-radius:6px;overflow:hidden;font-size:23px;font-weight:500;color:#fff;line-height:42px}.b i{font-style:normal;background:#2b2926;padding:0 13px}.b b{font-weight:700;padding:0 13px}'
with sync_playwright() as p:
    g = p.chromium.launch(channel='chrome').new_page(viewport={'width': 1260, 'height': 400}, device_scale_factor=2)
    for d, B in SETS.items():
        g.set_content(f'<style>{css}</style><div class="t"><img src="data:image/png;base64,{face}">DESK AI 小电脑</div><div class="b">' + ''.join(f'<span><i>{a}</i><b style="background:{c}">{v}</b></span>' for a, v, c in B) + '</div>')
        for s, n in (('.t', '00-title.png'), ('.b', '00-badges.png')): g.locator(s).screenshot(path=os.path.join(root, 'publish', d, n)); print(d, n, os.path.getsize(os.path.join(root, 'publish', d, n)) // 1000, 'KB')
