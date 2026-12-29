"""MakerWorld 的两张封面：用一张实物照片同时做出 4:3 和 3:4。机身保持照片原样，只裁切和加标题。
用法：python promo/tools/mw_covers.py 照片 [--x 0.5] [--y 0.5] [--zoom 1] [--out 目录]
x、y 是机身中心在照片里的位置（0~1），zoom 越大裁得越紧。正式封面要用实拍照片；草稿里拿渲染图占位时用 --note "3D 渲染" 标明。"""
import argparse, base64, io, os
from PIL import Image, ImageOps
from playwright.sync_api import sync_playwright

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
a = argparse.ArgumentParser(); a.add_argument('photo'); a.add_argument('--note', default=''); a.add_argument('--out', default=os.path.join(root, 'publish/makerworld'))
for n, d in ('x', .5), ('y', .5), ('zoom', 1): a.add_argument('--' + n, type=float, default=d)
a = a.parse_args()
src = ImageOps.exif_transpose(Image.open(a.photo)).convert('RGB')

def crop(w, h, cx, cy):  # 机身中心落在画面 cx、cy 处；超出照片时贴边
    k = max(w / src.width, h / src.height) * a.zoom; cw, ch = w / k, h / k
    x = min(max(a.x * src.width - cw * cx, 0), src.width - cw); y = min(max(a.y * src.height - ch * cy, 0), src.height - ch)
    b = io.BytesIO(); src.resize((w, h), Image.LANCZOS, (x, y, x + cw, y + ch)).save(b, 'JPEG', quality=95)
    return base64.b64encode(b.getvalue()).decode()

with sync_playwright() as p:
    b = p.chromium.launch(channel='chrome')
    for name, w, h, cx, cy, d in ('cover-4x3', 2000, 1500, .66, .5, 'column'), ('cover-3x4', 1500, 2000, .5, .53, 'row'):  # 4:3 字在左、机身在右；3:4 字在上下
        g = b.new_page(viewport={'width': w, 'height': h})
        g.set_content(f'''<style>*{{margin:0;box-sizing:border-box}}body{{width:{w}px;height:{h}px;background:url(data:image/jpeg;base64,{crop(w, h, cx, cy)});position:relative;font-family:"Noto Sans SC"}}
.t{{position:absolute;left:80px;top:76px;background:#ff6b5e;color:#f4ecd8;font-weight:900;font-size:128px;line-height:1;padding:28px 44px 34px;border-radius:28px}}
.n{{position:absolute;right:70px;top:84px;color:#6d675b;font-weight:700;font-size:46px}}
.s{{position:absolute;left:80px;bottom:80px;display:flex;flex-direction:{d};align-items:flex-start;gap:20px}}.s b{{background:#0b0a09;color:#f4ecd8;font-weight:800;font-size:54px;line-height:1;padding:24px 32px 28px;border-radius:20px}}</style>
<div class=t>DESK AI</div><div class=n>{a.note}</div><div class=s><b>巴掌大的 AI 小电脑</b></div>''')
        g.evaluate('document.fonts.ready'); f = os.path.join(a.out, name + '.jpg'); g.screenshot(path=f, type='jpeg', quality=93); g.close()
        print(f, w, h, os.path.getsize(f) // 1024, 'KB')
    b.close()
