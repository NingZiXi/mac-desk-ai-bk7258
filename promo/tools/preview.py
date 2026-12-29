#!/usr/bin/env python3
"""python promo/tools/preview.py    把两个平台的 详情.md 排成网页，看发布后的样子：promo/publish/preview.html"""
import html, os, re
d = os.path.abspath(os.path.join(os.path.dirname(__file__), '../publish'))
def inline(s): return re.sub(r'(https?://\S+)', r'<a href="\1">\1</a>', re.sub(r'`(.+?)`', r'<code>\1</code>', re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', html.escape(s))))
def md(t, base):
    o, lst, tab = [], None, False
    for l in t.split('\n') + ['']:
        k = 'ul' if l.startswith('- ') else 'ol' if re.match(r'\d+\. ', l) else None
        if lst and lst != k: o.append(f'</{lst}>'); lst = None
        if tab and not l.startswith('|'): o.append('</table>'); tab = False
        if m := re.match(r'!\[\]\((.+)\)', l): o.append(f'<img src="{base}/{m[1]}">')
        elif m := re.match(r'(#+) (.+)', l): o.append(f'<h{len(m[1])}>{inline(m[2])}</h{len(m[1])}>')
        elif l.startswith('|'):
            if set(l) <= set('|- '): continue
            c = 'td' if tab else 'th'; o.append(('' if tab else '<table>') + '<tr>' + ''.join(f'<{c}>{inline(x.strip())}</{c}>' for x in l.strip('|').split('|')) + '</tr>'); tab = True
        elif k: o.append(('' if lst else f'<{k}>') + '<li>' + inline(re.sub(r'^(- |\d+\. )', '', l)) + '</li>'); lst = k
        elif l == '---': o.append('<hr>')
        elif l.startswith('> '): o.append(f'<blockquote>{inline(l[2:])}</blockquote>')
        elif l.startswith('<'): o.append(re.sub(r'src="(?!http)', f'src="{base}/', l))     # 直接写的 HTML
        elif l: o.append(f'<p>{inline(l)}</p>')
    return '\n'.join(o)
page = lambda n, cover: f'<article id="{n}"><img class="cover" src="{n}/{cover}">{md(open(os.path.join(d, n, "详情.md"), encoding="utf-8").read(), n)}</article>'
open(os.path.join(d, 'preview.html'), 'w', encoding='utf-8', newline='\n').write('''<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>详情页预览</title>
<style>body{margin:0;background:#f3ecdb;color:#0b0a09;font:16px/1.8 "Noto Sans SC","Microsoft YaHei",sans-serif}nav{position:sticky;top:0;z-index:2;display:flex;gap:8px;padding:10px 16px;background:#0b0a09}nav button{border:0;padding:8px 16px;font:inherit;font-weight:700;background:none;color:#f3ecdb;cursor:pointer}nav button.on{background:#ff6b5e;color:#0b0a09}
article{max-width:860px;margin:0 auto;padding:24px 20px 80px;background:#fff}article:not(.on){display:none}img{display:block;width:100%;margin:20px 0}h1{font-size:28px;line-height:1.4}h2{margin-top:44px;font-size:22px}table{width:100%;border-collapse:collapse}td,th{padding:8px 12px;border:1px solid #ddd6c6;text-align:left}blockquote{margin:0;padding:8px 16px;background:#f3ecdb}code{background:#f3ecdb;padding:1px 5px}a{color:#c23b2e;word-break:break-all}td img{margin:0 auto}td[align=center],th{text-align:center}hr{margin:48px 0}</style>
<nav><button data-t="oshwhub">立创开源平台</button><button data-t="makerworld">MakerWorld</button></nav>''' + page('oshwhub', 'cover.jpg') + page('makerworld', 'cover-draft.jpg') + '''
<script>const f=n=>{for(const e of document.querySelectorAll('article'))e.classList.toggle('on',e.id===n);for(const b of document.querySelectorAll('nav button'))b.classList.toggle('on',b.dataset.t===n);scrollTo(0,0)};document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>f(b.dataset.t));f('oshwhub')</script>''')
