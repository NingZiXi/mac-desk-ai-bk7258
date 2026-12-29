#!/usr/bin/env python3
"""配乐和音效，全部由这个脚本算出来，没有用任何采样或现成音乐：python promo/tools/music.py promo/.work/music.wav
120 拍/分，时间点和 src/film.js 里的镜头一致。"""
import sys, wave
import numpy as np
SR, DUR = 48000, 60.0
rng = np.random.default_rng(7); mixL = np.zeros(int(SR * (DUR + 2))); mixR = mixL.copy(); echo = mixL.copy()
hz = lambda m: 440 * 2 ** ((m - 69) / 12)
def put(t, x, vol=1, pan=0, wet=0):
    i = int(t * SR); x = x[:max(0, len(mixL) - i)] * vol; mixL[i:i + len(x)] += x * min(1, 1 - pan); mixR[i:i + len(x)] += x * min(1, 1 + pan); echo[i:i + len(x)] += x * wet
def osc(f, dur, kind='p25', vib=0):      # f：频率，或每个采样点的频率
    n = int(dur * SR); f = np.broadcast_to(f, n) * (1 + vib * np.sin(np.arange(n) / SR * 2 * np.pi * 6)); ph = np.cumsum(f) / SR; k = np.zeros(n)
    if kind == 'tri': return 2 * np.abs(2 * (ph % 1) - 1) - 1
    if kind == 'sin': return np.sin(2 * np.pi * ph)
    d = {'p50': .5, 'p25': .25, 'p12': .125}[kind]; dt = f / SR      # 方波，边沿用 polyBLEP 去掉刺耳的混叠
    def blep(x): return np.where(x < dt, 2 * x / dt - (x / dt) ** 2 - 1, np.where(x > 1 - dt, ((x - 1) / dt) ** 2 + 2 * (x - 1) / dt + 1, 0))
    p = ph % 1; return np.where(p < d, 1., -1.) + blep(p) - blep((p - d) % 1) - (2 * d - 1)
def env(n, a=.004, d=.12, s=.45, r=.03):
    t = np.arange(n) / SR; T = n / SR; e = np.minimum(t / a, 1) * (s + (1 - s) * np.exp(-t / d)); return e * np.clip((T - t) / r, 0, 1)
def note(t, m, dur, kind='p25', vol=.12, pan=0, wet=.25, vib=0, s=.45, d=.12): x = osc(hz(m), dur, kind, vib); put(t, x * env(len(x), s=s, d=d), vol, pan, wet)
def slide(t, a, b, dur, kind='p25', vol=.12, wet=.2, pan=0, curve=1): n = int(dur * SR); x = osc(a * (b / a) ** (np.linspace(0, 1, n) ** curve), dur, kind); put(t, x * env(n, d=9, s=1, r=min(.05, dur / 2)), vol, pan, wet)
def noise(dur, lo=0, hi=20000): n = int(dur * SR); X = np.fft.rfft(rng.standard_normal(n)); f = np.fft.rfftfreq(n, 1 / SR); X[(f < lo) | (f > hi)] = 0; x = np.fft.irfft(X, n); return x / (np.abs(x).max() + 1e-9)
def kick(t, v=.5): n = int(.22 * SR); k = np.arange(n) / SR; put(t, np.sin(2 * np.pi * (48 * k + 115 * .028 * (1 - np.exp(-k / .028)))) * np.exp(-k / .085), v)
def snare(t, v=.2): x = noise(.16, 900, 9000); put(t, x * np.exp(-np.arange(len(x)) / SR / .05), v, wet=.12); slide(t, 260, 150, .07, 'tri', v * .9, 0)
def hat(t, v=.06, L=.03): x = noise(.12, 7000); put(t, x * np.exp(-np.arange(len(x)) / SR / L), v, .25)
def block(t, m=81, v=.35): n = int(.16 * SR); k = np.arange(n) / SR; put(t, (np.sin(2 * np.pi * hz(m) * k) + .45 * np.sin(2 * np.pi * hz(m) * 2.41 * k)) * np.exp(-k / .028), v, 0, .35)
def crash(t, v=.16, L=.4): x = noise(1.4, 3000); put(t, x * np.exp(-np.arange(len(x)) / SR / L), v, 0, .2)
def whoosh(t, dur, v=.12, up=True): x = noise(dur, 400, 6000); e = np.linspace(0, 1, len(x)); put(t, x * (e ** 2 if up else (1 - e) ** 2), v, 0, .1)
def pop(t, m=72, v=.1): slide(t, hz(m), hz(m + 12), .05, 'tri', v * 1.6, .2)
CH = {'C': (48, 60, 64, 67), 'Am': (45, 57, 60, 64), 'F': (41, 57, 60, 65), 'G': (43, 59, 62, 67), 'Em': (40, 59, 64, 67), 'Dm': (38, 57, 62, 65)}
def groove(t0, t1, prog, drums=1., bass=.2, arp=.05, kind='p12', up=12, phase=0):
    for i in range(round((t1 - t0) / .125)):
        t = t0 + i * .125; q = i + phase; c = CH[prog[(q // 16) % len(prog)]]
        if q % 2 == 0 and bass: note(t, c[0] + (12 if q % 8 in (4, 6) else 0), .2, 'tri', bass, wet=0, s=.7)
        if arp: note(t, c[1 + (0, 1, 2, 1)[q % 4]] + up, .1, kind, arp, .35 * (-1) ** q, .3)
        if drums:
            if q % 8 == 0 or q % 16 == 10: kick(t, .5 * drums)
            if q % 8 == 4: snare(t, .2 * drums)
            if q % 2 == 0: hat(t, (.075 if q % 4 == 2 else .04) * drums, .05 if q % 4 == 2 else .025)
def tune(t0, s, kind='p25', vol=.12, up=0, step=.25, vib=.004):     # "C5 . E5 - ..."：- 延长，. 空拍
    N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}; w = s.split(); i = 0
    while i < len(w):
        j = i + 1
        while j < len(w) and w[j] == '-': j += 1
        if w[i] not in '.-': note(t0 + i * step, 12 * (int(w[i][-1]) + 1) + N[w[i][0]] + up, (j - i) * step * .92, kind, vol, 0, .35, vib, s=.6)
        i = j
A = 'E5 G5 - C6 B5 G5 E5 - A5 - G5 E5 C5 D5 E5 - F5 A5 - C6 B5 A5 F5 - G5 - B5 D6 C6 B5 G5 -'
B = 'C5 E5 G5 E5 A5 - G5 - E5 G5 A5 C6 B5 - G5 - A5 F5 A5 C6 D6 - C6 -'

# 0–6 开机、睁眼、打招呼、后退
x = osc(60, .9, 'sin') + .5 * osc(120, .9, 'sin'); put(.4, x * np.exp(-np.arange(len(x)) / SR / .25), .15); slide(.55, 300, 5200, .5, 'tri', .06); pop(.4, 84, .12)
for t, m in ((1.2, 79), (1.32, 84), (1.95, 72), (3.05, 76), (3.25, 83)): pop(t, m)
for i, m in enumerate((60, 64, 67, 71, 72, 71, 67, 64)): note(3.45 + i * .18, m + 12, .5, 'tri', .07, (-1) ** i * .3, .5, s=.3)
note(4.15, 79, .16, 'p25', .14); note(4.32, 84, .4, 'p25', .14, vib=.006); whoosh(4.95, 1.05, .2); slide(5.0, 130, 1040, 1.0, 'p12', .05, curve=1.6)
for i in range(8): snare(5 + i * .125, .03 + i * .018)
# 6–11 转圈亮相
crash(6); groove(6, 11, ['C', 'Am', 'F', 'G'][0:3]); tune(6, ' '.join(A.split()[:20])); whoosh(6.05, .8, .1, False)
for t in (7.5, 8.25, 8.5): pop(t, 67, .08)
# 11–13 按键
groove(11, 12, ['Am'], drums=0, arp=0, bass=.16); hat(11.25); hat(11.75)
x = noise(.02, 1500, 9000); put(12.02, x, .5); slide(12.02, 420, 190, .05, 'tri', .4, .1); put(12.17, x[::-1], .25); note(12.28, 76, .12, 'p25', .1); note(12.42, 83, .3, 'p25', .1)
# 13–20 听、想、说
groove(13, 16.5, ['Am', 'F'], drums=.35, bass=.15, arp=.022)
for i in range(7): pop(13.5 + i * .11, 74 + (0, 3, 1, 5, 4, 7, 9)[i], .05)
for i in range(4): note(15.45 + i * .25, 88 + (i % 2) * 3, .06, 'p12', .05)
groove(16.5, 20, ['C', 'F'], drums=.55, bass=.17, arp=.03)
for i in range(24):
    if i not in (3, 9, 16): slide(16.6 + i * .11, *(rng.uniform(330, 520, 2)), .07, 'p25', .1, .1)
# 20–25 摸摸它
crash(20, .1); groove(20, 25, ['F', 'C', 'Dm'], drums=.7, arp=.035, kind='tri', up=24); tune(20, ' '.join(B.split()[:20]), 'tri', .19)
for t0 in (21.25, 23.1): n = int(.5 * SR); u = np.linspace(0, 1, n); x = osc(560 + 420 * np.sin(np.pi * u ** .7), .5, 'p25'); put(t0, x * np.sin(np.pi * u) ** .6, .12, 0, .3)     # 喵
# 25–29 晃
for i in range(14): t = 25.1 + i * .1667; slide(t, 200 + 260 * (i % 2), 460 - 260 * (i % 2), .16, 'p50', .06 * (1 - i / 18), .2, .5 * (-1) ** i); block(t, 57 + (i % 2) * 5, .16 * (1 - i / 18)); kick(t, .22 * (1 - i / 16)) if i % 3 == 0 else None
for k, m in enumerate((76, 75, 74, 73, 72, 67)): x = osc(hz(m) * (1 + .03 * np.sin(np.arange(int(.42 * SR)) / SR * 2 * np.pi * 4)), .42, 'tri'); put(26.9 + k * .33, x * env(len(x), s=.6), .17, .4 * (-1) ** k, .5)
# 29–30.5 没人理它
for i in range(6): block(29.05 + i * .25, 88 if i % 2 == 0 else 84, .12)
snare(30.25, .14); snare(30.375, .2)
# 30.5–39 自己玩
crash(30.5); groove(30.5, 37, ['C', 'Am', 'F', 'G'], arp=.045); tune(30.5, ' '.join(A.split()[:26]), vol=.13)
slide(30.72, 300, 1300, .09, 'p25', .1); block(30.82, 90, .2); slide(33.05, 160, 640, .55, 'tri', .16); x = noise(.12, 300, 6000); put(33.47, x * np.exp(-np.arange(len(x)) / SR / .03), .45, 0, .2)
crash(37); groove(37, 39, ['F'], arp=.05); tune(37, 'A5 C6 F6 C6 E6 - G6 -', vol=.13); whoosh(37, .7, .12, False)
# 39–43.5 海
for k in range(3): x = noise(2.2, 150, 1800); u = np.linspace(0, 1, len(x)); put(38.9 + k * 1.45, x * np.sin(np.pi * u) ** 2, .13, (-1) ** k * .4)
for i in range(18): c = CH[('F', 'C', 'Dm')[i // 6]]; note(39 + i * .25, c[1 + (0, 1, 2, 1, 2, 0)[i % 6]] + 12, .7, 'tri', .1, .4 * (-1) ** i, .55, s=.3); note(39 + i * .25, c[0], .7, 'sin', .22, wet=0, s=.8, d=1) if i % 6 == 0 else None
slide(39.0, 220, 440, .25, 'p12', .06); tune(40.5, 'E6 - D6 - C6 - A5 - G5 - - -', 'tri', .1)
# 43.5–48 木鱼
for i in range(9): kick(43.5 + i * .5, .3); hat(43.75 + i * .5, .06)
for i in range(8): t = 44 + i * .5; block(t, 69, .6); block(t, 62, .3); m = (72, 74, 76, 79, 81, 84, 86, 88)[i]; note(t + .06, m, .07, 'p25', .08); note(t + .13, m + 7, .2, 'p25', .08, wet=.4)
for i, m in enumerate((72, 76, 79, 84)): note(47.62 + i * .08, m, .3, 'p25', .09, wet=.4)
# 48–54.5 拆开
whoosh(48.1, .5, .16); crash(48.25, .12); groove(48.5, 50.5, ['Am'], drums=.0, bass=.18, arp=.04); groove(50.5, 53.5, ['F', 'G'], drums=.7, bass=.2, arp=.045)
for i, t in enumerate((49.5, 50, 50.5)): note(t, 69 + i * 3, .35, 'p50', .09, wet=.4); block(t, 74 + i * 3, .22)
for m in (65, 69, 72, 77): note(51.5, m, 1.0, 'p25', .06, wet=.4)
for i in range(8): snare(53.5 + i * .125, .05 + i * .02); note(53.5 + i * .125, 67 + (0, 2, 4, 7, 9, 12, 14, 16)[i], .1, 'p25', .08)
whoosh(53.7, .55, .2); block(54.25, 50, .5); kick(54.25, .5)
# 54.5–60 片尾
crash(54.5, .2, .6); groove(54.5, 58.5, ['C', 'F'], arp=.045); tune(54.5, 'E5 G5 - C6 D6 - E6 - F6 E6 C6 A5 G5 - C6 -', vol=.13); pop(55.95, 91, .14); note(56.0, 96, .3, 'tri', .1, wet=.5)
for m in (48, 60, 64, 67, 72): note(58.5, m, .9, 'tri', .1, wet=.4, s=.5, d=.4)
slide(58.9, 3200, 90, .45, 'tri', .13, curve=.7); pop(59.35, 60, .1)

for k, (d, g) in enumerate(((.1875, .42), (.375, .26), (.5625, .15), (.75, .08))):      # 回声
    n = int(d * SR); (mixL if k % 2 == 0 else mixR)[n:] += echo[:-n] * g; (mixR if k % 2 == 0 else mixL)[n:] += echo[:-n] * g * .4
y = np.stack([mixL, mixR])[:, :int(SR * DUR)]; y -= y.mean(1, keepdims=True); y = np.tanh(y / np.percentile(np.abs(y), 99.7) * .8); y[:, -int(.3 * SR):] *= np.linspace(1, 0, int(.3 * SR)); y *= .89 / np.abs(y).max()
with wave.open(sys.argv[1], 'wb') as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((y.T * 32767).astype('<i2').tobytes())
