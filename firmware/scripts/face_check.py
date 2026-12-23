#!/usr/bin/env python3
"""Shows every picture of the face skin on the board, reads the frame buffer back and compares it with the
design page (ui-design/pix.src.html), cell by cell. Pictures go to out/faces_board.png.
  face_check.py [name:n ...]"""
import os, re, subprocess, sys, time
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__)); out = os.path.join(here, '..', 'out'); S = 115
F = "boot:39 idle:39 listen:39 think:39 talk:39 happy:39 sleep:39 off:2 wink:39 love:39 laugh:39 shock:39 shy:20 cool:39 sad:39 cry:39 angry:15 dizzy:39 pet:39 eat:12 ouchL:3 ouchR:3 "
D = "planet:10 fall:20 giant:39 hole:60 train:39 fish:70 garden:80 melt:60 blocks:55 snake:60 pong:50 clock:39 kaleido:39 ghost:39"
todo = sys.argv[1:] or (F + D).split()
log, cmd = os.path.join(out, 'serial.log'), os.path.join(out, 'serial_cmd.txt')

def send(c):
    while os.path.exists(cmd): time.sleep(.05)
    open(cmd + '.t', 'w').write(c + '\n'); os.replace(cmd + '.t', cmd)

def cells(e):
    for _ in range(3):
        name, n = e.split(':')
        send(f'ap_cmd lcd face {name} {n}'); time.sleep(1.6)
        pos = os.path.getsize(log); send('ap_cmd lcd cells')
        for _ in range(60):
            time.sleep(.1)
            rows = dict(re.findall(r'CELL (\d+) ([0-3?]{115})', open(log, 'rb').read()[pos:].decode('latin1')))
            if len(rows) == S: return ''.join(rows[str(y)] for y in range(S))
        print('retry', e, len(rows))
    return None

mon = subprocess.Popen([sys.executable, os.path.join(here, 'serial_monitor.py'), '--all'], stdout=subprocess.DEVNULL)
time.sleep(4)
try:
    send('ap_cmd lcd skin face'); time.sleep(1)
    got = [cells(e) for e in todo]
    send('ap_cmd lcd face none'); time.sleep(1)
finally:
    mon.kill()
ref = os.path.join(here, '..', 'tests', 'j.bin')
subprocess.run(['node', os.path.join(here, '..', 'tests', 'ref.js'), ref] + todo, check=True)
j = open(ref, 'rb').read()
pal = [(0, 0, 0), (243, 236, 219), (141, 135, 120), (255, 107, 94), (255, 0, 255)]
im = Image.new('RGB', (9 * 119, -(-len(todo) // 9) * 119), (90, 90, 90))
for i, (e, g) in enumerate(zip(todo, got)):
    if not g: print(f'{e:12s} NOT READ'); continue
    d = sum('0123'.find(a) != b for a, b in zip(g, j[i * S * S:]))
    print(f'{e:12s} {d:4d} cells differ' + ('   ' + str(g.count('?')) + ' unknown colours' if '?' in g else ''))
    t = Image.new('RGB', (S, S)); t.putdata([pal['0123?'.index(a)] for a in g]); im.paste(t, (i % 9 * 119 + 2, i // 9 * 119 + 2))
im.resize((im.width * 2, im.height * 2), 0).save(os.path.join(out, 'faces_board.png'))
