"""Makes the chime of the countdown and writes it as C (app/ap/main/ui/chime_mp3.c). Needs numpy and ffmpeg."""
import os, subprocess, tempfile, wave
import numpy as np

RATE = 16000
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "app", "ap", "main", "ui", "chime_mp3.c")


def bell(freq, start, total, gain):
    t = np.arange(int(total * RATE)) / RATE - start
    on = t >= 0
    t = np.where(on, t, 0)
    s = sum(a * np.sin(2 * np.pi * freq * k * t) * np.exp(-t * d) for k, a, d in ((1, 1, 3.5), (2, .45, 6), (3.01, .2, 10)))
    return gain * s * on * np.minimum(1, t / .004)


LEN = 1.6
x = sum(bell(f, s, LEN, 1) for f, s in ((783.99, .03), (1046.5, .2), (1318.5, .37), (1568, .54)))
x *= np.minimum(1, (LEN - np.arange(len(x)) / RATE) / .15)
x = (x / abs(x).max() * .7 * 32767).astype("<i2")
with tempfile.TemporaryDirectory() as d:
    wav, mp3 = os.path.join(d, "c.wav"), os.path.join(d, "c.mp3")
    with wave.open(wav, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE); w.writeframes(x.tobytes())
    subprocess.run(["ffmpeg", "-loglevel", "error", "-i", wav, "-c:a", "libmp3lame", "-b:a", "32k", "-write_xing", "0",
                    "-id3v2_version", "0", mp3], check=True)
    data = open(mp3, "rb").read()
with open(OUT, "w", newline="\n") as f:
    f.write("// made by scripts/gen_chime.py\n#include \"countdown.h\"\n\n")
    f.write(f"const uint32_t chime_mp3_len = {len(data)};\nconst uint8_t chime_mp3[] = {{\n")
    for i in range(0, len(data), 20):
        f.write("    " + ", ".join(str(b) for b in data[i:i + 20]) + ",\n")
    f.write("};\n")
print(len(data), "bytes")
