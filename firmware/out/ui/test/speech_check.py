#!/usr/bin/env python3
"""Replays the answers in out/serial.log through speech.c: when does the last letter of a sentence appear, against when it ended."""
import os, re, statistics as S, subprocess
here = os.path.dirname(os.path.abspath(__file__)); ui = os.path.join(here, '../../../app/ap/main/ui'); exe = os.path.join(here, 'speech_host.exe')
subprocess.run(['D:/MinGW/mingw64/bin/gcc', '-O2', '-Wall', '-Wextra', '-I', ui, '-o', exe, os.path.join(here, 'speech_host.c'), os.path.join(ui, 'speech.c')], check=True)
ev = []
for l in open(os.path.join(here, '../../serial.log'), 'rb').read().decode('utf8', 'replace').splitlines():
    m = re.search(r'ws:I\((\d+)\).*recv text:\{"type":"tts","state":"(\w+)"(?:,"text":"((?:[^"\\]|\\.)*)")?', l)
    if m and m[2] != 'sentence_end': ev.append((int(m[1]), m[2], m[3] or ''))
inp, want, first = [], [], True
for a, b in zip(ev, ev[1:]):
    if a[1] == 'start': first = True
    if a[1] == 'stop': inp.append(f's {a[0]}')
    if a[1] != 'sentence_start' or not a[2]: continue
    inp.append(f'a {a[0]} {int(first)} {a[2]}'); first = False
    d = b[0] - a[0]
    if b[1] in ('sentence_start', 'stop') and 400 < d < 15000 and len(a[2]) >= 4:
        inp.append(f'q {a[0]}'); inp += [f'q {a[0] + t}' for t in range(0, 15000, 40)]; want.append((d, len(a[2])))
out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, encoding='utf8').stdout.splitlines(); i = 0; new, old = [], []
for d, n in want:
    shown = [int(x.split(' ', 1)[0]) for x in out[i:i + 376]]; i += 376
    new.append(40 * next(k for k, v in enumerate(shown[1:]) if v == shown[-1]) - d); old.append(110 * n - d)
for name, e in (('before', old), ('now', new)):
    e.sort(); print(f'{name:7s} last letter against end of sentence, ms: median {S.median(e):.0f}, 10 % {e[len(e)//10]:.0f}, 90 % {e[len(e)*9//10]:.0f}  ({len(e)} sentences)')
