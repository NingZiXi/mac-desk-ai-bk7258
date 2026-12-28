#!/usr/bin/env python3
"""Makes the table of _percent() in ap/main/sense/battery.c from a real discharge.

Charge until it is full, pull the USB cable and leave the device alone until it switches itself off. Plug it in again,
send "ap_cmd lcd bat" and give this script the log: battery_curve.py out/serial.log
"""
import re, sys

mv = []
for line in open(sys.argv[1], encoding='utf8', errors='replace'):
    m = re.search(r'DISCHARGE (\d+):((?: \d+)+)', line)
    if m:
        if int(m[1]) == 0:
            mv = []                         # the last one in the log counts
        if int(m[1]) == len(mv):
            mv += map(int, m[2].split())
WHY = {0: 'power lost', 1: 'reboot', 2: 'watchdog', 3: 'button after deep sleep', 0x18: 'update', 0x19: 'switched itself off'}
marks = [i for i, v in enumerate(mv) if v <= 100]       # it started again: 1 + reason of CP, 1 + reason of AP
for i in marks[::2]:
    cp, ap = mv[i] - 1, (mv[i + 1] if i + 1 < len(mv) else 100) - 1
    print(f'started again after {i - sum(m < i for m in marks)} min: {WHY.get(cp, hex(cp))} / {WHY.get(ap, hex(ap))}')
mv = [v for v in mv if v > 100]
if len(mv) < 30:
    sys.exit(f'only {len(mv)} minutes, too short for a table')
if mv[0] < 4050 or mv[-1] > 3480:
    print(f'warning: from {mv[0]} to {mv[-1]} mV, that is not from full to empty')
low = [sorted(mv[max(0, i - 3):i + 4])[len(mv[max(0, i - 3):i + 4]) // 2] for i in range(len(mv))]     # without spikes
table, last = [], 0
for p in (0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100):
    v = max(low[round((100 - p) / 100 * (len(low) - 1))], last + 1)
    table.append(f'{{{v}, {p}}}')
    last = v
print(f'{len(mv) // 60} h {len(mv) % 60} min\n' + ', '.join(table))
