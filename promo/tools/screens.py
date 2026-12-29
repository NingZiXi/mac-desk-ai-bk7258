#!/usr/bin/env python3
"""从固件的画图代码导出真实界面：.work/screens/<名字>.bin（N 帧 × 230×230 个颜色号）和 index.json（调色板、帧数）。
用法：python promo/tools/screens.py        30 帧/秒，固件动画每 110 ms 走一步。要 gcc 和 numpy。"""
import json, os, subprocess
import numpy as np
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '../..')); ui = root + '/firmware/app/ap/main/ui'
work = root + '/promo/.work'; out = work + '/screens'; tmp = work + '/tmp.bin'; os.makedirs(out, exist_ok=True)
def build(name, src, files):
    exe = f'{work}/{name}.exe'
    subprocess.run([os.environ.get('CC', 'gcc'), '-O2', '-w', '-I', ui, '-o', exe, f'{root}/firmware/tests/{src}'] + [f'{ui}/{f}' for f in files] + ['-lm'], check=True); return exe
MAC = build('mac_host', 'mac_host.c', ('mac_draw.c', 'face_draw.c', 'font_pix16.c', 'qr.c')); DREAM = build('dream_host', 'host.c', ('face_draw.c',))
STEP = 1000 / 30 / 110
def run(exe, n, args, env={}):
    subprocess.run([exe, tmp] + args, check=True, env={**os.environ, **env}); return np.fromfile(tmp, np.uint8).reshape(-1, n, n)
# 名字: (画面, 从第几步, 帧数, 环境变量)。'*' = 大表情，'+' = 带时间和文字的小 Mac
CLIPS = {
    'boot': ('*boot', 0, 100, {}), 'look': ('*idle', 20, 100, {}), 'big_idle': ('*idle', 0, 60, {}), 'big_happy': ('*happy', 0, 190, {}), 'big_wink': ('*wink', 0, 90, {}), 'big_off': ('*off', 0, 60, {}),
    'big_pet': ('*pet', 0, 130, {}), 'big_dizzy': ('*dizzy', 0, 120, {}), 'fly': ('*idle', 68, 36, {}), 'gum': ('*idle', 326, 40, {}), 'sneeze': ('*idle', 150, 60, {}),
    'mac_idle': ('+idle', 0, 90, {}), 'mac_listen': ('+listen', 0, 90, {}), 'mac_think': ('+think', 0, 45, {}), 'mac_talk': ('+talk', 0, 130, {}),
    'fishing': ('fishing', 47, 60, {}), 'surf': ('surf', 10, 60, {}), 'ufo': ('ufo', 14, 60, {}), 'piano': ('piano', 10, 60, {}), 'balloon': ('balloon', 10, 60, {}), 'cascade': ('cascade', 20, 60, {}),
    'rain': ('rain', 10, 60, {}), 'space': ('space', 10, 60, {}), 'parade': ('parade', 10, 60, {}), 'globe': ('globe', 10, 60, {}), 'print': ('print', 14, 60, {}), 'xray': ('xray', 4, 60, {}), 'droste': ('droste', 4, 60, {}),
    'sea': ('charge', 60, 150, {'MAC_SEA': '72 0 -1 0 0 0 0 14 -1 0 0'}),
}
DREAMS = {'planet': 4, 'giant': 12, 'kaleido': 10, 'fish': 28, 'snake': 28, 'pong': 16, 'garden': 48, 'train': 4}
index = {'size': 230, 'fps': 30, 'clips': {}}
subprocess.run([MAC, tmp], check=True); b = open(tmp, 'rb').read(); index['palette'] = [list(b[i:i + 3]) for i in range(0, len(b), 3)]
def save(name, a): a.astype(np.uint8).tofile(f'{out}/{name}.bin'); index['clips'][name] = len(a); print(name, len(a))
for name, (pic, start, count, env) in CLIPS.items():
    save(name, np.concatenate([run(MAC, 230, [f'{pic}:{start + f * STEP:.3f}' for f in range(k, min(k + 60, count))], env) for k in range(0, count, 60)]))
for name, start in DREAMS.items():
    save(name, run(DREAM, 115, [f'{name}:{start + f * STEP:.3f}' for f in range(60)]).repeat(2, 1).repeat(2, 2))
# 木鱼：每 0.5 秒敲一下，从 101 敲到 108。第 15 帧敲第一下
frames = []
for f in range(135):
    hits = min(8, f // 15) if f >= 15 else 0; age = (f - 15 * hits) * STEP if hits else -1
    frames.append(run(MAC, 230, [f'muyu:{20 + f * STEP:.3f}'], {'MAC_MUYU': f'{100 + hits} {hits} {min(hits, 6)} {age:.3f} {15 * STEP:.3f}'})[0])
save('muyu', np.array(frames)); json.dump(index, open(out + '/index.json', 'w')); os.remove(tmp)
