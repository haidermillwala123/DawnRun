"""Writes ArtSource/Generated/T_BloodSplat.png: a 512x512 RGBA blood splat (dark red, soft alpha). No dependencies.

Run: python3 Tools/make_blood_png.py
"""
import math
import os
import random
import struct
import zlib

N = 512
random.seed(7)
alpha = [[0.0] * N for _ in range(N)]


def blob(cx, cy, r, strength):
    x0, x1 = max(0, int(cx - r)), min(N, int(cx + r) + 1)
    y0, y1 = max(0, int(cy - r)), min(N, int(cy + r) + 1)
    for y in range(y0, y1):
        row = alpha[y]
        for x in range(x0, x1):
            d = math.hypot(x - cx, y - cy) / r
            if d < 1.0:
                row[x] = min(1.0, row[x] + strength * (1.0 - d * d) ** 0.6)


c = N / 2
blob(c, c, 105, 1.4)                              # main pool
for _ in range(14):                               # lobes
    a, d = random.uniform(0, 2 * math.pi), random.uniform(60, 120)
    blob(c + math.cos(a) * d, c + math.sin(a) * d, random.uniform(35, 70), 1.2)
for _ in range(6):                                # short smears out from the centre
    a = random.uniform(0, 2 * math.pi)
    for step in range(14):
        d = 100 + step * 4.0
        blob(c + math.cos(a) * d, c + math.sin(a) * d, max(4, 16 - step * 0.9), 0.7)
for _ in range(70):                               # droplets
    a, d = random.uniform(0, 2 * math.pi), random.uniform(130, 240)
    blob(c + math.cos(a) * d, c + math.sin(a) * d, random.uniform(3, 11), 1.5)

raw = bytearray()
for y in range(N):
    raw.append(0)  # PNG filter: none
    for x in range(N):
        a = alpha[y][x]
        a = 0.0 if a < 0.25 else min(1.0, (a - 0.25) / 0.35)  # crisp wet edge
        shade = 0.55 + 0.45 * min(1.0, alpha[y][x] / 2.0)    # darker where it pooled thickest
        raw += bytes((int(90 * shade), int(8 * shade), int(6 * shade), int(255 * a)))


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ArtSource", "Generated", "T_BloodSplat.png")
os.makedirs(os.path.dirname(out), exist_ok=True)
with open(out, "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
print("wrote", os.path.normpath(out))
