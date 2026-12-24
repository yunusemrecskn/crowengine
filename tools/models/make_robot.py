#!/usr/bin/env python3
"""Kristal Vadisi'nin robotu: iskeletli, animasyonlu, düşük poligonlu glTF (.glb).

Motorun kendi ürettiği içerik (motorla aynı lisans). Dış araç ya da kütüphane
gerekmez; GLB doğrudan yazılır:

    python3 tools/models/make_robot.py [çıktı.glb]
    (varsayılan: templates/kristal3d/Models/Robot.glb)

Model
    Boyu ~1,9 m (anten dahil), ayak tabanı y = 0, önü -Z (motorun ileri yönü).
    14 eklem: Kök (kalça), Gövde, Baş, Kol/ÖnKol/El (sol, sağ), Bacak/Baldır
    (sol, sağ). Parçalar kutulardan; her parça tek kemiğe bağlı (robot
    eklemleri), yalnız bel iki kemiğe: alt yüzü Kök'e, üst yüzü Gövde'ye
    (gövde eğilince bel yumuşakça bükülür). Malzemeler: Gövde (turuncu), Açık
    (fildişi), Koyu (antrasit metal), Vizör (camgöbeği ışıma), Anten (sıcak ışıma).

Klipler (Zıpla dışında döngülü: ilk ve son anahtar aynı)
    Bekle 2,4 sn · Yürü 1,0 sn · Koş 0,62 sn · Düş 0,8 sn · Sevin 1,2 sn ·
    Zıpla 0,5 sn (döngüsüz oynatılır: havada son pozda kalır)
    Her klip bütün eklemlerin dönüşünü ve kalçanın konumunu taşır (geçişte
    tanımsız eklem kalmaz). Saniyede 24 anahtar, doğrusal ara değerleme.
"""
import json
import math
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT_OUT = os.path.join(ROOT, "templates", "kristal3d", "Models", "Robot.glb")
FPS = 24

# ── İskelet: ad, ebeveyn, bağlanma pozundaki model konumu ───────────────────
JOINTS = [
    ("Kök",      -1, (0.00, 0.95, 0.0)),
    ("Gövde",     0, (0.00, 1.08, 0.0)),
    ("Baş",       1, (0.00, 1.50, 0.0)),
    ("Kol.L",     1, (-0.31, 1.42, 0.0)),
    ("ÖnKol.L",   3, (-0.31, 1.15, 0.0)),
    ("El.L",      4, (-0.31, 0.90, 0.0)),
    ("Kol.R",     1, (0.31, 1.42, 0.0)),
    ("ÖnKol.R",   6, (0.31, 1.15, 0.0)),
    ("El.R",      7, (0.31, 0.90, 0.0)),
    ("Bacak.L",   0, (-0.13, 0.90, 0.0)),
    ("Baldır.L",  9, (-0.13, 0.50, 0.0)),
    ("Bacak.R",   0, (0.13, 0.90, 0.0)),
    ("Baldır.R", 11, (0.13, 0.50, 0.0)),
    ("Anten",     2, (0.10, 1.80, 0.0)),
]
J = {name: i for i, (name, _, _) in enumerate(JOINTS)}

# ── Malzemeler (doğrusal renk) ──────────────────────────────────────────────
MATERIALS = [
    {"name": "Gövde", "pbrMetallicRoughness": {"baseColorFactor": [0.90, 0.42, 0.14, 1.0],
                                                "metallicFactor": 0.15, "roughnessFactor": 0.5}},
    {"name": "Açık", "pbrMetallicRoughness": {"baseColorFactor": [0.78, 0.74, 0.64, 1.0],
                                               "metallicFactor": 0.05, "roughnessFactor": 0.6}},
    {"name": "Koyu", "pbrMetallicRoughness": {"baseColorFactor": [0.045, 0.048, 0.055, 1.0],
                                               "metallicFactor": 0.6, "roughnessFactor": 0.4}},
    {"name": "Vizör", "pbrMetallicRoughness": {"baseColorFactor": [0.02, 0.05, 0.06, 1.0],
                                                "metallicFactor": 0.0, "roughnessFactor": 0.2},
     "emissiveFactor": [0.25, 0.9, 1.0], "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 2.0}}},
    {"name": "Anten", "pbrMetallicRoughness": {"baseColorFactor": [0.3, 0.08, 0.02, 1.0],
                                                "metallicFactor": 0.0, "roughnessFactor": 0.4},
     "emissiveFactor": [1.0, 0.45, 0.1], "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 2.0}}},
]
M = {m["name"]: i for i, m in enumerate(MATERIALS)}

# ── Parçalar: merkez, boy, malzeme, eklem (ya da (alt, üst) eklem çifti) ────
def mirror(parts):
    out = []
    for center, size, mat, joint in parts:
        out.append((center, size, mat, joint))
        if isinstance(joint, str) and joint.endswith(".L"):
            out.append(((-center[0], center[1], center[2]), size, mat, joint[:-2] + ".R"))
    return out

PARTS = mirror([
    # gövde
    ((0.00, 0.93, 0.00),   (0.36, 0.16, 0.24), "Koyu", "Kök"),
    ((0.00, 1.04, 0.00),   (0.30, 0.12, 0.20), "Koyu", ("Kök", "Gövde")),   # bel: iki kemik
    ((0.00, 1.28, 0.00),   (0.50, 0.40, 0.30), "Gövde", "Gövde"),
    ((0.00, 1.30, -0.16),  (0.22, 0.12, 0.03), "Vizör", "Gövde"),            # göğüs ışığı
    ((0.00, 1.27, 0.195),  (0.32, 0.28, 0.10), "Koyu", "Gövde"),             # sırt çantası
    ((0.00, 1.51, 0.00),   (0.12, 0.06, 0.12), "Koyu", "Baş"),               # boyun
    ((0.00, 1.66, 0.00),   (0.38, 0.28, 0.32), "Açık", "Baş"),
    ((0.00, 1.68, -0.165), (0.30, 0.09, 0.03), "Vizör", "Baş"),
    ((0.00, 1.81, 0.00),   (0.22, 0.03, 0.20), "Gövde", "Baş"),              # kafa üstü
    ((0.10, 1.88, 0.00),   (0.025, 0.14, 0.025), "Koyu", "Anten"),
    ((0.10, 1.96, 0.00),   (0.06, 0.06, 0.06), "Anten", "Anten"),
    # kollar (sağ taraf aynalanır)
    ((-0.33, 1.43, 0.00),  (0.17, 0.14, 0.21), "Gövde", "Kol.L"),            # omuzluk
    ((-0.31, 1.28, 0.00),  (0.11, 0.24, 0.11), "Açık", "Kol.L"),
    ((-0.31, 1.15, 0.00),  (0.10, 0.07, 0.10), "Koyu", "ÖnKol.L"),           # dirsek
    ((-0.31, 1.03, 0.00),  (0.13, 0.20, 0.13), "Gövde", "ÖnKol.L"),
    ((-0.31, 0.86, -0.01), (0.10, 0.10, 0.12), "Koyu", "El.L"),
    # bacaklar
    ((-0.13, 0.71, 0.00),  (0.15, 0.30, 0.15), "Açık", "Bacak.L"),
    ((-0.13, 0.50, -0.01), (0.13, 0.08, 0.14), "Koyu", "Baldır.L"),          # diz
    ((-0.13, 0.28, 0.00),  (0.15, 0.32, 0.15), "Gövde", "Baldır.L"),
    ((-0.13, 0.05, -0.04), (0.17, 0.10, 0.27), "Koyu", "Baldır.L"),          # ayak
])

FACES = [  # normal, dört köşe (birim küpte, dışarıdan bakınca saat yönü tersine)
    ((1, 0, 0),  [(1, -1, 1), (1, -1, -1), (1, 1, -1), (1, 1, 1)]),
    ((-1, 0, 0), [(-1, -1, -1), (-1, -1, 1), (-1, 1, 1), (-1, 1, -1)]),
    ((0, 1, 0),  [(-1, 1, 1), (1, 1, 1), (1, 1, -1), (-1, 1, -1)]),
    ((0, -1, 0), [(-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1)]),
    ((0, 0, 1),  [(-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]),
    ((0, 0, -1), [(1, -1, -1), (-1, -1, -1), (-1, 1, -1), (1, 1, -1)]),
]


def build_primitives():
    """Malzeme başına köşe dizileri: konum, normal, eklemler, ağırlıklar, indeksler."""
    prims = {i: {"pos": [], "nrm": [], "jnt": [], "wgt": [], "idx": []} for i in range(len(MATERIALS))}
    for center, size, mat, joint in PARTS:
        p = prims[M[mat]]
        for normal, corners in FACES:
            base = len(p["pos"])
            for c in corners:
                pos = tuple(center[k] + c[k] * size[k] * 0.5 for k in range(3))
                p["pos"].append(pos)
                p["nrm"].append(normal)
                if isinstance(joint, tuple):   # alt yüz ilk kemiğe, üst yüz ikinciye
                    p["jnt"].append((J[joint[0]], J[joint[1]], 0, 0))
                    p["wgt"].append((1.0, 0.0, 0, 0) if c[1] < 0 else (0.0, 1.0, 0, 0))
                else:
                    p["jnt"].append((J[joint], 0, 0, 0))
                    p["wgt"].append((1.0, 0.0, 0.0, 0.0))
            p["idx"] += [base, base + 1, base + 2, base + 2, base + 3, base]
    return [(m, prims[m]) for m in range(len(MATERIALS)) if prims[m]["pos"]]


# ── Animasyon: her klip zaman → {eklem: (x, y, z derece)}, kalça konumu ─────
def quat(ex, ey, ez):
    """Euler (derece) → (x, y, z, w); önce X, sonra Y, sonra Z (q = qz·qy·qx)."""
    def axis(a, i):
        h = math.radians(a) * 0.5
        v = [0.0, 0.0, 0.0, math.cos(h)]
        v[i] = math.sin(h)
        return v

    def mul(a, b):
        ax, ay, az, aw = a
        bx, by, bz, bw = b
        return [aw * bx + ax * bw + ay * bz - az * by,
                aw * by - ax * bz + ay * bw + az * bx,
                aw * bz + ax * by - ay * bx + az * bw,
                aw * bw - ax * bx - ay * by - az * bz]
    return mul(axis(ez, 2), mul(axis(ey, 1), axis(ex, 0)))


HIP = JOINTS[J["Kök"]][2]


def idle(t, d):
    p = 2 * math.pi * t / d
    return {
        "Gövde": (-1 + 1.5 * math.sin(p), 0, 0),
        "Baş": (3 * math.cos(p), 8 * math.sin(p), 0),
        "Kol.L": (2 * math.sin(p), 0, -6 - 1.5 * math.sin(p)),
        "Kol.R": (2 * math.sin(p), 0, 6 + 1.5 * math.sin(p)),
        "ÖnKol.L": (14, 0, 0), "ÖnKol.R": (14, 0, 0),
        "Anten": (0, 0, 6 * math.sin(2 * p)),
    }, (0, HIP[1] - 0.01 + 0.01 * math.cos(p), 0)


def gait(thigh, knee, arm, elbow, lean, bob, twist):
    def clip(t, d):
        p = 2 * math.pi * t / d
        s, c = math.sin(p), math.cos(p)
        return {
            "Bacak.L": (thigh * s, 0, 0),
            "Bacak.R": (-thigh * s, 0, 0),
            "Baldır.L": (-knee * max(0.0, c), 0, 0),
            "Baldır.R": (-knee * max(0.0, -c), 0, 0),
            "Kol.L": (-arm * s, 0, -5),
            "Kol.R": (arm * s, 0, 5),
            "ÖnKol.L": (elbow + 0.3 * elbow * max(0.0, -s), 0, 0),
            "ÖnKol.R": (elbow + 0.3 * elbow * max(0.0, s), 0, 0),
            "Gövde": (-lean, twist * s, 0),
            "Kök": (0, -0.5 * twist * s, 0),
            "Baş": (lean * 0.5, -twist * 0.7 * s, 0),
            "Anten": (-8 * math.cos(2 * p), 0, 0),
        }, (0, HIP[1] - bob * (1 - math.cos(2 * p)) * 0.5, 0)
    return clip


def jump(t, d):
    u = min(1.0, t / d)
    e = 1 - (1 - u) ** 3   # çabuk başlar, yavaşça son poza oturur
    return {
        "Bacak.L": (40 * e, 0, -4), "Bacak.R": (25 * e, 0, 4),
        "Baldır.L": (-70 * e, 0, 0), "Baldır.R": (-45 * e, 0, 0),
        "Kol.L": (150 - 100 * e, 0, -10 - 15 * e), "Kol.R": (150 - 100 * e, 0, 10 + 15 * e),
        "ÖnKol.L": (10 + 30 * e, 0, 0), "ÖnKol.R": (10 + 30 * e, 0, 0),
        "Gövde": (-8 * e, 0, 0), "Baş": (6 - 10 * e, 0, 0),
        "Anten": (-25 + 30 * e, 0, 0),
    }, (0, HIP[1] + 0.04 * e, 0)


def fall(t, d):
    p = 2 * math.pi * t / d
    s = math.sin(p)
    return {
        "Kol.L": (10 * s, 0, -75 + 12 * s), "Kol.R": (-10 * s, 0, 75 - 12 * s),
        "ÖnKol.L": (25 + 10 * math.cos(p), 0, 0), "ÖnKol.R": (25 - 10 * math.cos(p), 0, 0),
        "Bacak.L": (18 * s, 0, -6), "Bacak.R": (-18 * s, 0, 6),
        "Baldır.L": (-25 - 10 * s, 0, 0), "Baldır.R": (-25 + 10 * s, 0, 0),
        "Gövde": (4, 0, 3 * s), "Baş": (-14, 6 * s, 0),
        "Anten": (20 + 8 * s, 0, 0),
    }, (0, HIP[1], 0)


def cheer(t, d):
    p = 2 * math.pi * t / d
    hop = max(0.0, math.sin(2 * p))
    return {
        "Kol.L": (0, 0, -150 + 18 * math.sin(2 * p)), "Kol.R": (0, 0, 150 - 18 * math.sin(2 * p)),
        "ÖnKol.L": (10, 0, 0), "ÖnKol.R": (10, 0, 0),
        "Bacak.L": (10 * (1 - hop), 0, -3), "Bacak.R": (10 * (1 - hop), 0, 3),
        "Baldır.L": (-20 * (1 - hop), 0, 0), "Baldır.R": (-20 * (1 - hop), 0, 0),
        "Gövde": (4 * hop, 10 * math.sin(p), 0), "Baş": (10 * hop, -6 * math.sin(p), 8 * math.sin(p)),
        "Anten": (0, 0, 15 * math.sin(2 * p)),
    }, (0, HIP[1] - 0.05 * (1 - hop) + 0.08 * hop, 0)


CLIPS = [
    ("Bekle", 2.4, idle),
    ("Yürü", 1.0, gait(thigh=24, knee=40, arm=22, elbow=18, lean=3, bob=0.035, twist=5)),
    ("Koş", 0.62, gait(thigh=46, knee=80, arm=42, elbow=70, lean=12, bob=0.07, twist=9)),
    ("Zıpla", 0.5, jump),
    ("Düş", 0.8, fall),
    ("Sevin", 1.2, cheer),
]


# ── GLB yazımı ──────────────────────────────────────────────────────────────
class Writer:
    def __init__(self):
        self.bin = bytearray()
        self.views, self.accessors = [], []

    def add(self, fmt, rows, component, kind, minmax=False):
        while len(self.bin) % 4:
            self.bin.append(0)
        offset = len(self.bin)
        for row in rows:
            self.bin += struct.pack("<" + fmt, *row)
        self.views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(self.bin) - offset})
        acc = {"bufferView": len(self.views) - 1, "componentType": component, "count": len(rows), "type": kind}
        if minmax:
            acc["min"] = [min(r[k] for r in rows) for k in range(len(rows[0]))]
            acc["max"] = [max(r[k] for r in rows) for k in range(len(rows[0]))]
        self.accessors.append(acc)
        return len(self.accessors) - 1


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_OUT
    w = Writer()
    primitives = []
    for mat, p in build_primitives():
        idx_fmt, idx_type = ("H", 5123) if len(p["pos"]) < 65536 else ("I", 5125)
        primitives.append({
            "attributes": {
                "POSITION": w.add("3f", p["pos"], 5126, "VEC3", minmax=True),
                "NORMAL": w.add("3f", p["nrm"], 5126, "VEC3"),
                "JOINTS_0": w.add("4B", p["jnt"], 5121, "VEC4"),
                "WEIGHTS_0": w.add("4f", p["wgt"], 5126, "VEC4"),
            },
            "indices": w.add(idx_fmt, [(i,) for i in p["idx"]], idx_type, "SCALAR"),
            "material": mat,
        })

    nodes = []
    for i, (name, parent, pos) in enumerate(JOINTS):
        base = JOINTS[parent][2] if parent >= 0 else (0.0, 0.0, 0.0)
        node = {"name": name, "translation": [round(pos[k] - base[k], 6) for k in range(3)]}
        kids = [k for k, (_, par, _) in enumerate(JOINTS) if par == i]
        if kids:
            node["children"] = kids
        nodes.append(node)
    mesh_node = len(nodes)
    nodes.append({"name": "RobotGövde", "mesh": 0, "skin": 0})

    ibm = []
    for _, _, pos in JOINTS:   # bağlanma matrisinin tersi: konumun eksi kaydırması (sütun öncelikli)
        ibm.append((1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -pos[0], -pos[1], -pos[2], 1))
    ibm_acc = w.add("16f", ibm, 5126, "MAT4")

    animations = []
    for name, duration, fn in CLIPS:
        keys = max(2, int(round(duration * FPS)) + 1)
        times = [(duration * k / (keys - 1),) for k in range(keys)]
        time_acc = w.add("f", times, 5126, "SCALAR", minmax=True)
        frames = [fn(t[0], duration) for t in times]
        samplers, channels = [], []
        for j, (jname, _, _) in enumerate(JOINTS):
            rot = [quat(*f[0].get(jname, (0, 0, 0))) for f in frames]
            for k in range(1, len(rot)):   # komşu anahtarlar aynı yarıkürede (kısa yol)
                if sum(a * b for a, b in zip(rot[k - 1], rot[k])) < 0:
                    rot[k] = [-v for v in rot[k]]
            samplers.append({"input": time_acc, "output": w.add("4f", rot, 5126, "VEC4"), "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": j, "path": "rotation"}})
        hip = [f[1] for f in frames]
        samplers.append({"input": time_acc, "output": w.add("3f", hip, 5126, "VEC3"), "interpolation": "LINEAR"})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": J["Kök"], "path": "translation"}})
        animations.append({"name": name, "samplers": samplers, "channels": channels})

    doc = {
        "asset": {"version": "2.0", "generator": "CrowEngine tools/models/make_robot.py"},
        "extensionsUsed": ["KHR_materials_emissive_strength"],
        "scene": 0,
        "scenes": [{"name": "Robot", "nodes": [J["Kök"], mesh_node]}],
        "nodes": nodes,
        "skins": [{"name": "Robot", "joints": list(range(len(JOINTS))), "skeleton": J["Kök"],
                   "inverseBindMatrices": ibm_acc}],
        "meshes": [{"name": "Robot", "primitives": primitives}],
        "materials": MATERIALS,
        "animations": animations,
        "buffers": [{"byteLength": len(w.bin)}],
        "bufferViews": w.views,
        "accessors": w.accessors,
    }
    text = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    text += b" " * ((4 - len(text) % 4) % 4)
    blob = bytes(w.bin) + b"\0" * ((4 - len(w.bin) % 4) % 4)
    total = 12 + 8 + len(text) + 8 + len(blob)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
        f.write(struct.pack("<II", len(blob), 0x004E4942) + blob)
    print(f"{out}: {len(PARTS)} parça, {len(JOINTS)} eklem, {len(CLIPS)} klip, {total} bayt")
    return 0


if __name__ == "__main__":
    sys.exit(main())
