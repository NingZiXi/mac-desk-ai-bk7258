"""Turns the last `ap_cmd lcd micdump` in out/serial.log into out/mic.wav (what the server gets) and
out/mic_raw.wav (straight from the microphone)."""
import os, re, wave
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out')
text = open(os.path.join(OUT, 'serial.log'), encoding='utf-8', errors='replace').read()
text = text[text.rindex('PCM record'):]
for kind, name in ('PCM', 'mic'), ('RAW', 'mic_raw'):
    got = {int(n): h for n, h in re.findall(kind + r' (\d+) ([0-9a-f]{160})\b', text)}
    if not got:
        print(kind, 'missing'); continue
    x = np.zeros((max(got) + 1) * 40, np.int16)
    for n, h in got.items():
        x[n * 40:n * 40 + 40] = np.frombuffer(bytes.fromhex(h), '>i2')
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(x.tobytes())
    v = x - x.mean()
    print(f'{kind} {len(x) / 16000:.2f} s, {max(got) + 1 - len(got)} lines missing, offset {x.mean():.0f}, '
          f'rms {10 * np.log10(v.var() + 1):.1f} dB, peak {np.abs(v).max():.0f}')
