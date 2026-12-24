#!/usr/bin/env python3
"""Doğa sahnesini üretir: göl kıyısı, ormanlı tepeler ve karlı dağlar.

    python3 tools/make_nature_scene.py templates/kristal3d

Çıktı (verilen proje klasörüne):
  Models/Doga/*.glb  arazi, çam (3), yapraklı ağaç (2), çalı (2), kaya (3), ot, çiçek
  Doga.json          sahne: modeller araziye göre yerleşir; ortam ayarları (fiziksel
                     gök, sis + hacimsel ışık, otomatik pozlama, bloom, TAA, ekran
                     yansımaları, kademeli gölge, ortam gölgesi)

Bağımlılık yok (yalnız Python 3). Deterministiktir: aynı tohumla aynı dosyalar.
Modeller glTF 2.0 (.glb): köşe konumu, normali ve rengi (COLOR_0, doğrusal). Motor
köşe rengini doğrusal 8 bit tutar: her modelin renkleri en parlak kanalı 1'e
yaklaşacak kadar büyütülür, malzemenin baseColorFactor'ı aynı oranda küçültür
(koyu yapraklarda kademelenme olmasın).
"""
import array
import json
import math
import os
import random
import struct
import sys

# ── Gürültü ────────────────────────────────────────────────────────────────────


class Noise:
    def __init__(self, seed):
        r = random.Random(seed)
        p = list(range(256))
        r.shuffle(p)
        self.p = p + p
        self.g2 = []
        for _ in range(256):
            a = r.random() * 2.0 * math.pi
            self.g2.append((math.cos(a), math.sin(a)))
        self.g3 = []
        while len(self.g3) < 256:
            v = (r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))
            length = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
            if 0.1 < length <= 1.0:
                self.g3.append((v[0] / length, v[1] / length, v[2] / length))

    def n2(self, x, y):
        xi, yi = math.floor(x), math.floor(y)
        xf, yf = x - xi, y - yi
        x0, y0 = int(xi) & 255, int(yi) & 255
        x1, y1 = (x0 + 1) & 255, (y0 + 1) & 255
        p, g = self.p, self.g2
        u = xf * xf * xf * (xf * (xf * 6 - 15) + 10)
        v = yf * yf * yf * (yf * (yf * 6 - 15) + 10)
        a = g[p[p[x0] + y0]]
        b = g[p[p[x1] + y0]]
        c = g[p[p[x0] + y1]]
        d = g[p[p[x1] + y1]]
        n00 = a[0] * xf + a[1] * yf
        n10 = b[0] * (xf - 1) + b[1] * yf
        n01 = c[0] * xf + c[1] * (yf - 1)
        n11 = d[0] * (xf - 1) + d[1] * (yf - 1)
        nx0 = n00 + u * (n10 - n00)
        nx1 = n01 + u * (n11 - n01)
        return nx0 + v * (nx1 - nx0)

    def n3(self, x, y, z):
        xi, yi, zi = math.floor(x), math.floor(y), math.floor(z)
        xf, yf, zf = x - xi, y - yi, z - zi
        X, Y, Z = int(xi) & 255, int(yi) & 255, int(zi) & 255
        p, g = self.p, self.g3
        u = xf * xf * xf * (xf * (xf * 6 - 15) + 10)
        v = yf * yf * yf * (yf * (yf * 6 - 15) + 10)
        w = zf * zf * zf * (zf * (zf * 6 - 15) + 10)

        def gr(ix, iy, iz, dx, dy, dz):
            q = g[p[p[p[ix & 255] + (iy & 255)] + (iz & 255)]]
            return q[0] * dx + q[1] * dy + q[2] * dz

        x00 = gr(X, Y, Z, xf, yf, zf) + u * (gr(X + 1, Y, Z, xf - 1, yf, zf) - gr(X, Y, Z, xf, yf, zf))
        x10 = gr(X, Y + 1, Z, xf, yf - 1, zf) + u * (gr(X + 1, Y + 1, Z, xf - 1, yf - 1, zf) - gr(X, Y + 1, Z, xf, yf - 1, zf))
        x01 = gr(X, Y, Z + 1, xf, yf, zf - 1) + u * (gr(X + 1, Y, Z + 1, xf - 1, yf, zf - 1) - gr(X, Y, Z + 1, xf, yf, zf - 1))
        x11 = gr(X, Y + 1, Z + 1, xf, yf - 1, zf - 1) + u * (
            gr(X + 1, Y + 1, Z + 1, xf - 1, yf - 1, zf - 1) - gr(X, Y + 1, Z + 1, xf, yf - 1, zf - 1))
        y0 = x00 + v * (x10 - x00)
        y1 = x01 + v * (x11 - x01)
        return y0 + w * (y1 - y0)

    def fbm2(self, x, y, octaves):
        s, amp, norm = 0.0, 1.0, 0.0
        for _ in range(octaves):
            s += amp * self.n2(x, y)
            norm += amp
            x, y, amp = x * 2.03 + 17.1, y * 2.03 - 9.7, amp * 0.5
        return s / norm

    def fbm3(self, x, y, z, octaves):
        s, amp, norm = 0.0, 1.0, 0.0
        for _ in range(octaves):
            s += amp * self.n3(x, y, z)
            norm += amp
            x, y, z, amp = x * 2.07 + 5.3, y * 2.07 - 3.1, z * 2.07 + 8.9, amp * 0.5
        return s / norm

    def ridged2(self, x, y, octaves):
        s, amp, weight = 0.0, 0.55, 1.0
        for _ in range(octaves):
            v = max(1.0 - abs(self.n2(x, y)) * 1.45, 0.0)
            v = v * v * weight
            weight = min(max(v * 2.0, 0.0), 1.0)
            s += v * amp
            x, y, amp = x * 2.11 + 3.7, y * 2.11 - 6.1, amp * 0.5
        return s


def smoothstep(e0, e1, x):
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(len(a)))


def scale3(c, k):
    return (c[0] * k, c[1] * k, c[2] * k)


def srgb(c):
    """sRGB (0..1) → doğrusal."""
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)


def normalize(v):
    length = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    return (v[0] / length, v[1] / length, v[2] / length) if length > 1e-12 else (0.0, 1.0, 0.0)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


NOISE = Noise(20261215)

# ── Mesh ve glTF ───────────────────────────────────────────────────────────────


class Mesh:
    """Konum, normal (yoksa yüzlerden), doğrusal renk, üçgen listesi."""

    def __init__(self):
        self.p, self.n, self.c, self.i = [], [], [], []

    def vert(self, p, c, n=None):
        self.p.append(p)
        self.c.append(c)
        self.n.append(n)
        return len(self.p) - 1

    def tri(self, a, b, c):
        self.i += [a, b, c]

    def smooth_normals(self, first=0, bend=None):
        """first'ten itibaren normali olmayan köşelere yüz normallerinin toplamı;
        bend(p, n) verilirse normal ona göre bükülür (yapraklarda dışa doğru)."""
        acc = {}
        for t in range(0, len(self.i), 3):
            a, b, c = self.i[t], self.i[t + 1], self.i[t + 2]
            if max(a, b, c) < first:
                continue
            fn = cross(sub(self.p[b], self.p[a]), sub(self.p[c], self.p[a]))
            for k in (a, b, c):
                if k >= first and self.n[k] is None:
                    s = acc.get(k, (0.0, 0.0, 0.0))
                    acc[k] = add(s, fn)
        for k in range(first, len(self.p)):
            if self.n[k] is None:
                n = normalize(acc.get(k, (0.0, 1.0, 0.0)))
                self.n[k] = normalize(bend(self.p[k], n)) if bend else n


def write_glb(path, name, parts):
    """parts: [(Mesh, roughness, doubleSided)] → tek düğümlü, çok primitifli glb."""
    bin_data = bytearray()
    views, accessors, primitives, materials = [], [], [], []

    def view(data, target=None):
        while len(bin_data) % 4:
            bin_data.append(0)
        views.append({"buffer": 0, "byteOffset": len(bin_data), "byteLength": len(data)})
        if target:
            views[-1]["target"] = target
        bin_data.extend(data)
        return len(views) - 1

    for mesh, roughness, double in parts:
        if not mesh.i:
            continue
        mesh.smooth_normals()
        peak = max(max(c[:3]) for c in mesh.c)
        boost = min(0.999 / max(peak, 1e-6), 16.0)
        pos = array.array("f", [v for p in mesh.p for v in p])
        nrm = array.array("f", [v for n in mesh.n for v in n])
        col = array.array("B")
        for c in mesh.c:
            col.extend([max(0, min(255, int(round(c[k] * boost * 255.0)))) for k in range(3)] + [255])
        n = len(mesh.p)
        idx = array.array("H" if n <= 65536 else "I", mesh.i)
        lo = [min(p[k] for p in mesh.p) for k in range(3)]
        hi = [max(p[k] for p in mesh.p) for k in range(3)]
        a0 = len(accessors)
        accessors.append({"bufferView": view(pos.tobytes(), 34962), "componentType": 5126, "count": n,
                          "type": "VEC3", "min": lo, "max": hi})
        accessors.append({"bufferView": view(nrm.tobytes(), 34962), "componentType": 5126, "count": n, "type": "VEC3"})
        accessors.append({"bufferView": view(col.tobytes(), 34962), "componentType": 5121, "normalized": True,
                          "count": n, "type": "VEC4"})
        accessors.append({"bufferView": view(idx.tobytes(), 34963), "componentType": 5123 if n <= 65536 else 5125,
                          "count": len(mesh.i), "type": "SCALAR"})
        k = 1.0 / boost
        materials.append({"name": f"{name}{len(materials) + 1}",
                          "pbrMetallicRoughness": {"baseColorFactor": [k, k, k, 1.0], "metallicFactor": 0.0,
                                                   "roughnessFactor": roughness},
                          "doubleSided": double})
        primitives.append({"attributes": {"POSITION": a0, "NORMAL": a0 + 1, "COLOR_0": a0 + 2},
                           "indices": a0 + 3, "material": len(materials) - 1, "mode": 4})
    while len(bin_data) % 4:
        bin_data.append(0)
    doc = {"asset": {"version": "2.0", "generator": "CrowEngine tools/make_nature_scene.py"},
           "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": name, "mesh": 0}],
           "meshes": [{"name": name, "primitives": primitives}], "materials": materials,
           "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(bin_data)}]}
    js = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    out = bytearray(b"glTF" + struct.pack("<II", 2, 12 + 8 + len(js) + 8 + len(bin_data)))
    out += struct.pack("<I", len(js)) + b"JSON" + js
    out += struct.pack("<I", len(bin_data)) + b"BIN\x00" + bin_data
    with open(path, "wb") as f:
        f.write(out)
    tris = sum(len(m.i) // 3 for m, _, _ in parts)
    verts = sum(len(m.p) for m, _, _ in parts)
    print(f"  {os.path.basename(path)}: {verts} köşe, {tris} üçgen, {len(out) // 1024} KiB")


# ── Arazi ──────────────────────────────────────────────────────────────────────

LAKE = (0.0, -62.0)        # gölün merkezi (x, z)
LAKE_R = (85.0, 50.0)      # yarıçaplar
N = NOISE


def height(x, z):
    dx, dz = (x - LAKE[0]) / LAKE_R[0], (z - LAKE[1]) / LAKE_R[1]
    d = math.sqrt(dx * dx + dz * dz) + 0.10 * N.fbm2(x / 30.0 + 5.0, z / 30.0 - 3.0, 3)
    meadow = 1.0 + 1.1 * (N.fbm2(x / 55.0 + 11.0, z / 55.0 + 7.0, 3) + 0.3)
    basin = smoothstep(1.02, 0.62, d)
    h = meadow * (1.0 - basin) - 3.5 * basin
    r = math.hypot(x - LAKE[0], z - LAKE[1])
    hills = (N.fbm2(x / 120.0 + 3.0, z / 120.0 - 5.0, 4) * 0.8 + 0.55) * 34.0 * smoothstep(80.0, 230.0, r)
    mountains = N.ridged2(x / 330.0 + 7.3, z / 330.0 + 1.1, 6) * 230.0 * smoothstep(230.0, 560.0, r)
    return h + max(hills, 0.0) + mountains + 0.3 * N.fbm2(x / 6.0, z / 6.0, 2)


def forest(x, z):
    """0..1 orman yoğunluğu (lekeler)."""
    return smoothstep(-0.05, 0.25, N.fbm2(x / 95.0 - 2.0, z / 95.0 + 4.0, 3) + 0.12)


C_LUSH, C_DRY = srgb((0.23, 0.37, 0.11)), srgb((0.44, 0.46, 0.21))
C_CANOPY, C_SAND, C_MUD = srgb((0.12, 0.20, 0.09)), srgb((0.56, 0.50, 0.37)), srgb((0.24, 0.20, 0.14))
C_BED, C_ROCK, C_SNOW = srgb((0.12, 0.11, 0.09)), srgb((0.46, 0.44, 0.41)), srgb((0.93, 0.95, 0.98))


def terrain_color(x, z, h, ny):
    slope = 1.0 - ny
    n1 = N.fbm2(x / 23.0, z / 23.0, 2)
    n2 = N.fbm2(x / 4.5 + 40.0, z / 4.5, 2)
    n3 = N.fbm2(x / 11.0 - 7.0, z / 11.0 + 3.0, 2)
    col = mix(C_LUSH, C_DRY, 0.8 * smoothstep(0.1, 0.55, n1))
    col = scale3(col, (0.8 + 0.4 * (n2 + 0.5)) * (0.78 + 0.3 * smoothstep(-0.3, 0.3, n3)))
    # Ormanlı yerde zemin taç yaprakların koyu yeşili (uzaktan sık orman).
    col = mix(col, C_CANOPY, 0.85 * forest(x, z) * smoothstep(1.5, 4.0, h) * (1.0 - smoothstep(60.0, 90.0, h)))
    shore = smoothstep(0.9, 0.15, h)
    col = mix(col, C_MUD if h < 0.35 else C_SAND, shore)
    if h < -0.4:
        col = C_BED
    rock = smoothstep(0.22, 0.42, slope + 0.08 * n2)
    col = mix(col, scale3(C_ROCK, 0.8 + 0.4 * (n1 + 0.5)), rock)
    snow = smoothstep(105.0, 140.0, h + 18.0 * n1) * (1.0 - smoothstep(0.35, 0.6, slope))
    return mix(col, C_SNOW, snow)


def terrain(count=256, extent=900.0, z_center=-30.0):
    m = Mesh()
    a = 0.12

    def axis(u):   # merkezde sık (~0,9 m), kenarda seyrek (~20 m)
        return extent * (a * u + (1.0 - a) * u * u * u)

    us = [-1.0 + 2.0 * k / (count - 1) for k in range(count)]
    xs = [axis(u) for u in us]
    zs = [z_center + axis(u) for u in us]
    hs = [[height(x, z) for x in xs] for z in zs]
    for j, z in enumerate(zs):
        for i, x in enumerate(xs):
            i0, i1 = max(i - 1, 0), min(i + 1, count - 1)
            j0, j1 = max(j - 1, 0), min(j + 1, count - 1)
            dhdx = (hs[j][i1] - hs[j][i0]) / (xs[i1] - xs[i0])
            dhdz = (hs[j1][i] - hs[j0][i]) / (zs[j1] - zs[j0])
            n = normalize((-dhdx, 1.0, -dhdz))
            m.vert((x, hs[j][i], z), terrain_color(x, z, hs[j][i], n[1]), n)
    for j in range(count - 1):
        for i in range(count - 1):
            k = j * count + i
            # Köşegen yüksek farkın tersine (sırtlar düzgün).
            if abs(hs[j][i] - hs[j + 1][i + 1]) < abs(hs[j][i + 1] - hs[j + 1][i]):
                m.tri(k, k + count, k + count + 1)
                m.tri(k, k + count + 1, k + 1)
            else:
                m.tri(k, k + count, k + 1)
                m.tri(k + 1, k + count, k + count + 1)
    return m


# ── Bitkiler ve kayalar ────────────────────────────────────────────────────────


def tapered(m, base, top, r0, r1, segs, color, rng, jitter=0.0):
    """Konik silindir (kabuk): yan yüzler; renk boyuna göre hafif değişir."""
    axis = normalize(sub(top, base))
    side = normalize(cross(axis, (0.0, 0.0, 1.0) if abs(axis[1]) > 0.9 else (0.0, 1.0, 0.0)))
    other = cross(axis, side)
    rings = []
    for k, (c, r) in enumerate(((base, r0), (top, r1))):
        ring = []
        for s in range(segs):
            ang = 2.0 * math.pi * s / segs
            rr = r * (1.0 + rng.uniform(-jitter, jitter))
            off = add(scale3(side, math.cos(ang) * rr), scale3(other, math.sin(ang) * rr))
            p = add(c, off)
            shade = 0.75 + 0.25 * k + rng.uniform(-0.08, 0.08)
            ring.append(m.vert(p, scale3(color, shade), normalize(off)))
        rings.append(ring)
    for s in range(segs):
        a, b = rings[0][s], rings[0][(s + 1) % segs]
        c, d = rings[1][s], rings[1][(s + 1) % segs]
        m.tri(a, b, c)   # dışa bakan yüzler (saat yönünün tersi)
        m.tri(b, d, c)


def icosphere(subdiv):
    t = (1.0 + math.sqrt(5.0)) / 2.0
    verts = [normalize(v) for v in [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t),
                                    (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2),
             (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11),
             (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(subdiv):
        cache, nf = {}, []

        def mid(a, b):
            key = (a, b) if a < b else (b, a)
            if key not in cache:
                cache[key] = len(verts)
                verts.append(normalize(scale3(add(verts[a], verts[b]), 0.5)))
            return cache[key]

        for a, b, c in faces:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = nf
    return verts, faces


ICO2 = icosphere(2)
ICO3 = icosphere(3)


def blob(m, center, radius, color_fn, seed, squash=0.85, amount=0.28, ico=ICO2, outward=0.9, freq=1.7):
    """Gürültüyle şişirilmiş küre (yaprak kümesi / çalı); normaller dışa bükülür."""
    verts, faces = ico
    first = len(m.p)
    for v in verts:
        d = 1.0 + amount * N.fbm3(v[0] * freq + seed, v[1] * freq - seed, v[2] * freq + 0.5 * seed, 3) * 1.6
        p = (center[0] + v[0] * radius * d, center[1] + v[1] * radius * d * squash, center[2] + v[2] * radius * d)
        m.vert(p, color_fn(p, v))
    for a, b, c in faces:
        m.tri(first + a, first + b, first + c)

    def bend(p, n):
        out = normalize(sub(p, center))
        return add(n, scale3(out, outward))

    m.smooth_normals(first, bend)


def conifer(seed, height_m):
    rng = random.Random(seed)
    m = Mesh()
    bark = srgb((0.30, 0.22, 0.16))
    tapered(m, (0.0, -0.3, 0.0), (0.0, height_m * 0.8, 0.0), height_m * 0.024, height_m * 0.006, 8, bark, rng)
    tiers = rng.randint(9, 11)
    tint = srgb((rng.uniform(0.08, 0.11), rng.uniform(0.17, 0.21), rng.uniform(0.09, 0.11)))
    for t in range(tiers):
        f = t / (tiers - 1)
        y0 = height_m * (0.16 + 0.74 * f)
        radius = height_m * 0.24 * (1.0 - f) ** 0.85 + height_m * 0.03
        tier_h = height_m * (0.2 - 0.09 * f)
        k = 11
        rot = rng.uniform(0.0, 2.0 * math.pi)
        lift = 0.85 + 0.3 * f + rng.uniform(-0.05, 0.05)
        cx, cz = rng.uniform(-0.02, 0.02) * height_m, rng.uniform(-0.02, 0.02) * height_m
        apex_p = (cx, y0 + tier_h, cz)

        def col(rel, under=False):
            c = scale3(tint, lift * (0.55 + 0.45 * rel) * rng.uniform(0.9, 1.1))
            return scale3(c, 0.55) if under else c

        apex = m.vert(apex_p, col(0.3))
        outer, middle = [], []
        for j in range(2 * k):
            ang = rot + math.pi * j / k
            tip = j % 2 == 0
            rr = radius * (1.0 if tip else 0.6) * rng.uniform(0.86, 1.12)
            yy = y0 - (0.14 * radius if tip else 0.02 * radius) + rng.uniform(-0.04, 0.04) * radius
            p = (cx + rr * math.cos(ang), yy, cz + rr * math.sin(ang))
            outer.append(m.vert(p, col(1.0 if tip else 0.7)))
            q = (cx + 0.55 * rr * math.cos(ang), y0 + 0.5 * tier_h + 0.06 * radius, cz + 0.55 * rr * math.sin(ang))
            middle.append(m.vert(q, col(0.6)))
        under = m.vert((cx, y0 + 0.08 * tier_h, cz), col(0.0, True))
        n = 2 * k
        for j in range(n):
            a, b = j, (j + 1) % n
            m.tri(apex, middle[b], middle[a])
            m.tri(middle[a], middle[b], outer[a])
            m.tri(middle[b], outer[b], outer[a])
            m.tri(under, outer[a], outer[b])
        first = apex

        def bend(p, nrm, c=(cx, y0 + tier_h * 0.35, cz)):
            out = normalize((p[0] - c[0], 0.35 * (p[1] - c[1]) + 0.25, p[2] - c[2]))
            return add(nrm, scale3(out, 1.2))

        m.smooth_normals(first, bend)
    return m


def broadleaf(seed, height_m):
    rng = random.Random(seed)
    wood, leaves = Mesh(), Mesh()
    bark = srgb((0.34, 0.28, 0.22))
    trunk_top = (rng.uniform(-0.3, 0.3), height_m * 0.5, rng.uniform(-0.3, 0.3))
    tapered(wood, (0.0, -0.3, 0.0), trunk_top, height_m * 0.04, height_m * 0.025, 9, bark, rng, 0.08)
    leaf_a, leaf_b = srgb((0.20, 0.33, 0.10)), srgb((0.33, 0.45, 0.14))
    canopy_c = (trunk_top[0], height_m * 0.68, trunk_top[2])
    ends = [(trunk_top[0], height_m * 0.8, trunk_top[2])]
    for b in range(rng.randint(4, 6)):
        ang = rng.uniform(0.0, 2.0 * math.pi)
        length = height_m * rng.uniform(0.22, 0.34)
        up = rng.uniform(0.45, 0.85)
        end = (trunk_top[0] + math.cos(ang) * length * (1.0 - up * 0.5),
               trunk_top[1] + length * up, trunk_top[2] + math.sin(ang) * length * (1.0 - up * 0.5))
        start = (trunk_top[0], trunk_top[1] - rng.uniform(0.0, 0.15) * height_m, trunk_top[2])
        tapered(wood, start, end, height_m * 0.018, height_m * 0.008, 6, bark, rng)
        ends.append(end)
    canopy_r = height_m * 0.36

    def leaf_color(p, v):
        rel = (p[1] - (canopy_c[1] - canopy_r * 0.8)) / (canopy_r * 1.8)
        shade = 0.45 + 0.55 * min(max(rel, 0.0), 1.0)
        # Tacın içine bakan yaprak koyu (dolaylı ışık az): kümenin yönü ↔ tacın merkezinden yön.
        outer = dot(normalize(sub(p, canopy_c)), v)
        shade *= 0.55 + 0.45 * smoothstep(-0.4, 0.6, outer)
        tone = 0.5 + 0.5 * N.fbm3(p[0] * 0.9 + seed, p[1] * 0.9, p[2] * 0.9, 2)
        return scale3(mix(leaf_a, leaf_b, tone), shade * rng.uniform(0.9, 1.1))

    for e in ends:
        for _ in range(3):
            c = (e[0] + rng.uniform(-1.1, 1.1), e[1] + rng.uniform(-0.6, 0.9), e[2] + rng.uniform(-1.1, 1.1))
            blob(leaves, c, height_m * rng.uniform(0.1, 0.15), leaf_color, rng.uniform(0, 50), amount=0.45,
                 outward=1.3, freq=2.8)
    for _ in range(3):
        c = (canopy_c[0] + rng.uniform(-1.0, 1.0), canopy_c[1] + rng.uniform(0.2, 1.4), canopy_c[2] + rng.uniform(-1.0, 1.0))
        blob(leaves, c, height_m * rng.uniform(0.14, 0.18), leaf_color, rng.uniform(0, 50), amount=0.42, freq=2.6)
    return wood, leaves


def bush(seed):
    rng = random.Random(seed)
    m = Mesh()
    a, b = srgb((0.16, 0.27, 0.09)), srgb((0.27, 0.36, 0.12))

    def color(p, v):
        shade = 0.45 + 0.55 * min(max(p[1] / 1.0, 0.0), 1.0)
        return scale3(mix(a, b, rng.random() * 0.6 + 0.2), shade)

    for _ in range(rng.randint(4, 6)):
        r = rng.uniform(0.35, 0.7)
        c = (rng.uniform(-0.6, 0.6), r * 0.75, rng.uniform(-0.6, 0.6))
        blob(m, c, r, color, rng.uniform(0, 50), squash=0.8, outward=1.0)
    return m


def rock(seed):
    rng = random.Random(seed)
    m = Mesh()
    verts, faces = ICO3
    sx, sy, sz = rng.uniform(0.9, 1.3), rng.uniform(0.55, 0.8), rng.uniform(0.8, 1.1)
    base, moss = srgb((0.47, 0.45, 0.42)), srgb((0.30, 0.37, 0.15))
    disp = []
    for v in verts:
        n = N.fbm3(v[0] * 1.3 + seed, v[1] * 1.3, v[2] * 1.3 - seed, 4)
        ridge = abs(N.n3(v[0] * 2.6 - seed, v[1] * 2.6, v[2] * 2.6 + seed))
        d = 1.0 + 0.32 * n - 0.18 * ridge
        y = v[1] * d * sy
        if y < -0.25:
            y = -0.25 + (y + 0.25) * 0.3
        disp.append(((v[0] * d * sx, y, v[2] * d * sz), d))
    first = len(m.p)
    for (p, d) in disp:
        m.vert(p, base)
    for a, b, c in faces:
        m.tri(first + a, first + b, first + c)
    m.smooth_normals(first)
    for k, (p, d) in enumerate(disp):
        nrm = m.n[first + k]
        tone = 0.75 + 0.5 * (N.fbm3(p[0] * 3.0 + seed, p[1] * 3.0, p[2] * 3.0, 2) + 0.5)
        crevice = 0.55 + 0.45 * smoothstep(0.82, 1.12, d)
        bottom = 0.6 + 0.4 * smoothstep(-0.25, 0.2, p[1])
        c = scale3(base, tone * crevice * bottom)
        mossy = smoothstep(0.5, 0.85, nrm[1] + 0.25 * N.fbm3(p[0] * 2.0, p[1] * 2.0 + seed, p[2] * 2.0, 2))
        m.c[first + k] = mix(c, scale3(moss, tone * crevice), mossy * 0.85)
    return m


def grass_tuft(seed, flowers=False):
    rng = random.Random(seed)
    m = Mesh()
    root, tip = srgb((0.09, 0.17, 0.04)), srgb((0.33, 0.47, 0.15))
    stems = []
    for _ in range(30):
        bx, bz = rng.uniform(-0.24, 0.24), rng.uniform(-0.24, 0.24)
        h = rng.uniform(0.22, 0.5)
        w = rng.uniform(0.022, 0.04)
        face = rng.uniform(0.0, 2.0 * math.pi)
        lean = normalize((bx + rng.uniform(-0.15, 0.15), 0.0, bz + rng.uniform(-0.15, 0.15)))
        bend = rng.uniform(0.06, 0.2)
        dirx, dirz = math.cos(face), math.sin(face)
        tone = rng.uniform(0.75, 1.15)
        pts = []
        for s in range(4):
            t = s / 3.0
            off = bend * t * t
            cx, cy, cz = bx + lean[0] * off, h * t, bz + lean[2] * off
            half = w * (1.0 - t) * 0.5
            pts.append(((cx - dirx * half, cy, cz - dirz * half), (cx + dirx * half, cy, cz + dirz * half), t))
        up = normalize((lean[0] * 0.25, 1.0, lean[2] * 0.25))
        ids = []
        for l, r, t in pts:
            c = scale3(mix(root, tip, t), tone)
            ids.append((m.vert(l, c, up), m.vert(r, c, up)))
        for s in range(3):
            a, b = ids[s]
            c, d = ids[s + 1]
            for tri in ((a, b, d), (a, d, c)):
                m.tri(*tri)
                m.tri(tri[0], tri[2], tri[1])   # arka yüz (aynı normal: iki yandan aynı ışık)
        stems.append((pts[-1][0], up))
    if flowers:
        petal = srgb((0.95, 0.82, 0.25)) if seed % 2 else srgb((0.93, 0.93, 0.9))
        for (p, up) in stems[:6]:
            c = (p[0], p[1] + 0.02, p[2])
            ring = []
            for k in range(5):
                ang = 2.0 * math.pi * k / 5
                ring.append(m.vert((c[0] + 0.035 * math.cos(ang), c[1], c[2] + 0.035 * math.sin(ang)), petal,
                                   (0.0, 1.0, 0.0)))
            mid = m.vert((c[0], c[1] + 0.008, c[2]), srgb((0.9, 0.6, 0.1)), (0.0, 1.0, 0.0))
            for k in range(5):
                m.tri(mid, ring[(k + 1) % 5], ring[k])
                m.tri(mid, ring[k], ring[(k + 1) % 5])
    return m


# ── Sahne ──────────────────────────────────────────────────────────────────────


def slope_at(x, z):
    e = 1.5
    dx = (height(x + e, z) - height(x - e, z)) / (2 * e)
    dz = (height(x, z + e) - height(x, z - e)) / (2 * e)
    return 1.0 - normalize((-dx, 1.0, -dz))[1]


def entity(name, pos, rot=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0), **comps):
    e = {"Tag": {"name": name},
         "Transform": {"position": [round(v, 3) for v in pos], "rotation": [round(v, 2) for v in rot],
                       "scale": [round(v, 3) for v in scale]}}
    e.update(comps)
    return e


def model(path, shadows=True):
    m = {"source": "model", "modelPath": path, "color": [1.0, 1.0, 1.0, 1.0], "modelMaterials": True}
    if not shadows:
        m["castShadows"] = False
    return m


def build_scene(models_rel):
    rng = random.Random(7)
    cam = (0.0, 0.0)
    ents = []
    eye = height(*cam) + 1.7
    ents.append(entity("Kamera 3D", (cam[0], eye, cam[1]), (-2.5, 0.0, 0.0),
                       Camera3D={"projection": "perspective", "fov": 55.0, "near": 0.1, "far": 2500.0,
                                 "primary": True}))
    # Sabah güneşi: alçak, karşıdan solda (ışık −Z'sine parlar).
    ents.append(entity("Güneş", (0.0, 50.0, 0.0), (-15.0, 232.0, 0.0),
                       Light3D={"type": "directional", "color": [1.0, 0.91, 0.8], "intensity": 2.5,
                                "castShadows": True, "enabled": True}))
    ents.append(entity("Arazi", (0.0, 0.0, 0.0), MeshRenderer=model(f"{models_rel}/Arazi.glb")))
    ents.append(entity("Göl", (LAKE[0], 0.0, LAKE[1]), scale=(260.0, 1.0, 170.0),
                       MeshRenderer={"source": "primitive", "primitive": "plane", "color": [0.05, 0.085, 0.09, 1.0],
                                     "roughness": 0.04, "castShadows": False}))

    def visible(x, z, margin=60.0):   # kameranın bakış kamasında (−Z yönü)
        return z < cam[1] + 15.0 and abs(x - cam[0]) < (cam[1] - z) * 1.25 + margin

    def in_lake(x, z):
        return height(x, z) < 0.6

    # Ağaçlar: orman lekelerinde, dik yamaç, göl ve karda değil; kameranın önü açık.
    trees = 0
    for gz in range(-470, 25, 7):
        for gx in range(-470, 471, 7):
            x, z = gx + rng.uniform(-3.0, 3.0), gz + rng.uniform(-3.0, 3.0)
            if not visible(x, z) or (abs(x) < 16.0 and -20.0 < z < 12.0):
                continue
            dist = math.hypot(x - cam[0], z - cam[1])
            density = forest(x, z) * (0.55 if dist < 120 else 0.38 if dist < 260 else 0.22)
            if rng.random() > density:
                continue
            h = height(x, z)
            if h < 1.0 or h > 85.0 or slope_at(x, z) > 0.42:
                continue
            broad = h < 14.0 and rng.random() < 0.45
            kind = f"Agac{rng.randint(1, 2)}" if broad else f"Cam{rng.randint(1, 3)}"
            s = rng.uniform(0.75, 1.3) * (1.0 + 0.15 * smoothstep(150.0, 400.0, dist))
            ents.append(entity(("Ağaç " if broad else "Çam ") + str(trees + 1), (x, h - 0.15, z),
                               (0.0, rng.uniform(0.0, 360.0), 0.0), (s, s * rng.uniform(0.92, 1.1), s),
                               MeshRenderer=model(f"{models_rel}/{kind}.glb")))
            trees += 1
    # Ön planı çerçeveleyen ağaçlar (solda çam, sağda yapraklı).
    for name, kind, x, z, s in (("Çam ön sol", "Cam2", -15.0, -21.0, 1.1), ("Ağaç ön sağ", "Agac1", 13.0, -17.0, 1.1),
                                ("Çam sol", "Cam1", -22.0, -15.0, 0.95)):
        ents.append(entity(name, (x, height(x, z) - 0.15, z), (0.0, rng.uniform(0, 360), 0.0), (s, s, s),
                           MeshRenderer=model(f"{models_rel}/{kind}.glb")))
    # Çalılar: kıyıda ve orman kenarında.
    bushes = 0
    while bushes < 110:
        x, z = rng.uniform(-150.0, 150.0), rng.uniform(-200.0, 10.0)
        h = height(x, z)
        if not visible(x, z) or h < 0.7 or h > 30.0 or slope_at(x, z) > 0.35 or (abs(x) < 6.0 and z > -10.0):
            continue
        s = rng.uniform(0.6, 1.4)
        ents.append(entity(f"Çalı {bushes + 1}", (x, h - 0.1, z), (0.0, rng.uniform(0, 360), 0.0), (s, s, s),
                           MeshRenderer=model(f"{models_rel}/Cali{rng.randint(1, 2)}.glb")))
        bushes += 1
    # Kayalar: kıyıda (bir kısmı suda), çayırda ve yamaçta.
    rocks = 0
    while rocks < 48:
        x, z = rng.uniform(-110.0, 110.0), rng.uniform(-140.0, 8.0)
        h = height(x, z)
        if not visible(x, z, 20.0) or h < -0.8 or (abs(x) < 4.0 and z > -8.0):
            continue
        near_water = -0.8 < h < 1.2
        if not near_water and rng.random() < 0.6:
            continue
        s = rng.uniform(0.4, 1.6) * (1.6 if near_water and rng.random() < 0.3 else 1.0)
        ents.append(entity(f"Kaya {rocks + 1}", (x, h - 0.12 * s, z),
                           (rng.uniform(-8, 8), rng.uniform(0, 360), rng.uniform(-8, 8)), (s, s, s),
                           MeshRenderer=model(f"{models_rel}/Kaya{rng.randint(1, 3)}.glb")))
        rocks += 1
    # Ot ve çiçek kümeleri: kameranın önündeki çayırda.
    tufts = 0
    while tufts < 950:
        z = -0.8 - 24.0 * rng.random() ** 1.35
        x = rng.uniform(-1.0, 1.0) * (-z * 1.05 + 2.5)
        h = height(x, z)
        if h < 0.9:
            continue
        flower = rng.random() < 0.12
        s = rng.uniform(0.8, 1.35)
        ents.append(entity(("Çiçek " if flower else "Ot ") + str(tufts + 1), (x, h - 0.02, z),
                           (0.0, rng.uniform(0, 360), 0.0), (s, s * rng.uniform(0.85, 1.2), s),
                           MeshRenderer=model(f"{models_rel}/{'Cicek' if flower else 'Ot'}.glb", shadows=False)))
        tufts += 1
    env = {
        "sky": {"physical": True, "lighting": True, "haze": 1.4},
        "fog": {"enabled": True, "color": [0.75, 0.8, 0.85], "start": 0.0, "end": 900.0, "density": 0.0022},
        "volumetric": {"enabled": True, "intensity": 1.1, "anisotropy": 0.62, "distance": 160.0},
        "autoExposure": {"enabled": True, "min": -3.0, "max": 3.0, "compensation": 0.0, "speed": 3.0},
        "bloom": {"enabled": True, "intensity": 0.05, "spread": 0.6},
        "shadows": {"size": 4096, "distance": 180.0, "bias": 1.0, "cascades": 4},
        "occlusion": {"enabled": True, "radius": 1.0, "power": 1.2},
        "antialias": "taa",
        "reflections": {"enabled": True, "distance": 300.0, "thickness": 0.6, "roughness": 0.6},
    }
    print(f"  sahne: {len(ents)} nesne ({trees} ağaç, {bushes} çalı, {rocks} kaya, {tufts} ot/çiçek)")
    return {"name": "Doğa", "entities": ents,
            "settings": {"gravity": [0.0, 0.0], "music": "", "musicVolume": 0.5, "environment3D": env}}


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    root = sys.argv[1]
    models_rel = "Models/Doga"
    out_dir = os.path.join(root, models_rel)
    os.makedirs(out_dir, exist_ok=True)
    print("Modeller:")
    write_glb(os.path.join(out_dir, "Arazi.glb"), "Arazi", [(terrain(), 0.92, False)])
    for k, (seed, h) in enumerate(((11, 13.0), (23, 16.0), (37, 10.5)), 1):
        write_glb(os.path.join(out_dir, f"Cam{k}.glb"), f"Cam{k}", [(conifer(seed, h), 0.82, False)])
    for k, (seed, h) in enumerate(((5, 10.0), (19, 12.0)), 1):
        wood, leaves = broadleaf(seed, h)
        write_glb(os.path.join(out_dir, f"Agac{k}.glb"), f"Agac{k}", [(wood, 0.9, False), (leaves, 0.78, False)])
    for k, seed in enumerate((3, 8), 1):
        write_glb(os.path.join(out_dir, f"Cali{k}.glb"), f"Cali{k}", [(bush(seed), 0.8, False)])
    for k, seed in enumerate((2, 6, 14), 1):
        write_glb(os.path.join(out_dir, f"Kaya{k}.glb"), f"Kaya{k}", [(rock(seed), 0.86, False)])
    write_glb(os.path.join(out_dir, "Ot.glb"), "Ot", [(grass_tuft(4), 0.9, False)])
    write_glb(os.path.join(out_dir, "Cicek.glb"), "Cicek", [(grass_tuft(9, flowers=True), 0.85, False)])
    scene = build_scene(models_rel)
    with open(os.path.join(root, "Doga.json"), "w", encoding="utf-8") as f:
        json.dump(scene, f, ensure_ascii=False, indent=1)
        f.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
