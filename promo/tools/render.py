#!/usr/bin/env python3
"""python promo/tools/render.py sheet 输出.png 秒 秒 ...    把几个时刻拼成一张图检查
python promo/tools/render.py film 输出.mp4 [配乐.wav]     渲染全片（1920×1080，30 帧/秒）
要 Python 的 playwright、Pillow，本机 Chrome 和 ffmpeg。先运行 screens.py。"""
import base64, functools, http.server, io, os, subprocess, sys, threading, time
from playwright.sync_api import sync_playwright
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '../..'))
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
H.extensions_map = {**H.extensions_map, '.js': 'text/javascript'}
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(H, directory=root)); threading.Thread(target=s.serve_forever, daemon=True).start()
mode, out, rest = sys.argv[1], sys.argv[2], sys.argv[3:]
with sync_playwright() as p:
    b = p.chromium.launch(channel='chrome', args=['--use-angle=d3d11', '--ignore-gpu-blocklist']); g = b.new_page(viewport={'width': 1920, 'height': 1080}); bad = []
    g.on('console', lambda m: None if 'X4122' in m.text or 'favicon' in m.text else print(m.text[:300])); g.on('pageerror', lambda e: (print('ERR', e), bad.append(e)))
    g.goto(f'http://127.0.0.1:{s.server_port}/promo/src/film.html'); g.wait_for_function('window.ready', timeout=90000)
    shot = lambda t: base64.b64decode(g.evaluate("t => { seek(t); return document.querySelector('canvas').toDataURL('image/jpeg', .97); }", t)[23:])
    if mode == 'sheet':
        from PIL import Image, ImageDraw
        ts = [float(x) for x in rest]; w = 640 if len(ts) > 6 else 960; cols = 1920 // w; im = Image.new('RGB', (1920, -(-len(ts) // cols) * w * 9 // 16))
        for i, t in enumerate(ts):
            f = Image.open(io.BytesIO(shot(t))).resize((w, w * 9 // 16)); ImageDraw.Draw(f).text((6, 4), f'{t:g}', fill=(0, 255, 0)); im.paste(f, (i % cols * w, i // cols * w * 9 // 16))
        im.save(out)
    else:
        n = round(g.evaluate('DUR') * 30); ff = ['ffmpeg', '-v', 'error', '-y', '-f', 'image2pipe', '-framerate', '30', '-c:v', 'mjpeg', '-i', '-'] + (['-i', rest[0], '-c:a', 'aac', '-b:a', '256k'] if rest else []) + \
            ['-c:v', 'libx264', '-preset', 'slow', '-crf', '15', '-vf', 'scale=out_color_matrix=bt709:out_range=tv,format=yuv420p', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', '-t', str(n / 30), '-movflags', '+faststart', out]
        e = subprocess.Popen(ff, stdin=subprocess.PIPE); t0 = time.time()
        for i in range(n):
            e.stdin.write(shot(i / 30))
            if i % 150 == 0: print(f'{i}/{n} {time.time() - t0:.0f}s', flush=True)
        e.stdin.close(); sys.exit(e.wait() or len(bad))
    b.close()
