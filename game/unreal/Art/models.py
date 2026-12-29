"""The retro models, built from code: a few dozen to a few hundred triangles each, one shared texture array (tiles.py).
Units are cm, x forward, y right, z up. `python Art/models.py` writes Art/models.json (read by Tools/import_art.py),
Source/Flatline/ArtPoints.h (where muzzles, sights and hands are) and preview pictures in Art/preview."""
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tiles import NAMES  # noqa: E402

T = {name: i for i, name in enumerate(NAMES)}


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    n = math.sqrt(dot(a, a)) or 1
    return mul(a, 1 / n)


def middle(points): return mul((sum(p[0] for p in points), sum(p[1] for p in points), sum(p[2] for p in points)), 1 / len(points))


def newell(points):
    n = (0, 0, 0)
    for a, b in zip(points, points[1:] + points[:1]):
        n = add(n, cross(a, b))
    return unit(n)


class Mesh:
    """Flat-shaded faces. Each has a texture layer, a grey tint and a mask: 1 takes the side's colour."""

    def __init__(self, texel=1.0):
        self.tris = []      # (3 points, 3 uvs, layer, 3 shades, mask)
        self.texel = texel  # texture pixels per cm

    def face(self, points, tile, out=None, shade=1.0, mask=0.0, fit=False, texel=None, flip=False):
        """One flat polygon. `out`: a direction the front must face. `fit`: stretch the tile over it once."""
        points = [tuple(map(float, p)) for p in points]
        n = newell(points)
        if out is not None and dot(n, out) < 0:
            points.reverse()
            n = mul(n, -1)
        if abs(n[2]) > 0.75:
            u, v = (0, 1, 0), (-1, 0, 0)
        else:
            u = unit(cross((0, 0, 1), n))
            v = cross(n, u)
            v = v if v[2] < 0 else mul(v, -1)
        k = (texel or self.texel) / 64
        uv = [(dot(p, u) * k, dot(p, v) * k) for p in points]
        if fit:
            us, vs = [a for a, _ in uv], [b for _, b in uv]
            uv = [((a - min(us)) / (max(us) - min(us)), (b - min(vs)) / (max(vs) - min(vs))) for a, b in uv]
            if flip:
                uv = [(1 - a, b) for a, b in uv]
        for i, j, m in triangulate(points, n):
            self.tris.append(([points[i], points[j], points[m]], [uv[i], uv[j], uv[m]], T[tile], [shade] * 3, mask))
        return self

    def solid(self, faces, tile, **kw):
        """Faces of one convex piece: each is turned away from its middle."""
        c = middle([p for f in faces for p in f])
        for f in faces:
            self.face(f, tile, sub(middle(f), c), **kw)
        return self

    def box(self, lo, hi, tile, top=None, taper=(1, 1), shift=(0, 0), skip="", **kw):
        """`taper` scales the top, `shift` moves it. `top`: another tile there. `skip`: sides to leave out, from x X y Y z Z."""
        cx, cy = (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2
        hx, hy = (hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2
        b = [(cx + sx * hx, cy + sy * hy, lo[2]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        t = [(cx + shift[0] + sx * hx * taper[0], cy + shift[1] + sy * hy * taper[1], hi[2]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        c = middle(b + t)
        for name, f in {"y": [b[0], b[1], t[1], t[0]], "X": [b[1], b[2], t[2], t[1]], "Y": [b[2], b[3], t[3], t[2]], "x": [b[3], b[0], t[0], t[3]], "z": b, "Z": t}.items():
            if name not in skip:
                self.face(f, top if name == "Z" and top else tile, sub(middle(f), c), **kw)
        return self

    def loft(self, rings, tile, caps=(True, True), captile=None, **kw):
        """Skin over rings with equal point counts."""
        for a, b in zip(rings, rings[1:]):
            c = middle(a + b)
            for i in range(len(a)):
                j = (i + 1) % len(a)
                quad = [a[i], a[j], b[j], b[i]]
                quad = [p for n, p in enumerate(quad) if all(sum((x - y) ** 2 for x, y in zip(p, q)) > 1e-6 for q in quad[:n])]
                if len(quad) > 2:
                    self.face(quad, tile, sub(middle(quad), c), **kw)
        way = sub(middle(rings[-1]), middle(rings[0]))
        if caps[0]:
            self.face(rings[0], captile or tile, mul(way, -1), **kw)
        if caps[1]:
            self.face(rings[-1], captile or tile, way, **kw)
        return self

    def tube(self, a, b, ra, rb=None, tile="gunmetal", n=6, turn=0.5, **kw):
        rb = ra if rb is None else rb
        d = unit(sub(b, a))
        u = unit(cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)))
        v = cross(d, u)
        ring = lambda c, r: [add(c, add(mul(u, r * math.cos(2 * math.pi * (i + turn) / n)), mul(v, r * math.sin(2 * math.pi * (i + turn) / n)))) for i in range(n)]
        return self.loft([ring(a, ra), ring(b, rb)], tile, **kw)

    def extrude(self, profile, y0, y1, tile, **kw):
        """A side view (x, z) given thickness along y. The outline may be concave."""
        area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(profile, profile[1:] + profile[:1]))
        side = lambda y: [(x, y, z) for x, z in profile]
        self.face(side(y0), tile, (0, y0 - y1, 0), **kw)
        self.face(side(y1), tile, (0, y1 - y0, 0), **kw)
        for a, b in zip(profile, profile[1:] + profile[:1]):
            out = (b[1] - a[1], 0, a[0] - b[0]) if area > 0 else (a[1] - b[1], 0, b[0] - a[0])
            self.face([(a[0], y0, a[1]), (b[0], y0, b[1]), (b[0], y1, b[1]), (a[0], y1, a[1])], tile, out, **kw)
        return self

    def put(self, other, at=(0, 0, 0), yaw=0.0, scale=(1, 1, 1), pitch=0.0):
        cy, sy, cp, sp = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), math.cos(math.radians(pitch)), math.sin(math.radians(pitch))

        def move(p):
            x, y, z = p[0] * scale[0], p[1] * scale[1], p[2] * scale[2]
            x, z = x * cp - z * sp, x * sp + z * cp
            return (x * cy - y * sy + at[0], x * sy + y * cy + at[1], z + at[2])
        turned = scale[0] * scale[1] * scale[2] < 0
        for points, uvs, layer, shades, mask in other.tris:
            points = [move(p) for p in points]
            if turned:
                points, uvs = points[::-1], uvs[::-1]
            self.tris.append((points, uvs, layer, shades, mask))
        return self

    def grime(self, low=0.62, height=60.0):
        """Darker towards the ground, where light and paint do not last."""
        z0 = min(p[2] for t in self.tris for p in t[0])
        self.tris = [(p, uv, layer, [s * (low + (1 - low) * min(1, (q[2] - z0) / height)) for s, q in zip(shades, p)], mask) for p, uv, layer, shades, mask in self.tris]
        return self


def triangulate(points, n):
    """Ear clipping, for any flat outline."""
    ids = list(range(len(points)))
    out = []
    inside = lambda p, a, b, c: all(dot(cross(sub(e, s), sub(p, s)), n) > 1e-9 for s, e in ((a, b), (b, c), (c, a)))
    while len(ids) > 3:
        for k in range(len(ids)):
            i, j, m = ids[k - 1], ids[k], ids[(k + 1) % len(ids)]
            a, b, c = points[i], points[j], points[m]
            if dot(cross(sub(b, a), sub(c, b)), n) > 1e-9 and not any(inside(points[o], a, b, c) for o in ids if o not in (i, j, m)):
                out.append((i, j, m))
                ids.pop(k)
                break
        else:
            ids.pop()  # nothing but slivers left
    out.append(tuple(ids))
    return out


MODELS = {}
POINTS = {}


def model(f):
    MODELS[f.__name__] = f()
    return f


# ---- Soldiers: pieces hung on the frame of the hit boxes in anatomy.json, each around its own middle or joint ----
# No part is a plain tube: limbs swell and narrow like real ones, joints overlap, and the outside (+y) differs from the inside.

def ring(z, x, y, cut=0.35, shift=0.0):
    """An eight-sided cross-section."""
    return [(shift + a * x, b * y, z) for a, b in ((1, cut), (cut, 1), (-cut, 1), (-1, cut), (-1, -cut), (-cut, -1), (cut, -1), (1, -cut))]


def eight(z, x0, x1, y0, y1, cut=0.5):
    """The same between limits, so front and back or in and out can differ."""
    cx, cy, hx, hy = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2
    return [(cx + a * hx, cy + b * hy, z) for a, b in ((1, cut), (cut, 1), (-cut, 1), (-1, cut), (-1, -cut), (-cut, -1), (cut, -1), (1, -cut))]


def six(z, x0, x1, y0, y1, cut=0.5):
    """Six-sided, with a flat front and back and an edge down each side."""
    cx, cy, hy = (x0 + x1) / 2, (y0 + y1) / 2, (y1 - y0) / 2
    return [(x1, cy + cut * hy, z), (cx, y1, z), (x0, cy + cut * hy, z), (x0, cy - cut * hy, z), (cx, y0, z), (x1, cy - cut * hy, z)]


def bands(mesh, *stops):
    """Painted light: shade by height, from (z, shade) pairs in falling z."""
    def at(z):
        if z >= stops[0][0]:
            return stops[0][1]
        for (a, s), (b, t) in zip(stops, stops[1:]):
            if z >= b:
                return t + (s - t) * (z - b) / (a - b)
        return stops[-1][1]
    mesh.tris = [(p, uv, layer, [s * at(q[2]) for s, q in zip(shades, p)], mask) for p, uv, layer, shades, mask in mesh.tris]
    return mesh


# Ordinary people in work clothes. Tide wears a short waxed jacket with a hood, Kiln a long canvas coat with a neck cloth; what looks
# military (vest, helmet, pack) is GEAR, put on over them.
PEOPLE = {"tide": [("short", "face_rough", 1.0), ("beanie", "face_rough", 0.72), ("tied", "face_plain", 1.0)], "kiln": [("cap", "face_rough", 0.95), ("short", "face_plain", 0.55), ("bob", "face_plain", 1.05)]}


def head(kind, hairdo, face, tone):
    m = Mesh(3)
    m.loft([eight(-17, -8.5, 7, -9, 9), eight(-7, -7.5, 5.4, -7, 7)], "skin", caps=(False, False), shade=0.66 * tone)
    # The skull narrows to the jaw; the face is one painted plane on its front.
    outline = [(4.2, -11.5), (7.4, -6), (8, 1), (7.6, 9), (-7.6, 9), (-8, 1), (-7.4, -6), (-4.2, -11.5)]
    front = [(10.2 if z > -8 else 9.4, y, z) for y, z in outline]
    m.face(front, face, (1, 0, 0), fit=True, shade=1.1 * tone)
    back = [(2.5, y * 1.12, z + (3 if z < -8 else 0)) for y, z in outline]
    for i in range(8):
        j = (i + 1) % 8
        c = middle([front[i], front[j]])
        m.face([front[i], front[j], back[j], back[i]], "skin", (0, c[1], c[2] + 1), shade=0.82 * tone)
    m.loft([eight(-8, -8, 3, -7.5, 7.5), eight(0, -10.5, 3, -9, 9), eight(9, -10, 3, -8.5, 8.5), eight(12.5, -7, 5, -5.5, 5.5)], "skin", shade=0.7 * tone)
    m.solid([[(10, -1.2, 2.6), (10, 1.2, 2.6), (12.4, 0, -2.2)], [(10, 1.2, 2.6), (10, 1.9, -3), (12.4, 0, -2.2)], [(10, -1.2, 2.6), (10, -1.9, -3), (12.4, 0, -2.2)], [(10, -1.9, -3), (10, 1.9, -3), (12.4, 0, -2.2)]], "skin", shade=1.0 * tone)
    for s in (-1, 1):                                                                                                # ears
        m.box((-2.2, min(s * 8.6, s * 10.4), -3), (1.4, max(s * 8.6, s * 10.4), 2.6), "skin", taper=(1.15, 1), shade=0.85 * tone)
    dark = {"short": 0.7, "tied": 1.35, "bob": 0.42}.get(hairdo, 0.6)
    if hairdo == "beanie":
        m.loft([eight(3.4, -11.6, 11, -10, 10), eight(7.4, -11.8, 11.2, -10.2, 10.2)], "knit", shade=0.34)
        m.loft([eight(7, -11.2, 10.4, -9.6, 9.6), eight(12, -10.4, 8.4, -8.6, 8.6), eight(16.5, -6.6, 4, -4.6, 4.6)], "knit", shade=0.46)
    elif hairdo == "cap":  # a flat cap with a short peak
        m.loft([eight(5.5, -11.4, 11, -10, 10), eight(9.5, -12.6, 12.6, -11.4, 11.4), eight(13.4, -8.5, 9, -8, 8)], "canvas", shade=0.27)
        m.loft([[(9.5, -7, 6.2), (9.5, 7, 6.2), (16, 4.4, 4.6), (16, -4.4, 4.6)], [(9.5, -7, 7.6), (9.5, 7, 7.6), (16, 4.4, 5.6), (16, -4.4, 5.6)]], "canvas", shade=0.2)
        m.loft([eight(-6, -10.8, -2.6, -9, 9), eight(6.5, -11.6, 3.6, -9.9, 9.9)], "hair", shade=dark)
    else:
        m.loft([eight(7.6, -11.4, 10.9, -9.7, 9.7), eight(11.5, -11, 10.8, -9.2, 9.2), eight(15, -6.5, 6.4, -5.4, 5.4)], "hair", shade=dark)  # top, with a fringe
        low = {"short": -4, "tied": -5, "bob": -11}[hairdo]
        m.loft([eight(low, -10.8, -2.6, -9 if hairdo != "bob" else -10.8, 9 if hairdo != "bob" else 10.8), eight(8.4, -11.8, 1.5 if hairdo == "bob" else -0.5, -9.9, 9.9)], "hair", shade=dark * 0.88)
        if hairdo == "short":
            for s in (-1, 1):
                m.box((0.2, min(s * 8.4, s * 9.6), 2), (3.4, max(s * 8.4, s * 9.6), 9), "hair", shade=dark)
        if hairdo == "tied":
            m.tube((-10.5, 0, 3.5), (-14.5, 0, 2), 2.2, 3.4, "hair", 6, shade=dark * 0.8).tube((-14, 0, 2.4), (-16.5, 0, -9), 3.2, 1.2, "hair", 6, shade=dark * 0.9)
    return m


def chest(kind):
    m = Mesh(2)
    # Narrow at the waist, wide at the shoulders, sloping up to the neck.
    m.loft([eight(-36, -11.5, 11.5, -17.5, 17.5), eight(-24, -11, 11.6, -16.8, 16.8), eight(-4, -12.2, 12.8, -19.6, 19.6), eight(14, -12.6, 13, -22.5, 22.5), eight(23, -11, 10.6, -20.5, 20.5), eight(31, -9, 7.6, -13, 13), eight(35, -8, 6.4, -9, 9)], "canvas", mask=1)
    bands(m, (30, 1.05), (10, 1.0), (-20, 0.8), (-36, 0.66))
    shirt = "knit" if kind == "tide" else "denim"
    m.face([(8.2, -6.4, 32), (8.2, 6.4, 32), (13.2, 1.4, 14), (13.2, -1.4, 14)], shirt, (1, 0, 0.3), shade=1.15 if kind == "tide" else 0.9)  # open at the neck
    m.face([(12.4, -0.6, -35), (12.4, 0.8, -35), (13.7, 0.8, 14), (13.7, -0.6, 14)], "rubber" if kind == "tide" else "brass", (1, 0, 0), shade=1.3 if kind == "tide" else 0.5)  # zip or buttons
    for s in (-1, 1):
        y = lambda a, b: (min(s * a, s * b), max(s * a, s * b))
        lo, hi = y(4, 13)
        if kind == "tide":  # slanted hand pockets
            m.face([(12.9, s * 6, -28), (12.7, s * 13, -28), (13, s * 13.4, -17), (13.3, s * 9.4, -15)], "canvas", (1, 0, 0), mask=1, shade=0.62)
        else:               # big square patch pockets and one on the breast
            m.box((10, lo, -33), (14, hi, -19), "canvas", mask=1, taper=(0.9, 1), shade=0.82).box((10, lo - 0.3, -21.5), (14.5, hi + 0.3, -18.5), "canvas", mask=1, shade=0.62)
            m.face([(13.2, s * 2.4, 34 - 24), (8, s * 9, 34), (9, s * 11.5, 30), (13.4, s * 6.4, 13)], "canvas", (1, 0, 0.4), mask=1, shade=0.78)                                     # lapels
    if kind == "tide":      # collar, and the hood lying on the back
        m.loft([eight(29, -10.4, 9, -12.5, 12.5), eight(35.5, -10, 8.8, -10.4, 10.4)], "canvas", mask=1, shade=0.72, caps=(False, False))
        m.loft([eight(12, -15, -9, -7, 7), eight(22, -18.5, -8, -11, 11), eight(31, -17.5, -6, -12, 12), eight(35, -13, -7, -10, 10)], "canvas", mask=1, shade=0.8)
        m.face([(-9, -5, 12), (-9, 5, 12), (-9, 5, 11), (-9, -5, 11)], "canvas", (-1, 0, 0), mask=1)
    else:                   # a knotted cloth round the neck
        m.loft([eight(29.5, -10, 10, -11.8, 11.8), eight(33, -10.4, 10.6, -11, 11), eight(37, -9, 8.6, -9.4, 9.4)], "bandage", shade=0.5)
        m.loft([[(10, -2.2, 31), (10, 2.2, 31), (12.6, 1.4, 30), (12.6, -1.4, 30)], [(12.4, -4, 21), (12.4, 3, 20), (14, 2, 20), (14, -3, 21)]], "bandage", shade=0.46)
    return m


def gear():
    """Worn over anyone: {name: (mesh around the middle of the chest or head, height, how it follows the body)}."""
    vest = Mesh(2)
    vest.loft([eight(-21, -14, 14.6, -18.6, 18.6, 0.6), eight(-2, -14.8, 15.6, -21, 21, 0.55)], "webbing", shade=0.72)
    vest.box((8, -12.5, -4), (17.4, 12.5, 21), "webbing", taper=(0.72, 0.78), shift=(-1.4, 0), shade=0.9).box((-16.5, -12.5, -4), (-8, 12.5, 22), "webbing", taper=(0.75, 0.8), shift=(1, 0), shade=0.82)
    for y in (-9.4, 0, 9.4):
        vest.box((13.4, y - 4.1, -21), (20.4, y + 4.1, -5), "webbing", taper=(0.84, 0.94), shift=(-0.5, 0), shade=1.12).box((13.4, y - 4.3, -8.5), (21, y + 4.3, -4.2), "webbing", taper=(0.85, 0.95), shade=0.8)
    for s in (-1, 1):
        vest.box((-11.6, min(s * 9.5, s * 15), 21), (10, max(s * 9.5, s * 15), 32), "webbing", taper=(0.72, 0.8), shift=(0, -s * 1.6), shade=0.85)
    helmet = Mesh(2)
    helmet.loft([eight(1.5, -14.4, 11.6, -12.2, 12.2), eight(5.5, -14.6, 13.4, -12.8, 12.8), eight(11.5, -13, 11.6, -11.4, 11.4), eight(17.6, -7.5, 6, -6.4, 6.4)], "paint_green", shade=0.62)
    helmet.loft([eight(-3.5, -14, -5, -11.8, 11.8), eight(2.5, -14.4, -2, -12.3, 12.3)], "paint_green", shade=0.5)
    for s in (-1, 1):
        helmet.face([(5, s * 10.8, 3), (2.6, s * 10.8, 3), (6.6, s * 6.6, -11.4), (8.8, s * 6.2, -11.4)], "leather", (0, s, 0), shade=0.7)
    pack = Mesh(2)
    pack.box((-24.5, -14, -22), (-12.5, 14, 14), "tarp", taper=(0.8, 0.9), shift=(1, 0), shade=1.15).box((-29, -9.5, -19), (-24, 9.5, -2), "tarp", taper=(0.7, 0.9), shift=(0.8, 0), shade=0.95)
    pack.tube((-20, -17, 18.5), (-20, 17, 18.5), 5, tile="sandbag", n=7, shade=0.75)
    for s in (-1, 1):
        pack.box((-13, min(s * 9, s * 12.5), 18), (11.2, max(s * 9, s * 12.5), 32.6), "leather", taper=(0.72, 0.9), shade=0.8)
        pack.face([(14, s * 14.4, 10), (14, s * 11.4, 10), (10.6, s * 9, 24), (10.6, s * 12, 24)], "leather", (1, 0, 0.3)).face([(14, s * 14.4, 10), (14, s * 11.4, 10), (11.8, s * 16.6, -12), (12.6, s * 14, -12)], "leather", (1, 0, 0))
    return {"vest": (vest, 130, torso_weights), "helmet": (helmet, 172, lambda p: {"head": 1.0}), "pack": (pack, 130, torso_weights)}


for _kind, _people in PEOPLE.items():
    MODELS[f"chest_{_kind}"] = chest(_kind)
    for _n, _look in enumerate(_people):
        MODELS[f"head_{_kind}_{_n}"] = head(_kind, *_look)


@model
def groin():
    m = Mesh(2)
    m.loft([eight(-15, -6, 6, -7, 7), eight(-8, -11, 10, -16.5, 16.5), eight(3, -11.5, 10.8, -18, 18), eight(12, -10.8, 10.8, -17, 17)], "denim", shade=1.1)
    bands(m, (12, 0.7), (4, 0.95), (-15, 0.62))
    m.loft([eight(6.5, -11.8, 11.3, -18.2, 18.2), eight(10.3, -11.6, 11.3, -17.8, 17.8)], "leather", shade=0.6)
    return m.box((10.6, -2.2, 6.4), (12.2, 2.2, 10.4), "steel_worn", shade=0.9)


@model
def upper_arm():      # from the shoulder down
    m = Mesh(2).loft([six(6.5, -4, 4, -6, 1.5), six(3, -7, 7, -7, 6.2), six(-5, -7.4, 7.4, -6, 7.6), six(-14, -6.2, 6.4, -5, 6), six(-24, -5, 5.2, -4.4, 4.8), six(-33, -5, 4.8, -4.4, 4.6)], "canvas", mask=1)
    return bands(m, (5, 1.05), (-6, 1.0), (-16, 0.82), (-20, 0.92), (-33, 0.62))


@model
def forearm():        # from the elbow down: a turned-back cuff and a bare hand, half closed
    m = Mesh(2)
    m.loft([six(4, -4.6, 4.4, -4, 4.2), six(-4, -5.4, 5.8, -4.8, 5.4), six(-11, -4.6, 5, -4.4, 4.8), six(-20, -3.6, 3.8, -3.4, 3.7)], "canvas", mask=1)
    bands(m, (4, 0.66), (-4, 1.0), (-20, 0.8))
    m.loft([six(-15.5, -4.7, 5, -4.4, 4.7), six(-20.5, -4.6, 4.8, -4.2, 4.5)], "canvas", mask=1, shade=0.68)
    m.loft([six(-19, -2.6, 2.8, -2.2, 2.4), six(-23, -2.7, 3, -2.1, 2.4), six(-27, -3.8, 4.4, -2.3, 2.7), six(-30.5, -3.8, 4.2, -2.1, 2.5)], "skin", shade=0.95)
    for i, x in enumerate((-2.9, -0.9, 1.1, 3.1)):                                                                   # fingers, curled inwards
        m.box((x - 0.85, -2.4, -33.6), (x + 0.85, 1.9, -29.8), "skin", shade=0.88 + 0.12 * (i % 2)).box((x - 0.8, -4.6, -33.2), (x + 0.8, -2, -30), "skin", shade=0.8 + 0.1 * (i % 2))
    return m.tube((3.4, 0, -23.8), (5.2, -2.8, -29.4), 1.4, 1.0, "skin", 5, shade=0.95)


@model
def thigh():
    m = Mesh(2).loft([six(7, -8.5, 7.5, -5.5, 8), six(0, -10.6, 9.4, -8.2, 9.6), six(-9, -10, 9.8, -8.4, 9.8), six(-21, -7.8, 9, -7, 7.8), six(-32, -6.4, 7.2, -5.8, 6.2), six(-40, -6.4, 6.8, -5.8, 6.2)], "denim", shade=1.1)
    return bands(m, (7, 0.66), (-6, 1.0), (-22, 0.9), (-31, 0.7), (-40, 0.85))


@model
def shin():           # from the knee to the ankle: the trouser leg falls over the boot
    m = Mesh(2)
    m.loft([six(5, -5.6, 6.4, -5.4, 5.6), six(-2, -6.4, 7, -5.8, 6), six(-11, -9, 5.8, -5.8, 6.4), six(-20, -7.2, 5, -5, 5.4), six(-29, -7.4, 6.4, -5.8, 6), six(-33, -7.4, 6.8, -5.8, 6)], "denim", shade=1.1)
    bands(m, (5, 0.72), (-3, 0.95), (-12, 1.0), (-20, 0.78), (-26, 0.95), (-33, 0.6))
    return m.loft([six(-31, -5.4, 4.8, -4.4, 4.4), six(-37.5, -5.4, 5, -4.1, 4.1)], "leather", shade=0.62)


@model
def boot():           # around the ankle, 6.5 above the ground
    m = Mesh(2)
    m.loft([six(3.5, -5.4, 5, -4.2, 4.2), six(-3, -6.4, 7.4, -4.4, 4.6)], "leather", shade=0.62)
    foot = lambda x, half, top: [(x, half, -5), (x, half * 0.9, (top - 5) / 2), (x, half * 0.5, top), (x, -half * 0.5, top), (x, -half * 0.9, (top - 5) / 2), (x, -half, -5)]
    m.loft([foot(-7.6, 3.4, 0.6), foot(-3, 4.4, 2.6), foot(5, 4.6, 1.6), foot(11, 5.2, -0.8), foot(16, 4.6, -1.8), foot(18.4, 2.6, -3.2)], "leather", shade=0.72)
    sole = [(-8.4, -3.6), (-2, -4.2), (4, -4.2), (11, -5.8), (16.4, -5), (19, -2.6), (19, 2.6), (16.4, 5), (11, 5.8), (4, 4.2), (-2, 4.2), (-8.4, 3.6)]
    return m.loft([[(x, y, -6.5) for x, y in sole], [(x, y, -4.6) for x, y in sole]], "rubber", shade=0.8)


@model
def stump():
    m = Mesh(3)
    m.loft([six(5, -6, 6, -5.5, 5.5), six(-1, -7.4, 7.4, -6.6, 7), six(-8, -6.6, 6.8, -5.8, 6.2)], "canvas", mask=1, caps=(True, False))
    m.loft([ring(-6, 5.8, 5.6, 0.5), ring(-10, 5.2, 5.2, 0.5), ring(-11, 2.6, 2.6, 0.5)], "meat")
    m.tube((0, 0, -9), (1, 1, -14), 1.8, 1.5, "bone_white", 5)
    return m


@model
def strap():          # drag strap, 1 cm long upwards: stretched between a hand and a collar
    return Mesh(3).box((-0.5, -1.7, 0), (0.5, 1.7, 1), "webbing", shade=0.7)


@model
def severed_arm():
    return Mesh(3).put(MODELS["upper_arm"], (0, -32, 6), 90, pitch=90).put(MODELS["forearm"], (0, -1, 6), 90, pitch=90).tube((0, -30, 6), (0, -38, 6), 5, 3.4, "meat").tube((0, -34, 6), (0, -42, 6), 1.7, 1.5, "bone_white", 5)


@model
def severed_leg():
    return Mesh(3).put(MODELS["thigh"], (0, -42, 8), 90, pitch=90).put(MODELS["shin"], (0, -4, 8), 90, pitch=90).put(MODELS["boot"], (0, 32, 8), 90, pitch=60).tube((0, -40, 8), (0, -48, 8), 7, 4.4, "meat").tube((0, -44, 8), (0, -53, 8), 2.2, 1.9, "bone_white", 5)


@model
def view_arm():       # the player's own forearm: the wrist joint at 0, the arm running back
    m = Mesh(4)
    along = lambda x, y, up, down: [(x, y * a, up * b if b > 0 else -down * b) for a, b in ((1, 0.35), (0.5, 1), (-0.5, 1), (-1, 0.35), (-1, -0.4), (-0.45, -1), (0.45, -1), (1, -0.4))]
    m.loft([along(-36, 6.6, 6, -6), along(-26, 6.4, 6, -6.4), along(-19, 5.4, 4.7, -5.2), along(-15, 5.6, 5.1, -5.2), along(-8, 4.2, 3.7, -3.9)], "canvas", mask=1)
    m.loft([along(-10, 4.7, 4.1, -4.3), along(-5, 4.0, 3.4, -3.6), along(-3, 3.4, 2.7, -2.9)], "canvas", mask=1, shade=0.68)   # cuff
    m.loft([along(-3.6, 3.2, 2.4, -2.6), along(1, 4.1, 2.8, -2.8), along(5, 4.0, 2.4, -2.6)], "skin", shade=1.0)
    for i, y in enumerate((-2.9, -1.0, 0.9, 2.8)):
        m.box((4.5, y - 0.85, -2.2), (8.2, y + 0.85, 1.6), "skin", shade=0.9 + 0.1 * (i % 2))
        m.box((6.2, y - 0.85, 1.2), (8.4, y + 0.85, 5.4), "skin", shade=0.8 + 0.1 * (i % 2))
    return m.tube((0.5, -3.6, 0.6), (5.2, -5, 3.4), 1.25, 0.95, "skin", 5, shade=0.95)                             # thumb


# ---- Guns: invented, but built the way real ones are. The grip is at 0. Moving parts are separate ----

def gun(name, sight, muzzle, eject, mag, left, bolt=0.0, right=(0, 0, -4), ahead=0.0):
    """Points on the gun: sight line height, muzzle, ejection port, magazine well, left hand, how far the bolt runs, right hand, and how much further from the eye it is held."""
    POINTS[name] = {"Sight": sight, "Muzzle": muzzle, "Eject": eject, "Mag": mag, "Left": left, "Right": right, "Bolt": bolt, "Ahead": ahead}


@model
def pistol():
    m = Mesh(6)
    m.extrude([(-3.2, 1.2), (-4.6, -9.2), (0.2, -9.8), (1.6, -1.4), (6.6, -1.4), (7.4, 1.2)], -1.3, 1.3, "gunmetal", shade=0.8)
    m.extrude([(-3.7, -1), (-4.7, -8.4), (-0.2, -8.8), (0.9, -1)], -1.75, 1.75, "wood_stock")
    m.extrude([(1.4, -1.2), (1.8, -4.4), (5.6, -4.4), (6.6, -1.2), (6, -1.2), (5.2, -3.8), (2.3, -3.8), (2, -1.2)], -0.4, 0.4, "gunmetal")
    m.box((2.8, -0.3, -3.4), (3.5, 0.3, -1.2), "steel_worn")
    m.tube((7, 0, 2.6), (15.4, 0, 2.6), 0.95, tile="steel_worn", n=8, shade=0.6)
    gun("pistol", 5.0, (15.6, 0, 2.6), (4, 1.6, 3.8), (-2.2, 0, -6), (1, -2.4, -6), 3.6, (-1.6, 0, -4.4))
    return m


@model
def pistol_bolt():    # the slide
    m = Mesh(6)
    m.box((-4.6, -1.4, 1.2), (13.6, 1.4, 4.2), "gunmetal", taper=(1, 0.8))
    for i in range(4):
        m.box((-4 + i * 0.9, -1.5, 1.6), (-3.6 + i * 0.9, 1.5, 3.8), "gunmetal", shade=0.55)
    m.box((3.0, 0.4, 3.0), (6.4, 1.52, 4.3), "steel_worn", shade=0.7)
    return m.box((12, -0.25, 4.2), (13, 0.25, 5.2), "steel_worn").box((-4.4, -1.0, 4.2), (-3.6, -0.35, 5.2), "gunmetal").box((-4.4, 0.35, 4.2), (-3.6, 1.0, 5.2), "gunmetal")


@model
def pistol_mag():
    return Mesh(6).box((-1.6, -0.9, -4.6), (1.6, 0.9, 3.6), "steel_worn", shift=(1, 0)).box((-2, -1.2, -5.2), (2, 1.2, -4.4), "gunmetal")


@model
def rifle():
    m = Mesh(4)
    # One piece of wood from butt to fore-end.
    m.extrude([(-33, -1.2), (-33.6, -12.4), (-30, -12.8), (-9, -5.2), (-4, -7.4), (-1.4, -6.6), (3, -2.6), (18, -2.8), (44, -1.2), (44, 1.2), (3, 1.2), (-3, 0.8), (-9, -0.6)], -1.7, 1.7, "wood_stock")
    m.box((-34.6, -1.8, -12.8), (-33, 1.8, -1), "gunmetal")
    m.tube((-1, 0, 2.0), (17, 0, 2.0), 1.75, tile="gunmetal", n=8).tube((17, 0, 2.0), (66, 0, 2.2), 1.15, 0.85, "gunmetal", 8, shade=0.9)
    m.tube((63.5, 0, 2.2), (69, 0, 2.2), 1.25, tile="steel_worn", n=8, shade=0.7)
    for x in (26, 42):
        m.box((x - 1, -2.0, -3), (x + 1, 2.0, 3.4), "gunmetal", shade=1.1)
    m.extrude([(-1.5, -2.4), (-1, -6.2), (4.6, -6.2), (6, -2.4), (5.4, -2.4), (4.2, -5.6), (-0.4, -5.6), (-0.9, -2.4)], -0.45, 0.45, "gunmetal")
    m.box((1.6, -0.3, -5), (2.3, 0.3, -2.2), "steel_worn")
    m.box((5.6, -1.5, -5.6), (14.4, 1.5, -2), "gunmetal", taper=(1.1, 1))
    m.box((64, -0.25, 3), (65.2, 0.25, 6.2), "steel_worn").box((63, -1.3, 2.6), (63.6, -0.9, 6.4), "gunmetal").box((63, 0.9, 2.6), (63.6, 1.3, 6.4), "gunmetal")
    m.box((18, -1.2, 3), (24, 1.2, 4.8), "gunmetal", taper=(0.9, 0.9)).box((18, -1.2, 4.6), (18.8, -0.4, 6.2), "gunmetal").box((18, 0.4, 4.6), (18.8, 1.2, 6.2), "gunmetal")
    m.tube((14, -2.2, -5), (40, -2.2, -4), 0.5, tile="leather", n=4)
    gun("rifle", 6.0, (69.5, 0, 2.2), (8, 2.0, 3.0), (10, 0, -4), (27, 0, -3.4), 9.5, (-4.5, 0, -4.5))
    return m


@model
def rifle_bolt():
    return Mesh(4).tube((-5, 0, 2.2), (9, 0, 2.2), 1.05, tile="steel_worn", n=8).tube((-1.6, 0, 2.2), (-2.6, 5.2, -0.4), 0.5, tile="steel_worn", n=5).tube((-2.5, 4.6, -0.2), (-2.7, 6.6, -1.1), 1.05, 0.9, "steel_worn", 6)


@model
def rifle_mag():
    return Mesh(4).box((-3.6, -1.1, -4.6), (3.6, 1.1, 2.6), "steel_worn", taper=(1.05, 1), shade=0.8)


@model
def smg():
    m = Mesh(5)
    m.tube((-11, 0, 2.2), (17, 0, 2.2), 2.1, tile="gunmetal", n=8)
    m.tube((17, 0, 2.2), (31, 0, 2.2), 1.75, tile="steel_worn", n=8, shade=0.75).tube((31, 0, 2.2), (34, 0, 2.2), 1.0, tile="steel_worn", n=8, shade=0.6)
    for x in range(19, 31, 3):                                                                                       # cooling slots
        m.box((x, -1.9, 1.5), (x + 1.5, 1.9, 2.9), "rubber", shade=0.35)
    m.extrude([(-3, 0.6), (-3.6, -1.6), (-5.6, -9.6), (-1.6, -10.2), (0.8, -2.4), (9, -2.4), (10.5, 0.6)], -1.35, 1.35, "gunmetal", shade=0.85)
    m.extrude([(-3.9, -2), (-5.7, -9), (-2, -9.5), (-0.2, -2)], -1.75, 1.75, "rubber", shade=1.4)
    m.extrude([(1, -2.2), (1.3, -5.2), (5.6, -5.2), (6.6, -2.2), (6, -2.2), (5.2, -4.6), (1.9, -4.6), (1.6, -2.2)], -0.4, 0.4, "gunmetal").box((2.6, -0.3, -4.2), (3.3, 0.3, -2), "steel_worn")
    m.box((11, -2.2, -4), (15.6, 2.2, 1.4), "gunmetal", shade=1.1)                                                   # magazine well, below
    for y in (-1.6, 1.6):                                                                                            # wire stock
        m.tube((-10, y, 2.4), (-27, y, 1.4), 0.5, tile="steel_worn", n=4)
        m.tube((-27, y, 1.6), (-29, y, -8.6), 0.5, tile="steel_worn", n=4)
    m.box((-30, -2.4, -9.6), (-28, 2.4, -7.6), "steel_worn")
    m.box((28.4, -0.3, 4), (29.4, 0.3, 6.6), "steel_worn").box((-3.2, -1.4, 4), (-2.4, -0.45, 6.6), "gunmetal").box((-3.2, 0.45, 4), (-2.4, 1.4, 6.6), "gunmetal").box((-3.6, -1.4, 3.8), (-1.2, 1.4, 4.6), "gunmetal")
    gun("smg", 6.3, (34.6, 0, 2.2), (6, 2.2, 3.2), (13.3, 0, -4), (22, -0.5, -0.6), 5.5, (-2.4, 0, -4.6))
    return m


@model
def smg_bolt():
    return Mesh(5).box((4, 1.2, 1.6), (9, 2.2, 3.6), "steel_worn").tube((8, 1.8, 2.6), (8, 5, 2.9), 0.55, tile="steel_worn", n=5)


@model
def smg_mag():
    m = Mesh(5)
    for i in range(4):                                                                                               # a slight curve
        x = 0.35 * i * i * 0.6
        m.box((-1.7 + x, -1.0, -5.2 * (i + 1) + 4), (1.7 + x, 1.0, -5.2 * i + 4), "steel_worn", shift=(-0.3 * i, 0), shade=0.8 + 0.1 * (i % 2))
    return m


@model
def mg():
    m = Mesh(4)
    m.box((-13, -3.0, -2.2), (19, 3.0, 4.6), "gunmetal", taper=(1, 0.86))
    m.box((-9, -2.7, 4.6), (13, 2.7, 6.2), "gunmetal", taper=(0.94, 0.8), shade=1.15)                                # feed cover
    m.extrude([(-12, 3), (-12.6, -1.6), (-33, -7.6), (-34, 3.2), (-22, 4)], -1.9, 1.9, "wood_stock").box((-35.4, -2.1, -8), (-33.6, 2.1, 3.8), "gunmetal")
    m.extrude([(-6, -2), (-8, -10.8), (-4.2, -11.4), (-1.6, -2)], -1.6, 1.6, "wood_stock", shade=0.8)
    m.extrude([(-2.4, -2), (-2.2, -5.4), (2.6, -5.4), (3.6, -2), (3, -2), (2.1, -4.8), (-1.6, -4.8), (-1.8, -2)], -0.45, 0.45, "gunmetal").box((-0.6, -0.3, -4.4), (0.1, 0.3, -2), "steel_worn")
    m.tube((19, 0, 1.8), (52, 0, 1.8), 2.5, tile="steel_worn", n=8, shade=0.7).tube((52, 0, 1.8), (62, 0, 1.8), 1.15, tile="gunmetal", n=8).tube((60, 0, 1.8), (66, 0, 1.8), 1.5, 2.2, "gunmetal", 8, shade=0.8)
    for x in range(22, 50, 5):
        m.box((x, -2.7, 0.8), (x + 2.6, 2.7, 2.9), "rubber", shade=0.35).box((x, -1.1, -0.9), (x + 2.6, 1.1, 4.5), "rubber", shade=0.35)
    for y in (-1, 1):                                                                                                # bipod, folded back
        m.tube((48, y * 1.6, -1), (24, y * 3.4, -4.4), 0.75, tile="gunmetal", n=5).box((22, y * 3.4 - 1.1, -5.4), (25, y * 3.4 + 1.1, -4), "gunmetal")
    m.extrude([(6, 6), (7, 9.8), (15, 9.8), (16, 6), (15, 6), (14.4, 9), (7.6, 9), (7, 6)], -0.7, 0.7, "gunmetal")   # carrying handle, to one side
    m.box((50, -0.3, 4), (51.2, 0.3, 8.6), "steel_worn").box((-7, -1.5, 6), (-6.2, -0.5, 8.6), "gunmetal").box((-7, 0.5, 6), (-6.2, 1.5, 8.6), "gunmetal")
    gun("mg", 8.3, (66.6, 0, 1.8), (4, 3.2, 2.0), (4.5, -4, -2.5), (17, -1, -3.6), 6.0, (-4.8, 0, -5), 9.0)
    return m


@model
def mg_bolt():
    return Mesh(4).box((5, 2.4, 0.8), (11, 3.3, 3.2), "steel_worn").tube((10, 3, 2), (10, 6.4, 2.2), 0.7, tile="steel_worn", n=5)


@model
def mg_mag():                                                                                                        # a belt box hung on the left
    m = Mesh(4).box((-6, -6.5, -9), (7, 2.6, 2), "paint_green").box((-6.4, -6.9, 1.4), (7.4, 3, 2.6), "paint_green", shade=1.15)
    for i in range(4):
        m.tube((-1, -2.4 + i * 1.5, 3.4 + i * 0.75), (5.6, -2.4 + i * 1.5, 3.4 + i * 0.75), 0.55, tile="brass", n=5)
    return m


@model
def shell():
    return Mesh(8).tube((-1.6, 0, 0), (1.6, 0, 0), 0.5, 0.42, "brass", 6)


@model
def flash():                                                                                                         # crossed star of flame
    m = Mesh(8)
    for k in range(3):
        a = math.pi * k / 3
        u = (0, math.cos(a), math.sin(a))
        p = lambda x, r: (x, u[1] * r, u[2] * r)
        m.face([p(0, 0), p(7, 3.4), p(26, 0), p(7, -3.4)], "plain")
    for k in range(5):
        a = 2 * math.pi * k / 5 + 0.3
        m.face([(1, 0, 0), (4, 2.2 * math.cos(a - 0.35), 2.2 * math.sin(a - 0.35)), (5, 11 * math.cos(a), 11 * math.sin(a)), (4, 2.2 * math.cos(a + 0.35), 2.2 * math.sin(a + 0.35))], "plain")
    return m


@model
def chip():
    return Mesh(8).solid([[(1, 0, 0), (-.6, .9, 0), (0, 0, .8)], [(1, 0, 0), (-.6, -.9, 0), (0, 0, .8)], [(-.6, .9, 0), (-.6, -.9, 0), (0, 0, .8)], [(1, 0, 0), (-.6, .9, 0), (-.6, -.9, 0)]], "plain")


@model
def puff():                                                                                                          # a lump of dust or blood
    m = Mesh(4)
    r = [(10 * math.sin(math.pi * i / 4), 10 * math.cos(math.pi * i / 4)) for i in range(5)]
    rings = [[(a * math.cos(2 * math.pi * k / 6 + i * .5), a * math.sin(2 * math.pi * k / 6 + i * .5), z) for k in range(6)] for i, (a, z) in enumerate(r[1:4])]
    m.loft(rings, "plain")
    return m


@model
def hole():
    m = Mesh(8)
    pts = [((1.0 if i % 2 else 0.55) * math.cos(math.pi * i / 5) * 4, (1.0 if i % 2 else 0.6) * math.sin(math.pi * i / 5) * 4) for i in range(10)]
    return m.face([(0, y, z) for y, z in pts], "plain", (1, 0, 0), shade=0.5).face([(0.05, y * .45, z * .45) for y, z in pts], "plain", (1, 0, 0), shade=0.05)


# ---- Things lying about ----

@model
def item_box():
    return Mesh(3).box((-9, -12, 0), (9, 12, 9), "webbing").box((-9.4, -12.4, 7), (9.4, 12.4, 9.6), "webbing", shade=1.15).box((9, -2, 4), (9.8, 2, 8), "brass")


@model
def item_medical():
    m = Mesh(3).box((-8, -12, 0), (8, 12, 10), "white_steel", taper=(0.94, 0.96))
    for a, b in (((-1.6, -5), (1.6, 5)), ((-5, -1.6), (5, 1.6))):
        m.box((a[0], a[1], 9.9), (b[0], b[1], 10.3), "blood", shade=1.5)
    return m.box((8, -4, 6), (9.4, 4, 7.4), "rubber")


@model
def item_ammo():
    m = Mesh(3).box((-7, -12, 0), (7, 12, 13), "paint_green").box((-7.5, -12.5, 11.5), (7.5, 12.5, 14), "paint_green", shade=1.15)
    return m.extrude([(-1, 14), (-1, 16.4), (1, 16.4), (1, 14)], -6, 6, "gunmetal").box((-7.3, -3, 3), (-6.9, 3, 7), "brass")


@model
def item_mag():
    return Mesh(5).put(MODELS["smg_mag"], (0, 0, 1.2), 0, pitch=90)


@model
def item_organ():
    m = Mesh(3).tube((0, 0, 0), (0, 0, 2.5), 8, tile="gunmetal", n=8).tube((0, 0, 2.5), (0, 0, 15), 7.4, tile="glass", n=8, shade=1.3).tube((0, 0, 15), (0, 0, 18), 8, tile="gunmetal", n=8)
    return m.loft([ring(4, 7.7, 7.7, .4), ring(11, 7.7, 7.7, .4)], "meat")


# ---- Medical machines. Each fills the box the game gives it ----

@model
def operating_table():   # 200 x 80 x 85
    m = Mesh(1.5)
    m.box((-100, -40, 74), (100, 40, 80), "steel_worn").box((-96, -36, 80), (58, 36, 85), "leather", shade=0.8).box((-98, -18, 80), (-76, 18, 87), "leather", shade=1.1)
    m.box((-34, -22, 8), (34, 22, 74), "white_steel", taper=(0.7, 0.8)).box((-70, -34, 0), (70, 34, 8), "gunmetal")
    m.box((60, -32, 80), (98, 32, 82), "steel_worn", shade=1.2)
    for i, y in enumerate((-22, -10, 2, 14)):
        m.box((66, y, 82), (90, y + 2.4 + i % 2, 83.2), "white_steel")
    m.box((-96, -37, 60), (20, -36, 80), "blood", shade=0.8)
    for x in (-30, 34):
        m.box((x, -40.6, 70), (x + 6, 40.6, 86.4), "leather", shade=0.7)
    return m.grime(0.6, 70)


@model
def lamp():              # hangs over the table, from a pole behind it
    m = Mesh(1.5).tube((0, 62, 0), (0, 62, 232), 3.4, tile="steel_worn", n=6).tube((0, 62, 228), (0, 6, 238), 2.6, tile="steel_worn", n=6).tube((0, 0, 238), (0, 0, 226), 6, 27, "white_steel", 8)
    m.tube((0, 0, 226), (0, 0, 225), 24, tile="plain", n=8)
    return m.box((-26, 44, 0), (26, 80, 5), "gunmetal")


@model
def supply_cabinet():    # 50 x 120 x 190
    m = Mesh(1.5).box((-25, -60, 0), (22, 60, 190), "paint_green").box((22, -57, 100), (23.5, 57, 186), "glass").box((21, -58, 8), (24, -1, 94), "paint_green", shade=1.15).box((21, 1, 8), (24, 58, 94), "paint_green", shade=1.1)
    for z in (118, 142, 166):
        m.box((22, -57, z), (25, 57, z + 3), "gunmetal")
    for y, z, t in ((-46, 121, "item"), (-20, 121, "brass"), (6, 121, "white_steel"), (34, 145, "webbing"), (-40, 145, "blood"), (10, 145, "brass"), (-30, 169, "white_steel"), (22, 169, "webbing")):
        m.box((22.6, y, z), (24.4, y + 17, z + 11), "webbing" if t == "item" else t)
    for y in (-8, 8):
        m.box((24, y - 1.2, 40), (26, y + 1.2, 62), "steel_worn")
    return m.box((23, 26, 72), (24.6, 50, 86), "warning").grime(0.6, 80)


@model
def organ_printer():     # 50 x 100 x 130
    m = Mesh(1.5).box((-25, -50, 0), (25, 50, 52), "white_steel").box((-25, -50, 52), (-6, 50, 122), "white_steel", shade=0.85).box((-25, -50, 118), (22, 50, 130), "gunmetal")
    m.box((-6, -46, 52), (20, 14, 55), "steel_worn").box((14, -48, 55), (16, 16, 118), "glass", shade=1.4)
    m.box((-6, -46, 98), (12, 14, 103), "gunmetal", shade=1.2).tube((3, -16, 98), (3, -16, 74), 3.5, 1, "brass", 6).loft([[(x + 3, y - 16, z) for x, y, z in ring(z, a, a, .5)] for z, a in ((55, 7), (62, 10), (69, 6))], "meat")
    m.face([(-5.8, 20, 84), (-5.8, 46, 84), (-5.8, 46, 108), (-5.8, 20, 108)], "screen", (1, 0, 0), fit=True, shade=1.6)
    for i in range(3):
        m.tube((12, 22 + i * 10, 52), (12, 22 + i * 10, 76), 4, tile=("blood", "bone_white", "meat")[i], n=6)
    return m.box((25, -40, 14), (25.8, 0, 42), "warning").grime(0.6, 60)


@model
def body_machine():      # 60 x 120 x 230
    m = Mesh(1.2).box((-30, -60, 0), (30, 60, 34), "gunmetal").box((-30, -60, 196), (30, 60, 230), "gunmetal", taper=(0.8, 0.86)).box((-30, -60, 34), (-12, 60, 196), "steel_worn", shade=0.8)
    m.tube((4, 0, 34), (4, 0, 196), 27, tile="glass", n=8, shade=1.25)
    for y in (-46, 46):
        m.tube((8, y, 34), (8, y, 196), 7, tile="rust", n=6).tube((8, y, 120), (6, y * .5, 128), 3.4, tile="rubber", n=5)
    m.loft([[(x + 4, y, z) for x, y, z in ring(z, 27.6, 27.6, .41)] for z in (108, 116)], "gunmetal", caps=(False, False))
    m.box((30, -26, 8), (31.5, 26, 26), "warning").face([(30.6, -14, 201), (30.6, 14, 201), (27.4, 14, 222), (27.4, -14, 222)], "screen", (1, 0, 0), fit=True, shade=1.6)
    return m.grime(0.6, 90)


@model
def brain_storage():     # 60 x 140 x 160
    m = Mesh(1.5).box((-30, -70, 0), (30, 70, 46), "white_steel").box((-30, -70, 46), (-14, 70, 160), "gunmetal").box((-30, -70, 150), (28, 70, 160), "gunmetal").box((-14, -70, 96), (26, 70, 101), "steel_worn")
    for z in (46, 101):
        for y in (-48, -16, 16, 48):
            m.tube((8, y, z), (8, y, z + 6), 13, tile="gunmetal", n=8).tube((8, y, z + 6), (8, y, z + 38), 12, tile="glass", n=8, shade=1.35).tube((8, y, z + 38), (8, y, z + 44), 13, tile="gunmetal", n=8)
            m.loft([[(x + 8, q + y, k) for x, q, k in ring(k, a, a, .4)] for k, a in ((z + 14, 6), (z + 22, 12.3), (z + 28, 8))], "meat", shade=1.2)
    return m.box((30, -60, 12), (31, -20, 34), "warning").face([(30.2, 10, 10), (30.2, 44, 10), (30.2, 44, 36), (30.2, 10, 36)], "screen", (1, 0, 0), fit=True, shade=1.6).grime(0.6, 60)


@model
def turret_post():       # a tripod, 100 high, scaled to fit
    m = Mesh(2).tube((0, 0, 40), (0, 0, 100), 5, tile="gunmetal", n=6)
    for a in (0, 120, 240):
        c, s = math.cos(math.radians(a + 60)), math.sin(math.radians(a + 60))
        m.tube((0, 0, 62), (c * 40, s * 40, 2), 3.2, 2.4, "steel_worn", 5).box((c * 40 - 6, s * 40 - 6, 0), (c * 40 + 6, s * 40 + 6, 3), "gunmetal")
    return m


@model
def turret_head():       # turns and tilts about 0
    m = Mesh(2).box((-24, -9, -12), (18, 9, 10), "gunmetal").box((-14, -8, 10), (14, 8, 14), "gunmetal", shade=1.15)
    m.box((14, -26, -16), (18, -4, 20), "paint_green", taper=(1, 0.8), mask=0.5).box((14, 4, -16), (18, 26, 20), "paint_green", taper=(1, 0.8), mask=0.5)
    m.box((-10, -26, -12), (12, -9, 8), "paint_green").tube((-24, -7, 0), (-34, -7, -3), 1.6, tile="wood_stock", n=5).tube((-24, 7, 0), (-34, 7, -3), 1.6, tile="wood_stock", n=5)
    return m.tube((18, 0, 0), (56, 0, 0), 3.6, tile="steel_worn", n=8, shade=0.7).tube((56, 0, 0), (74, 0, 0), 1.7, tile="gunmetal", n=8).tube((72, 0, 0), (80, 0, 0), 2, 3, "gunmetal", 8)


@model
def camera_head():
    return Mesh(3).box((-14, -7, -7), (10, 7, 7), "white_steel", shade=0.8).box((-12, -8, 7), (16, 8, 8.5), "gunmetal", mask=0.6).tube((10, 0, 0), (16, 0, 0), 5, 5.6, "gunmetal", 8).tube((15.4, 0, 0), (16.2, 0, 0), 4.4, tile="glass", n=8)


@model
def zone_ring():         # radius 100, stretched to the zone: a painted line on the ground
    m = Mesh(1)
    for i in range(48):
        if i % 4 == 3:
            continue
        a, b = 2 * math.pi * i / 48, 2 * math.pi * (i + 1) / 48
        m.face([(r * math.cos(t), r * math.sin(t), 0) for r, t in ((97.5, a), (100, a), (100, b), (97.5, b))], "plain", (0, 0, 1), mask=1, shade=.8)
    return m


@model
def flagpole():
    m = Mesh(1.5).tube((0, 0, 0), (0, 0, 800), 7, 4, "steel_worn", 6).tube((0, 0, 0), (0, 0, 24), 26, 18, "concrete", 8)
    for i in range(4):                                                                                               # a torn flag
        a, b = i * 45, (i + 1) * 45
        w = lambda y: 14 * math.sin(y / 34)
        m.face([(w(a), a + 5, 680 + a * .12), (w(b), b + 5, 680 + b * .12 + (22 if i == 3 else 0)), (w(b), b + 5, 780 - b * .1), (w(a), a + 5, 780 - a * .1)], "cloth", mask=1)
        m.face([(w(a), a + 5, 680 + a * .12), (w(b), b + 5, 680 + b * .12 + (22 if i == 3 else 0)), (w(b), b + 5, 780 - b * .1), (w(a), a + 5, 780 - a * .1)][::-1], "cloth", mask=1)
    return m


# ---- The field. Cover keeps the size of the greybox it replaces ----

def bags(length, depth, height, seed=3):
    """A wall of sandbags along x, bottom at 0."""
    import random
    r = random.Random(seed)
    m = Mesh(1.6)
    layers = max(1, round(height / 20))
    h = height / layers
    for k in range(layers):
        n = max(2, round(length / 52))
        w = length / n
        inset = depth * 0.05 * k
        for i in range(-1 if k % 2 else 0, n):
            a = -length / 2 + (i + (0.5 if k % 2 else 0)) * w
            lo, hi = max(a, -length / 2), min(a + w, length / 2)
            if hi - lo < 8:
                continue
            c, half, d = (lo + hi) / 2, (hi - lo) / 2 + 1, depth / 2 - inset + r.uniform(-2, 1)
            z = k * h
            rings = [[(c + half * e, y * f, z + q) for y, q in ((-d, h * .35), (-d * .82, h * 1.04), (d * .82, h * 1.04), (d, h * .35), (d * .85, 0), (-d * .85, 0))] for e, f in ((-1, .82), (-.72, 1), (.72, 1), (1, .82))]
            m.loft(rings, "sandbag", shade=r.uniform(.78, 1.05))
    return m.grime(0.6, height * .7)


MODELS["sandbags_300"] = bags(300, 60, 100)
MODELS["sandbags_260"] = bags(260, 60, 100, 5)
MODELS["sandbags_low"] = bags(300, 60, 45, 9)


@model
def barrier():           # concrete, 260 x 80 x 100
    m = Mesh(1).extrude([(-40, 0), (-40, 14), (-18, 40), (-11, 100), (11, 100), (18, 40), (40, 14), (40, 0)], -130, 130, "concrete")
    out = Mesh(1).put(m, yaw=90)
    return out.box((-100, -11.4, 78), (-40, 11.4, 92), "warning", shade=0.9).tube((-90, 0, 98), (-90, 3, 108), 1.6, tile="rust", n=4).tube((90, 0, 98), (86, 0, 109), 1.6, tile="rust", n=4).grime(0.55, 60)


@model
def crates():            # 200 x 200 x 240
    m = Mesh(1)

    def crate(x, y, z, a, b, h, yaw):
        c = Mesh(1).box((-a / 2, -b / 2, 0), (a / 2, b / 2, h), "planks")
        for s in (-1, 1):
            for e in (4, h - 12):
                c.box((-a / 2 - 1.6, s * (b / 2 + 1.4) - 1.4, e), (a / 2 + 1.6, s * (b / 2 + 1.4) + 1.4, e + 9), "planks", shade=0.75)
                c.box((s * (a / 2 + 1.4) - 1.4, -b / 2 - 1.6, e), (s * (a / 2 + 1.4) + 1.4, b / 2 + 1.6, e + 9), "planks", shade=0.75)
        m.put(c, (x, y, z), yaw)
    crate(-2, -46, 0, 188, 98, 118, 0)
    crate(-46, 50, 0, 98, 92, 120, 0)
    crate(48, 50, 0, 88, 92, 112, 0)
    crate(-30, -14, 121, 128, 150, 112, 0)
    m.box((26, 8, 113), (92, 90, 168), "paint_green").box((38, -88, 119), (92, -20, 172), "tarp", taper=(.8, .8)).box((40, -80, 172), (84, -30, 205), "paint_green")
    return m.grime(0.6, 90)


@model
def berm():              # earth bank, 160 x 2200 x 260
    import random
    r = random.Random(4)
    m = Mesh(0.6)
    n = 11
    rows = []
    for i in range(n + 1):
        y = -1100 + 2200 * i / n
        e = 0.25 if i in (0, n) else 1
        rows.append([(-95, y, -4), (-80 + r.uniform(-6, 4), y, 120 * e), (-34 + r.uniform(-10, 10), y, (262 + r.uniform(-14, 6)) * e), (34 + r.uniform(-10, 10), y, (262 + r.uniform(-14, 6)) * e), (80 + r.uniform(-4, 6), y, 120 * e), (95, y, -4)])
    m.loft(rows, "mud")
    m.tris = [(p, uv, T["grass"] if newell(list(p))[2] > .6 else layer, s, mask) for p, uv, layer, s, mask in m.tris]
    return m.grime(0.65, 120)


@model
def wheel():             # standing, axle along y
    m = Mesh(1.4).tube((0, -13, 0), (0, 13, 0), 46, tile="tread", n=10, captile="rubber")
    for y in (-13.6, 13.6):
        m.tube((0, y - .8, 0), (0, y + .8, 0), 25, tile="paint_green", n=8, shade=0.8).tube((0, y * 1.16 - 1, 0), (0, y * 1.16 + 1, 0), 9, tile="gunmetal", n=6)
    return m


def truck(wreck):
    """A three-axle army lorry, 690 x 235 x 275: bonnet in front, tarpaulin over the bed."""
    m = Mesh(1)
    paint, metal = ("rust", "rust") if wreck else ("paint_green", "gunmetal")
    drop = -22 if wreck else 0
    up = lambda z: z + drop
    m.box((-330, -42, up(66)), (322, -26, up(86)), metal).box((-330, 26, up(66)), (322, 42, up(86)), metal)                      # frame
    # Bonnet, sloping forward, between the wings.
    m.loft([[(x, y * w, up(z)) for y, z in ((-1, 84), (-1, 142 * a), (-.72, 158 * a), (.72, 158 * a), (1, 142 * a), (1, 84))] for x, w, a in ((168, 62, 1), (316, 52, .93))], paint)
    m.box((316, -46, up(88)), (321, 46, up(142)), "gunmetal", shade=.7)
    for y in range(-40, 41, 10):
        m.box((321, y - 1.8, up(90)), (323, y + 1.8, up(140)), paint, shade=.9)
    m.box((330, -112, up(62)), (344, 112, up(82)), metal).box((320, -40, up(66)), (332, -30, up(80)), metal).box((320, 30, up(66)), (332, 40, up(80)), metal)
    for s in (-1, 1):
        y0, y1 = sorted((s * 62, s * 114))
        m.loft([[(x, y0, up(z)), (x, y1, up(z)), (x, y1, up(z - 5)), (x, y0, up(z - 5))] for x, z in ((338, 104), (306, 122), (216, 122), (172, 84), (90, 72))], paint, shade=.9)
        if not wreck:
            m.tube((322, s * 80, up(134)), (334, s * 80, up(134)), 11, 12, "gunmetal", 8).tube((334, s * 80, up(134)), (335, s * 80, up(134)), 10, tile="white_steel", n=8, shade=1.3)
        m.box((100, y0 if s > 0 else y0 + 8, up(56)), (164, y1 - 8 if s > 0 else y1, up(62)), "steel_worn")                          # step
    # Cab.
    m.box((62, -104, up(84)), (170, 104, up(162)), paint).box((66, -102, up(228)), (166, 102, up(238)), paint, taper=(.94, .95))
    for x, y in ((166, -100), (166, 100), (66, -100), (66, 100)):
        m.box((x - 5, y - 4, up(162)), (x + 4, y + 4, up(229)), paint, shade=.9)
    m.box((162, -5, up(162)), (168, 5, up(229)), paint)
    m.box((62, -102, up(162)), (68, 102, up(229)), paint, shade=.85)
    if not wreck:
        m.box((163.5, -96, up(164)), (165, -5, up(227)), "glass").box((163.5, 5, up(164)), (165, 96, up(227)), "glass")
        for s in (-1, 1):
            m.box((72, s * 101 - .6, up(164)), (160, s * 101 + .6, up(227)), "glass").box((174, s * 118 - 2, up(168)), (178, s * 118 + 12 * s, up(196)) if s > 0 else (178, s * 118 + 2, up(196)), "gunmetal")
    for s in (-1, 1):
        m.box((98, s * 105 - 1.5, up(134)), (112, s * 105 + 1.5, up(138)), "steel_worn").box((166, s * 104 - .8, up(88)), (167, s * 104 + .8, up(228)), "rubber")
    m.box((78, -80, up(108)), (120, 80, up(120)), "leather", shade=.8)
    # Bed with stakes, and the tarpaulin over its hoops.
    m.box((-338, -116, up(100)), (50, 116, up(110)), "planks" if not wreck else "rust")
    for s in (-1, 1):
        m.box((-338, s * 114 - 3, up(110)), (50, s * 114 + 3, up(168)), "planks", shade=.8 if not wreck else .55)
        for x in range(-330, 51, 76):
            m.box((x - 4, s * 118 - 3, up(96)), (x + 4, s * 118 + 3, up(172)), paint, shade=.8)
    m.box((44, -116, up(110)), (50, 116, up(172)), "planks", shade=.75).box((-341, -114, up(110)), (-336, 114, up(166)), paint, shade=.9)
    hoop = [(-116, 168), (-112, 226), (-84, 262), (0, 274), (84, 262), (112, 226), (116, 168)]
    if wreck:
        for x in (-330, -204, -80, 44):
            for (ya, za), (yb, zb) in zip(hoop, hoop[1:]):
                m.tube((x, ya, up(za)), (x, yb, up(zb)), 2.4, tile="rust", n=4)
    else:
        spans = [(-336, 0), (-270, -5), (-204, 0), (-142, -6), (-80, 0), (-16, -5), (48, 0)]
        for (xa, da), (xb, db) in zip(spans, spans[1:]):
            for (ya, za), (yb, zb) in zip(hoop, hoop[1:]):
                q = [(xa, ya, up(za + da)), (xa, yb, up(zb + da)), (xb, yb, up(zb + db)), (xb, ya, up(za + db))]
                m.face(q, "tarp", (0, ya + yb, 60 if abs(ya + yb) < 190 else 1), shade=1 if da == 0 else .92)
        for x, e in ((48, 1), (-336, -1)):
            m.face([(x, y, up(z)) for y, z in hoop], "tarp", (e, 0, 0), shade=.55 if e < 0 else .8)
    # Fuel tank, spare wheel, wheels.
    m.tube((-6, 96, up(66)), (54, 96, up(66)), 22, tile=paint, n=8, shade=.85)
    w = MODELS["wheel"]
    if wreck:
        m.put(w, (-250, -96, 14), 12, (1, 1, 1), 90).box((214, -100, 0), (250, -72, 36), "rust").box((214, 72, 0), (250, 100, 36), "rust").box((-240, -90, 0), (-150, 90, 40), "rust", shade=.6)
    else:
        for x in (252, -120, -232):
            for s in (-1, 1):
                m.put(w, (x, s * 96, 46))
                if x < 0:
                    m.put(w, (x, s * 66, 46))
            m.box((x - 6, -80, 40), (x + 6, 80, 52), "gunmetal")
    return m.grime(0.6, 110)


MODELS["truck"] = truck(False)
MODELS["truck_wreck"] = truck(True)


@model
def tree():              # dead, shot to pieces
    m = Mesh(1).loft([[(x + sx, y, z) for x, y, z in ring(z, a, a, .5)] for z, a, sx in ((0, 26, 0), (50, 17, 2), (260, 13, 14), (460, 9, 4))], "bark")
    m.tube((4, 0, 455), (12, 4, 520), 8, 1, "planks", 4).tube((-2, 2, 455), (-8, 0, 495), 5, .6, "planks", 4)
    for a, b, r in (((10, 0, 300), (120, 40, 420), 6), ((120, 40, 420), (170, 20, 520), 3.4), ((120, 40, 420), (190, 90, 440), 2.6), ((12, 0, 230), (-70, -80, 330), 5), ((-70, -80, 330), (-90, -150, 420), 2.6), ((6, 0, 390), (-60, 60, 480), 4)):
        m.tube(a, b, r, r * .5, "bark", 4)
    return m.grime(0.6, 100)


@model
def pole():              # telegraph pole
    m = Mesh(1).tube((0, 0, 0), (0, 0, 720), 12, 8, "bark", 6).box((-6, -90, 640), (6, 90, 654), "planks", shade=.7).box((-6, -60, 590), (6, 60, 602), "planks", shade=.7)
    for y in (-82, -40, 40, 82):
        m.tube((0, y, 654), (0, y, 668), 4, 3, "white_steel", 5)
    return m.grime(0.6, 100)


@model
def wire():              # a coil of barbed wire on stakes, 300 long
    m = Mesh(2)
    for x in (-150, 0, 150):
        m.tube((x, -20, 0), (x, 6, 92), 2.6, tile="rust", n=4).tube((x, 32, 0), (x, 6, 92), 2.6, tile="rust", n=4)
    last = None
    for i in range(0, 73):
        a = i * math.pi / 4
        p = (-150 + 300 * i / 72, 6 + 34 * math.cos(a), 46 + 34 * math.sin(a))
        if last:
            m.tube(last, p, .8, tile="steel_worn", n=3, caps=(False, False), shade=.8)
        if i % 3 == 0:
            m.tube(add(p, (-4, 0, 3)), add(p, (4, 0, -3)), .6, tile="steel_worn", n=3, caps=(False, False))
        last = p
    return m


@model
def drum():
    m = Mesh(1.5).tube((0, 0, 0), (0, 0, 88), 29, tile="rust", n=10)
    for z in (28, 58, 86):
        m.tube((0, 0, z - 1.6), (0, 0, z + 1.6), 30.4, tile="rust", n=10, shade=.8)
    return m.grime(.6, 60)


@model
def rubble():
    import random
    r = random.Random(8)
    m = Mesh(1)
    for _ in range(26):
        x, y = r.gauss(0, 55), r.gauss(0, 55)
        s = r.uniform(8, 34)
        b = Mesh(1).box((-s, -s * .6, 0), (s, s * .6, s * .7), r.choice(("brick", "concrete", "concrete", "planks")), taper=(r.uniform(.5, 1), r.uniform(.5, 1)))
        m.put(b, (x, y, -4 + 22 * math.exp(-(x * x + y * y) / 3500)), r.uniform(0, 180), pitch=r.uniform(-25, 25))
    return m.grime(.6, 40)


@model
def roof():              # a sagging tin roof over a house, 860 x 660, standing on its walls
    m = Mesh(1)
    for s in (-1, 1):
        for i in range(4):
            xa, xb = -430 + 215 * i, -215 + 215 * i
            if (i, s) == (2, 1):
                m.box((xa, 40, 60), (xb, 46, 66), "planks").box((xa + 90, 40, 20), (xa + 98, 320, 26), "planks")                   # a hole, with the rafters showing
                continue
            sag = 6 if i in (1, 2) else 0
            q = [(xa, s * 330, 6), (xb, s * 330, 6), (xb, 0, 128 - sag), (xa, 0, 128 - sag)]
            m.face(q, "corrugated", (0, 0, 1), shade=.9 + .1 * (i % 2)).face([(x, y, z - 3) for x, y, z in q], "planks", (0, 0, -1), shade=.5)
    for x in (-390, 390):
        m.face([(x, -300, 0), (x, 300, 0), (x, 0, 112)], "planks", (x, 0, 0), shade=.8).face([(x * .99, -300, 0), (x * .99, 300, 0), (x * .99, 0, 112)], "planks", (-x, 0, 0), shade=.5)
    return m


@model
def boards():            # nailed over a window, 150 x 110, facing x
    m = Mesh(1).box((0, -80, 0), (3, 80, 8), "planks", shade=.8).box((0, -80, 112), (3, 80, 120), "planks", shade=.8).face([(0.5, -74, 8), (0.5, 74, 8), (0.5, 74, 112), (0.5, -74, 112)], "plain", (1, 0, 0), shade=.03)
    for i, z in enumerate((20, 48, 82)):
        k = (6, -5, 3)[i]
        m.solid([[(1, -84, z + k), (1, 84, z - k), (1, 84, z - k + 17), (1, -84, z + k + 17)], [(4.5, -84, z + k), (4.5, 84, z - k), (4.5, 84, z - k + 17), (4.5, -84, z + k + 17)], [(1, -84, z + k + 17), (1, 84, z - k + 17), (4.5, 84, z - k + 17), (4.5, -84, z + k + 17)], [(1, -84, z + k), (1, 84, z - k), (4.5, 84, z - k), (4.5, -84, z + k)]], "planks", shade=.9 + .1 * i)
    return m


@model
def ruin():              # a broken factory on the horizon, 3000 wide
    m = Mesh(.12).box((-1500, -500, 0), (600, 500, 900), "brick", skip="z").box((600, -500, 0), (1500, 500, 520), "concrete", skip="z")
    for x, h in ((-1100, 2600), (-500, 2100)):
        m.tube((x, 0, 800), (x, 0, h), 130, 95, "brick", 8)
    for i in range(6):
        a = -1500 + 350 * i
        m.face([(a, -500, 900), (a + 350, -500, 900), (a + 350, -500, 1120 if i % 3 else 940)], "brick", (0, -1, 0)).face([(a, 500, 900), (a + 350, 500, 900), (a + 350, 500, 1120)], "brick", (0, 1, 0))
        m.face([(a, -500, 900), (a + 350, -500, 1120 if i % 3 else 940), (a + 350, 500, 1120), (a, 500, 900)], "corrugated", (0, 0, 1), shade=.6)
    return m.grime(.7, 900)


@model
def hills():             # a low ridge, 12000 long
    import random
    r = random.Random(12)
    m = Mesh(.03)
    rows = [[(-6000 + 12000 * i / 12, -1800, -60), (-6000 + 12000 * i / 12, -300 + r.uniform(-200, 200), (420 + r.uniform(-160, 420)) * (0.15 if i in (0, 12) else 1)), (-6000 + 12000 * i / 12, 1800, -60)] for i in range(13)]
    for a, b in zip(rows, rows[1:]):
        for k in (0, 1):
            m.face([a[k], b[k], b[k + 1]], "grass", (0, 0, 1), shade=.8).face([a[k], b[k + 1], a[k + 1]], "grass", (0, 0, 1), shade=.75)
    return m


# ---- The skinned soldier: one mesh on one skeleton, standing with the arms down, feet at 0 ----
# Bone names follow Unreal's mannequin, so ready-made animation can be retargeted. SoldierLook.cpp uses the same order.
BONES = [("root", None, (0, 0, 0)), ("pelvis", "root", (0, 0, 92)), ("spine_01", "pelvis", (0, 0, 104)), ("spine_02", "spine_01", (0, 0, 120)),
         ("spine_03", "spine_02", (0, 0, 136)), ("neck_01", "spine_03", (0, 0, 156)), ("head", "neck_01", (0, 0, 163))]
for _s, _w in (("l", -1), ("r", 1)):
    BONES += [(f"clavicle_{_s}", "spine_03", (-1, 7 * _w, 151)), (f"upperarm_{_s}", f"clavicle_{_s}", (-1, 25 * _w, 151)), (f"lowerarm_{_s}", f"upperarm_{_s}", (-1, 25 * _w, 121)),
              (f"hand_{_s}", f"lowerarm_{_s}", (-1, 25 * _w, 99)), (f"thigh_{_s}", "pelvis", (0, 9.5 * _w, 81)), (f"calf_{_s}", f"thigh_{_s}", (0, 9.5 * _w, 43)),
              (f"foot_{_s}", f"calf_{_s}", (0, 9.5 * _w, 7)), (f"ball_{_s}", f"foot_{_s}", (10, 9.5 * _w, 3))]
BONE = {b[0]: i for i, b in enumerate(BONES)}
SLOTS = ["head", "chest", "groin", "arm_l", "arm_r", "leg_l", "leg_r"]  # in the order of ERegion, so each can be painted by itself


def along(z, *stops):
    """Weights shared between the two nearest of (z, bone), in falling z."""
    if z >= stops[0][0]:
        return {stops[0][1]: 1.0}
    for (a, up), (b, down) in zip(stops, stops[1:]):
        if z >= b:
            t = (z - b) / (a - b)
            t = t * t * (3 - 2 * t)
            return {up: t, down: 1 - t} if up != down else {up: 1.0}
    return {stops[-1][1]: 1.0}


def torso_weights(p):
    return along(p[2], (166, "neck_01"), (157, "spine_03"), (138, "spine_03"), (124, "spine_02"), (109, "spine_01"), (97, "pelvis"))


def arm_weights(s, wrist=True):
    def of(p):
        if p[2] > 148:
            return along(p[2], (158, f"clavicle_{s}"), (148, f"upperarm_{s}"))
        return along(p[2], (126.5, f"upperarm_{s}"), (115.5, f"lowerarm_{s}"), (102, f"lowerarm_{s}"), (97, f"hand_{s}"))
    return of


def leg_weights(s):
    def of(p):
        if p[2] < 14:
            toe = max(0.0, min(1.0, (p[0] - 7) / 5)) if p[2] < 7 else 0.0
            up = max(0.0, min(1.0, (p[2] - 7) / 5))
            return {f"calf_{s}": up, f"foot_{s}": (1 - up) * (1 - toe), f"ball_{s}": (1 - up) * toe}
        return along(p[2], (90, "pelvis"), (76, f"thigh_{s}"), (49, f"thigh_{s}"), (37, f"calf_{s}"))
    return of


# One skin from shoulder to wrist and from hip to ankle, with enough rings at the joint to fold like cloth.
ARM = [six(5.5, -4, 4, -8, -1.5), six(1.5, -6.6, 6.6, -7.5, 4.2), six(-6, -7.4, 7.4, -6, 7.4), six(-14, -6.2, 6.4, -5, 6), six(-22, -5.2, 5.4, -4.4, 5), six(-26.5, -5.2, 5, -4.4, 4.9),
       six(-30, -5.6, 4.6, -4.5, 5), six(-33.5, -5.4, 5.4, -4.7, 5.3), six(-41, -4.6, 5, -4.4, 4.8), six(-50, -3.6, 3.8, -3.4, 3.7)]
LEG = [six(7, -8.5, 7.5, -5.5, 8), six(0, -10.6, 9.4, -8.2, 9.6), six(-9, -10, 9.8, -8.4, 9.8), six(-21, -7.8, 9, -7, 7.8), six(-30, -6.6, 7.4, -5.9, 6.4), six(-34.5, -6.2, 7, -5.6, 6),
       six(-38, -6, 7.2, -5.6, 6), six(-41.5, -6.6, 6.8, -5.8, 6), six(-49, -9, 5.8, -5.8, 6.4), six(-58, -7.2, 5, -5, 5.4), six(-67, -7.4, 6.4, -5.8, 6), six(-71, -7.4, 6.8, -5.8, 6)]


def worn(name, rings):
    """What a limb piece carries over its skin: its first loft, of six-sided rings, is left out."""
    m = Mesh()
    m.tris = MODELS[name].tris[(rings - 1) * 12 + 8:]
    return m


def skinned(kind, n):
    """[(points, uvs, layer, shades, mask, slot, weights per corner)]"""
    out = []

    def dress(mesh, slot, weigh):
        out.extend((p, uv, layer, shades, mask, SLOTS.index(slot), [weigh(q) for q in p]) for p, uv, layer, shades, mask in mesh.tris)
    neck = lambda p: along(p[2], (166, "head"), (160, "neck_01"), (153, "spine_03"))
    dress(Mesh().put(MODELS[f"head_{kind}_{n}"], (0, 0, 172)), "head", neck)
    dress(Mesh().put(MODELS["chest_" + kind], (0, 0, 130)), "chest", torso_weights)
    dress(Mesh().put(MODELS["groin"], (0, 0, 88)), "groin", lambda p: {"pelvis": 1.0})
    for s, way in (("l", -1), ("r", 1)):
        flip = (1, way, 1)
        arm = bands(Mesh(2).loft(ARM, "canvas", mask=1), (5, 1.05), (-6, 1.0), (-16, 0.82), (-22, 0.92), (-30, 0.64), (-36, 0.98), (-50, 0.8))
        arm.put(worn("upper_arm", 6)).put(worn("forearm", 4), (0, 0, -30))
        dress(Mesh().put(arm, (-1, 25 * way, 151), scale=flip), "arm_" + s, arm_weights(s))
        leg = bands(Mesh(2).loft(LEG, "denim", shade=1.1), (7, 0.66), (-6, 1.0), (-22, 0.92), (-34, 0.74), (-41, 0.92), (-50, 1.0), (-58, 0.72), (-64, 0.95), (-71, 0.6))
        leg.put(worn("thigh", 6)).put(worn("shin", 6), (0, 0, -38)).put(MODELS["boot"], (0, 0, -74))
        dress(Mesh().put(leg, (0, 9.5 * way, 81), scale=flip), "leg_" + s, leg_weights(s))
    return out


def geared(name):
    mesh, height, weigh = GEAR[name]
    return [(p, uv, layer, shades, mask, 0, [weigh(q) for q in p]) for p, uv, layer, shades, mask in Mesh().put(mesh, (0, 0, height)).tris]


GEAR = gear()


def skinned_data(tris):
    bones, weights = [], []
    for t in tris:
        for w in t[6]:
            w = sorted(((v, BONE[b]) for b, v in w.items() if v > 0.004), reverse=True)[:3]
            total = sum(v for v, _ in w)
            w = [(v / total, b) for v, b in w] + [(0.0, 0)] * (3 - len(w))
            bones += [b for _, b in w]
            weights += [round(v, 4) for v, _ in w]
    return {"p": [round(x, 3) for t in tris for p in t[0] for x in p], "uv": [round(x, 4) for t in tris for q in t[1] for x in q], "layer": [t[2] for t in tris], "shade": [round(min(1, x / 1.6), 3) for t in tris for x in t[3]],
            "mask": [t[4] for t in tris], "slot": [t[5] for t in tris], "bones": bones, "weights": weights}


# ---- Output ----

def header():
    lines = ["// Written by Art/models.py. Do not edit.", "#pragma once", "", "#include \"CoreMinimal.h\"", "", "/** Points on each gun model, in cm from its grip; x is along the barrel. In the order of weapons.json. */",
             "struct FGunPoints", "{", "\tconst TCHAR* Name;", "\tfloat Sight, BoltRun, Ahead;", "\tFVector Muzzle, Eject, Mag, Left, Right;", "};", "", "inline const FGunPoints GunPoints[] = {"]
    v = lambda p: "FVector(" + ", ".join(f"{x:g}" for x in p) + ")"
    for name in ("pistol", "rifle", "smg", "mg"):
        p = POINTS[name]
        lines.append(f"\t{{ TEXT(\"{name}\"), {p['Sight']:.1f}f, {p['Bolt']:.1f}f, {p['Ahead']:.1f}f, {v(p['Muzzle'])}, {v(p['Eject'])}, {v(p['Mag'])}, {v(p['Left'])}, {v(p['Right'])} }},")
    return "\n".join(lines + ["};", ""])


def picture(mesh, path, yaw=-35, pitch=18, size=(480, 360), tint=(0.62, 0.66, 0.55)):
    """A plain software renderer, enough to judge a model without the engine."""
    import numpy as np
    from PIL import Image
    tiles = [np.asarray(Image.open(HERE / "tiles" / f"{i:02d}_{n}.png").convert("RGB")) / 255 for i, n in enumerate(NAMES)]
    W, H = size
    P = np.array([t[0] for t in mesh.tris], float)
    c = (P.reshape(-1, 3).min(0) + P.reshape(-1, 3).max(0)) / 2
    a, b = math.radians(yaw), math.radians(pitch)
    f = np.array([-math.cos(a) * math.cos(b), -math.sin(a) * math.cos(b), -math.sin(b)])
    r = np.cross(f, [0, 0, 1]); r /= np.linalg.norm(r)
    r = -r  # left-handed, as in Unreal
    u = np.array([0, 0, 1]) - f * f[2]; u /= np.linalg.norm(u)
    Q = np.stack([(P - c) @ r, (P - c) @ u, (P - c) @ f], -1)
    s = 0.9 * min(W / np.ptp(Q[..., 0]), H / np.ptp(Q[..., 1]))
    img, depth = np.ones((H, W, 3)) * (0.33, 0.34, 0.35), np.full((H, W), 1e9)
    light = np.array([.45, -.5, .74])
    for q, p, (_, uv, layer, shades, mask) in zip(Q, P, mesh.tris):
        x, y = W / 2 + q[:, 0] * s, H / 2 - q[:, 1] * s
        n = np.cross(p[1] - p[0], p[2] - p[0]); n /= np.linalg.norm(n) + 1e-9
        if n @ f > 0:
            continue
        x0, x1, y0, y1 = max(0, int(x.min())), min(W, int(x.max()) + 2), max(0, int(y.min())), min(H, int(y.max()) + 2)
        if x1 <= x0 or y1 <= y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1) + .5, np.arange(y0, y1) + .5)
        d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(d) < 1e-9:
            continue
        w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / d
        w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / d
        w = np.stack([w0, w1, 1 - w0 - w1], -1)
        z = w @ q[:, 2]
        ok = (w > -1e-6).all(-1) & (z < depth[y0:y1, x0:x1])
        t = w @ np.array(uv)
        col = tiles[layer][(np.floor(t[..., 1] * 64) % 64).astype(int), (np.floor(t[..., 0] * 64) % 64).astype(int)]
        col = col * (1 - mask + mask * np.array(tint)) * (w @ np.array(shades))[..., None] * (.42 + .75 * max(0, n @ light))
        depth[y0:y1, x0:x1][ok] = z[ok]
        img[y0:y1, x0:x1][ok] = col[ok]
    out = Image.fromarray((np.clip(img, 0, 1) ** .8 * 255).astype("uint8"))
    if path:
        out.save(path)
    return out


def soldier(kind, gun="rifle"):
    """Posed as SoldierLook.cpp does it, holding a gun."""
    m = Mesh()

    def frame(z, front):
        z = unit(z)
        x = unit(sub(front, mul(z, dot(front, z))))
        return x, cross(z, x), z

    def hang(name, at, axes=((1, 0, 0), (0, 1, 0), (0, 0, 1)), side=1):
        for points, uvs, layer, shades, mask in MODELS[name].tris:
            points = [add(at, add(add(mul(axes[0], p[0]), mul(axes[1], p[1] * side)), mul(axes[2], p[2]))) for p in points]
            m.tris.append((points[::side], uvs[::side], layer, shades[::side], mask))

    def bend(a, b, upper, lower, pole):
        way = unit(sub(b, a))
        reach = min(math.dist(a, b), upper + lower - 0.2)
        ahead = (upper ** 2 - lower ** 2 + reach ** 2) / (2 * reach)
        return add(add(a, mul(way, ahead)), mul(unit(sub(pole, mul(way, dot(pole, way)))), math.sqrt(max(0, upper ** 2 - ahead ** 2)))), add(a, mul(way, reach))
    blade = math.radians(14)
    twist = ((math.cos(blade), math.sin(blade), 0), (-math.sin(blade), math.cos(blade), 0), (0, 0, 1))
    hang(f"head_{kind}_0", (0, 0, 172)), hang("chest_" + kind, (0, 0, 130), twist), hang("groin", (0, 0, 88))
    grip = (27, 13, 157)
    m.put(whole_gun(gun), grip)
    for s in (-1, 1):
        shoulder = add((0, 0, 151), add(mul(twist[0], -1), mul(twist[1], 25 * s)))
        elbow, hand = bend(shoulder, add(grip, POINTS[gun]["Right" if s > 0 else "Left"]), 30, 29, (-0.25, 0.7 * s, -1))
        hang("upper_arm", shoulder, frame(sub(shoulder, elbow), (1, 0, 0)), s), hang("forearm", elbow, frame(sub(elbow, hand), (1, 0, 1)), s)
        hip = (0, 9.5 * s, 81)
        knee, foot = bend(hip, (9 if s < 0 else -11, 13 * s, 6.5), 38, 36, (1, 0.25 * s, 0))
        hang("thigh", hip, frame(sub(hip, knee), (1, 0.25 * s, 0)), s), hang("shin", knee, frame(sub(knee, foot), (1, 0.25 * s, 0)), s), hang("boot", foot, frame((0, 0, 1), (1, 0.25 * s, 0)), s)
    return m


def whole_gun(name):
    p = POINTS[name]
    return Mesh().put(MODELS[name]).put(MODELS[name + "_bolt"]).put(MODELS[name + "_mag"], p["Mag"])


if __name__ == "__main__":
    from PIL import Image, ImageDraw
    data = {name: {"p": [round(x, 3) for t in m.tris for p in t[0] for x in p], "uv": [round(x, 4) for t in m.tris for q in t[1] for x in q], "layer": [t[2] for t in m.tris], "shade": [round(min(1, x / 1.6), 3) for t in m.tris for x in t[3]], "mask": [t[4] for t in m.tris]} for name, m in MODELS.items()}
    (HERE / "models.json").write_text(json.dumps(data, separators=(",", ":")))
    (HERE / "soldiers.json").write_text(json.dumps({"bones": BONES, "slots": SLOTS, "bodies": {f"{kind}_{n}": skinned_data(skinned(kind, n)) for kind in PEOPLE for n in range(len(PEOPLE[kind]))}, "gear": {name: skinned_data(geared(name)) for name in GEAR}}, separators=(",", ":")))
    (HERE.parent / "Source" / "Flatline" / "ArtPoints.h").write_text(header(), newline="\n")
    print(len(MODELS), "models,", sum(len(m.tris) for m in MODELS.values()), "triangles; most:", sorted(((len(m.tris), n) for n, m in MODELS.items()), reverse=True)[:6])
    if "--no-preview" not in sys.argv:
        out = HERE / "preview"
        out.mkdir(exist_ok=True)
        shows = {"soldiers": [("tide", soldier("tide"), -35), ("tide back", soldier("tide"), 150), ("kiln", soldier("kiln"), -35), ("kiln side", soldier("kiln"), -90)],
                 "guns": [(n, whole_gun(n), -70) for n in ("pistol", "rifle", "smg", "mg")],
                 "vehicles": [("truck", MODELS["truck"], -38), ("truck rear", MODELS["truck"], 145), ("wreck", MODELS["truck_wreck"], -38), ("truck side", MODELS["truck"], -90)],
                 "machines": [(n, MODELS[n], -35) for n in ("operating_table", "supply_cabinet", "organ_printer", "body_machine", "brain_storage", "turret_head", "turret_post", "lamp")],
                 "field": [(n, MODELS[n], -40) for n in ("sandbags_300", "barrier", "crates", "tree", "pole", "wire", "drum", "rubble", "roof", "boards", "berm", "ruin")],
                 "small": [(n, MODELS[n], -40) for n in ("item_box", "item_medical", "item_ammo", "item_organ", "severed_arm", "severed_leg", "view_arm", "flagpole")]}
        for sheet, entries in shows.items():
            if len(sys.argv) > 1 and sheet not in sys.argv[1:]:
                continue
            columns = 2 if len(entries) == 4 else 4
            tall = sheet == "soldiers"
            size = (400, 620) if tall else (640, 420) if columns == 2 else (420, 340)
            columns = 4 if tall else columns
            image = Image.new("RGB", (columns * size[0], (len(entries) + columns - 1) // columns * size[1]))
            for i, (label, mesh, yaw) in enumerate(entries):
                cell = picture(mesh, None, yaw, 12, size)
                ImageDraw.Draw(cell).text((8, 6), f"{label}  {len(mesh.tris)}", fill=(255, 255, 255))
                image.paste(cell, (i % columns * size[0], i // columns * size[1]))
            image.save(out / f"{sheet}.png")
