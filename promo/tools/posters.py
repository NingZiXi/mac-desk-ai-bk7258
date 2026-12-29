#!/usr/bin/env python3
"""python promo/tools/posters.py [名字开头 ...]    渲染平台封面和详情图到 promo/publish/。先运行 screens.py。"""
import base64, functools, http.server, io, os, sys, threading
from PIL import Image
from playwright.sync_api import sync_playwright
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '../..')); out = os.path.join(root, 'promo/publish')
class S(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
S.extensions_map = {**S.extensions_map, '.js': 'text/javascript'}
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(S, directory=root)); threading.Thread(target=s.serve_forever, daemon=True).start()
with sync_playwright() as p:
    b = p.chromium.launch(channel='chrome', args=['--use-angle=d3d11', '--ignore-gpu-blocklist'])
    def page(w, h):
        g = b.new_page(viewport={'width': w, 'height': h}); g.on('pageerror', lambda e: print('ERR', e)); g.goto(f'http://127.0.0.1:{s.server_port}/promo/src/posters.html?poster&w={w}&h={h}')
        g.wait_for_function('window.ready', timeout=90000); return g
    g = page(1800, 1000); todo = g.evaluate('posters'); g.close()
    for name, (w, h) in todo.items():
        if sys.argv[1:] and not name.startswith(tuple(sys.argv[1:])): continue
        g = page(w, h); d = g.evaluate("n => { poster(n); return document.querySelector('canvas').toDataURL('image/png'); }", name); g.close()
        im = Image.open(io.BytesIO(base64.b64decode(d[22:]))).convert('RGB'); f = os.path.join(out, name + '.jpg'); os.makedirs(os.path.dirname(f), exist_ok=True)
        q = 92
        while True:
            im.save(f, quality=q, subsampling=0, optimize=True)
            if os.path.getsize(f) < 1_000_000 or q < 60: break     # 立创封面不能超过 1 MB
            q -= 4
        print(name, im.size, os.path.getsize(f) // 1000, 'KB', 'q', q)
    b.close()
