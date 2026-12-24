#!/usr/bin/env python3
"""Fener Mahzeni (2.5D örnek) dokuları: piksel sanatı taş duvar ve döşeme.

Motorun kendi ürettiği içerik (motorla aynı lisans). Yalnız Python standart
kitaplığı; çıktı Son Fener'in sanatıyla aynı ölçekte: 16x16 sanat pikseli,
2x büyütülmüş 32x32 PNG. Bloklar "nearest" süzgeçle ve metre başına bir
tekrarla (uvScale = blok boyu) kaplanır.

    python3 tools/mahzen/gen_textures.py [klasör]
    (varsayılan: templates/mahzen25d/art)
"""
import os
import random
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT_OUT = os.path.join(ROOT, "templates", "mahzen25d", "art")
N = 16      # sanat pikseli
SCALE = 2


def hexc(s):
    s = s.lstrip("#")
    return [int(s[i:i + 2], 16) for i in (0, 2, 4)]


def shade(c, k):
    return [max(0, min(255, int(round(v * k)))) for v in c]


def write_png(path, rows):
    """rows: satır listesi (üstten), her satır [r, g, b] listesi."""
    big = []
    for row in rows:
        line = []
        for c in row:
            line += [c] * SCALE
        big += [line] * SCALE
    h, w = len(big), len(big[0])
    raw = b"".join(b"\x00" + bytes(v for c in line for v in (c[0], c[1], c[2], 255)) for line in big)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def wall(seed=11):
    """Yarım kaydırmalı taş tuğlalar: iki sıra, harç çizgileri, tuğla başına ton."""
    rng = random.Random(seed)
    base, mortar = hexc("#4a4658"), hexc("#26232e")
    rows = [[mortar] * N for _ in range(N)]
    for band in range(2):
        y0 = band * 8
        shift = 4 if band else 0
        for b in range(-1, 3):
            x0 = b * 8 + shift
            tone = rng.uniform(0.85, 1.12)
            for y in range(y0 + 1, y0 + 8):
                for x in range(x0 + 1, x0 + 8):
                    xx = x % N
                    k = tone * rng.uniform(0.94, 1.06)
                    if y == y0 + 1 or x == x0 + 1:
                        k *= 1.12          # üst ve sol kenar ışık alır
                    if y == y0 + 7 or x == x0 + 7:
                        k *= 0.82          # alt ve sağ kenar gölgede
                    rows[y][xx] = shade(base, k)
    for _ in range(5):                     # çatlak ve yosun lekeleri
        x, y = rng.randrange(N), rng.randrange(N)
        if rows[y][x] != mortar:
            rows[y][x] = shade(hexc("#3a4a3c"), rng.uniform(0.9, 1.1)) if rng.random() < 0.4 else shade(base, 0.7)
    return rows


def floor(seed=23):
    """Döşeme: dört yassı taş, ince derzler, birkaç çatlak."""
    rng = random.Random(seed)
    base, joint = hexc("#5a4e44"), hexc("#2e2723")
    rows = [[joint] * N for _ in range(N)]
    for ty in range(2):
        for tx in range(2):
            tone = rng.uniform(0.86, 1.1)
            for y in range(ty * 8 + 1, ty * 8 + 8):
                for x in range(tx * 8 + 1, tx * 8 + 8):
                    k = tone * rng.uniform(0.95, 1.05)
                    if y == ty * 8 + 1:
                        k *= 1.08
                    rows[y][x] = shade(base, k)
    for _ in range(2):                     # çatlaklar
        x, y = rng.randrange(1, N - 1), rng.randrange(1, N - 1)
        for _ in range(4):
            if rows[y][x] != joint:
                rows[y][x] = shade(base, 0.62)
            x = max(1, min(N - 2, x + rng.choice((-1, 0, 1))))
            y = max(1, min(N - 2, y + 1))
    return rows


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_OUT
    write_png(os.path.join(out, "tas_duvar.png"), wall())
    write_png(os.path.join(out, "tas_zemin.png"), floor())
    print(f"{out}: tas_duvar.png, tas_zemin.png ({N * SCALE}x{N * SCALE})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
