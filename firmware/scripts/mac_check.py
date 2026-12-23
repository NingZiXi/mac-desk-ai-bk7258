#!/usr/bin/env python3
"""Shows the pictures of the little Mac skin on the board, reads the frame buffer back and compares them with
the same pictures drawn on this PC (without clock, battery and speech). Pictures go to out/mac_board.png. Leaves the big face skin selected."""
import os, re, subprocess, sys, time
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__)); out = os.path.join(here, '..', 'out'); S = 230
todo = sys.argv[1:] or "boot:39 idle:39 listen:39 think:39 talk:20 happy:10 sleep:39 off:39 walk:20 droste:9 cascade:40 globe:50".split()
log, cmd = os.path.join(out, 'serial.log'), os.path.join(out, 'serial_cmd.txt')
exe, palf = os.path.join(here, '..', 'tests', 'mac_host.exe'), os.path.join(here, '..', 'tests', 'pal.bin')     # run mac_sheet.py first
subprocess.run([exe, palf], check=True); P = open(palf, 'rb').read(); P = [tuple(P[i:i + 3]) for i in range(0, len(P), 3)]
def c565(p): return (p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3
BAD = len(P); COL = {c565(p): i for i, p in reversed(list(enumerate(P)))}

def send(c):
    while os.path.exists(cmd): time.sleep(.05)
    open(cmd + '.t', 'w').write(c + '\n'); os.replace(cmd + '.t', cmd)

def grab():
    pos = os.path.getsize(log); send('ap_cmd lcd dump'); size = -1
    while True:                                 # until nothing more comes
        time.sleep(.8)
        if os.path.getsize(log) == size: break
        size = os.path.getsize(log)
    px = [bytearray(S) for _ in range(S)]
    for y, runs in re.findall(r'FB (\d+)((?: \d+:\d+:[0-9a-f]{4})+)', open(log, 'rb').read()[pos:].decode('latin1')):
        if int(y) % 2: continue
        for x, w, c in re.findall(r'(\d+):(\d+):(\w+)', runs):
            for i in range(int(x) // 2, (int(x) + int(w)) // 2): px[int(y) // 2][i] = COL.get(int(c, 16), BAD)
    return b''.join(px)

mon = subprocess.Popen([sys.executable, os.path.join(here, 'serial_monitor.py'), '--all'], stdout=subprocess.DEVNULL)
time.sleep(4)
try:
    send('ap_cmd lcd skin mac'); time.sleep(.5)
    got = []
    for e in todo:
        send('ap_cmd lcd face ' + e.replace(':', ' ')); time.sleep(1.6); got.append(bytes(map(max, grab(), grab())))      # the log may drop lines, so read twice
    send('ap_cmd lcd face none'); send('ap_cmd lcd skin face'); time.sleep(1)
finally:
    mon.kill()
test = os.path.join(here, '..', 'tests'); ref = os.path.join(test, 'm.bin')
subprocess.run([sys.executable, os.path.join(test, 'mac_sheet.py'), os.path.join(out, 'mac_pc.png'), '4'] + ['+' + e for e in todo], check=True)
j = open(ref, 'rb').read()
pal = P + [(255, 0, 255)]
im = Image.new('RGB', (4 * 234, -(-len(todo) // 4) * 234), (90, 90, 90))
for i, (e, g) in enumerate(zip(todo, got)):
    d = 0
    for y in range(35, S):                      # above: clock and battery; bubble: speech
        for x in range(S):
            if e[:4] == 'talk' and 44 < y < 116 and 24 < x < 206: continue
            r = j[i * S * S + y * S + x]
            d += e[:5] != 'sleep' and g[y * S + x] != COL[c565(P[r])]
    print(f'{e:12s} {d:4d} cells differ, {g.count(BAD)} unknown colours')
    t = Image.new('RGB', (S, S)); t.putdata([pal[a] for a in g]); im.paste(t, (i % 4 * 234 + 2, i // 4 * 234 + 2))
im.resize((im.width * 2, im.height * 2), 0).save(os.path.join(out, 'mac_board.png'))
