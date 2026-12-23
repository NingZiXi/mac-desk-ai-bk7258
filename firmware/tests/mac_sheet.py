#!/usr/bin/env python3
"""Contact sheet of little Mac pictures: mac_sheet.py out.png columns name:n ...  (or out.gif 1 name to see it move)"""
import os, subprocess, sys
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__)); ui = os.path.join(here, '../app/ap/main/ui'); N = 230
exe = os.path.join(here, 'mac_host.exe')
subprocess.run([os.environ.get('CC', 'gcc'), '-O2', '-Wall', '-Wno-missing-braces', '-I', ui, '-o', exe, os.path.join(here, 'mac_host.c')] +
               [os.path.join(ui, f) for f in ('mac_draw.c', 'face_draw.c', 'font_pix16.c', 'qr.c')] + ['-lm'], check=True)
out, cols, todo = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
gif = out.endswith('.gif')
if gif: todo = [f'+{t}:{n / 2}' for t in todo for n in range(0, 164)]
data = b''
for k in range(0, len(todo), 80):
    subprocess.run([exe, os.path.join(here, 'm.bin')] + todo[k:k + 80], check=True); data += open(os.path.join(here, 'm.bin'), 'rb').read()
subprocess.run([exe, os.path.join(here, 'pal.bin')], check=True); flat = list(open(os.path.join(here, 'pal.bin'), 'rb').read())
def pic(i):
    t = Image.frombytes('P', (N, N), data[i * N * N:(i + 1) * N * N]); t.putpalette(flat + [0] * (768 - len(flat))); return t
if gif:
    fr = [pic(i).resize((460, 460), 0) for i in range(len(todo))]; fr[0].save(out, save_all=True, append_images=fr[1:], duration=55, loop=0)
else:
    im = Image.new('RGB', (cols * (N + 4), -(-len(todo) // cols) * (N + 4)), (90, 90, 90))
    for i in range(len(todo)): im.paste(pic(i).convert('RGB'), (i % cols * (N + 4) + 2, i // cols * (N + 4) + 2))
    im.save(out)
