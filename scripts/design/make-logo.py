#!/usr/bin/env python3
"""Original Cheater OS cheetah mark generator.

The mark is constructed from anatomical primitives (ellipses, tapered limbs,
a cubic tail) that are unioned with a polygon boolean engine. The output is one
clean silhouette path plus a separately shaded tail and far legs, so there are
no overlapping-edge seams in the final SVG.

Design intent: a horizontally leaping cheetah in the spirit of classic
automotive emblems, but with original geometry, few markings and a restrained
metallic finish.

Run:  .venv/bin/python scripts/design/make-logo.py
"""
from __future__ import annotations

from pathlib import Path

from shapely import affinity
from shapely.geometry import Point, Polygon
from shapely.ops import unary_union

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "assets" / "branding" / "logo.svg"
W, H = 800, 400


def ellipse(cx: float, cy: float, rx: float, ry: float, rot: float = 0.0) -> Polygon:
    poly = affinity.scale(Point(0, 0).buffer(1.0, quad_segs=64), rx, ry)
    poly = affinity.rotate(poly, rot, origin=(0, 0))
    return affinity.translate(poly, cx, cy)


def cubic(p0, p1, p2, p3, t):
    u = 1 - t
    return (u * u * u * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t * t * t * p3[0],
            u * u * u * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t * t * t * p3[1])


def taper(ctrl, radii, samples=90):
    """Union of circles sampled along a cubic Bézier; radii is [(t, r), ...]."""
    r0 = radii[0][1]
    out = []
    for i in range(samples + 1):
        t = i / samples
        x, y = cubic(*ctrl, t)
        r = r0
        for j in range(len(radii) - 1):
            ta, ra = radii[j]
            tb, rb = radii[j + 1]
            if ta <= t <= tb:
                k = (t - ta) / (tb - ta) if tb > ta else 0
                r = ra + (rb - ra) * k
                break
        else:
            r = radii[-1][1]
        out.append(Point(x, y).buffer(r, quad_segs=18))
    return unary_union(out)


def _radius_at(radii, t):
    for j in range(len(radii) - 1):
        ta, ra = radii[j]
        tb, rb = radii[j + 1]
        if ta <= t <= tb:
            k = (t - ta) / (tb - ta) if tb > ta else 0
            return ra + (rb - ra) * k
    return radii[-1][1]


def limb(points, radii):
    segs = []
    p0 = points[0]
    for i in range(0, len(points) - 1, 3):
        c1, c2, p3 = points[i + 1], points[i + 2], points[i + 3]
        segs.append((p0, c1, c2, p3))
        p0 = p3
    pieces = []
    for i, seg in enumerate(segs):
        t0, t1 = i / len(segs), (i + 1) / len(segs)
        pieces.append(taper(seg, [(0, _radius_at(radii, t0)), (1, _radius_at(radii, t1))]))
    return unary_union(pieces)


def path_data(geom) -> str:
    geoms = list(getattr(geom, "geoms", [geom]))
    d = []
    for g in geoms:
        if g.is_empty or g.geom_type != "Polygon":
            continue
        rings = [g.exterior, *g.interiors]
        for ring in rings:
            pts = list(ring.coords)
            d.append(f"M {pts[0][0]:.2f} {pts[0][1]:.2f} " +
                     " ".join(f"L {x:.2f} {y:.2f}" for x, y in pts[1:]) + " Z")
    return " ".join(d)


def cubic_poly(start, segs, samples=24):
    pts = [start]
    p0 = start
    for c1, c2, p3 in segs:
        for i in range(1, samples + 1):
            pts.append(cubic(p0, c1, c2, p3, i / samples))
        p0 = p3
    return Polygon(pts)


def build() -> str:
    # One continuous torso outline: neck, arched back, rump, tucked belly,
    # chest and throat. Hand-drawn cubic segments, sampled for boolean ops.
    torso = cubic_poly((596, 156), [
        ((568, 150), (544, 148), (518, 148)),
        ((488, 149), (460, 154), (432, 156)),
        ((404, 158), (378, 159), (356, 155)),
        ((338, 152), (324, 152), (314, 160)),
        ((304, 168), (302, 182), (308, 193)),
        ((330, 212), (360, 222), (392, 224)),
        ((424, 226), (454, 220), (480, 212)),
        ((502, 205), (520, 195), (533, 181)),
        ((542, 171), (548, 163), (554, 159)),
        ((570, 159), (584, 158), (596, 156)),
    ])

    neck = limb([(520, 190), (558, 171), (592, 158), (620, 152)],
                [(0, 35), (1, 26)])
    skull = ellipse(638, 143, 35, 27, -7)
    muzzle = limb([(648, 148), (664, 152), (676, 154), (686, 156)],
                  [(0, 15), (1, 6)])
    ears = unary_union([Polygon([(616, 126), (610, 103), (633, 117)]).buffer(3.2),
                        Polygon([(640, 119), (647, 100), (660, 113)]).buffer(3.0)])
    head = unary_union([neck, skull, muzzle, ears])

    # near legs merge seamlessly into the torso
    front_near = limb([(505, 205), (542, 240), (576, 273), (608, 297)],
                      [(0, 23), (0.5, 14), (1, 8)])
    hind_near = limb([(330, 208), (296, 246), (264, 281), (235, 309)],
                     [(0, 25), (0.5, 14), (1, 8)])
    paws = unary_union([ellipse(614, 303, 12, 6.2, 32),
                        ellipse(228, 314, 12, 6.0, -34)])

    main = unary_union([torso, head, front_near, hind_near, paws])

    # negative-space markings and eye
    holes = [ellipse(632, 146, 3.4, 3.4),
             ellipse(403, 196, 7.5, 3.8, -6),
             ellipse(377, 205, 6, 3.2, -6),
             ellipse(352, 195, 7.2, 3.8, -12),
             ellipse(430, 207, 5, 2.8, 0),
             ellipse(457, 198, 4.8, 2.5, 6)]
    main = main.difference(unary_union(holes))

    # far legs, darker and behind the torso
    front_far = limb([(492, 214), (514, 252), (530, 284), (540, 312)],
                     [(0, 14), (0.5, 8.5), (1, 5.0)])
    hind_far = limb([(344, 224), (326, 264), (313, 297), (305, 324)],
                    [(0, 15), (0.5, 8.5), (1, 5.0)])
    far = unary_union([front_far, hind_far,
                       ellipse(543, 316, 9, 5, 24), ellipse(302, 328, 8, 4.5, -18)])

    # tail: long, high, hooked at the tip
    tail = limb([(320, 186), (292, 162), (250, 140), (205, 115),
                 (160, 90), (120, 72), (96, 82),
                 (84, 88), (84, 99), (93, 102)],
                [(0, 16), (0.4, 11), (0.72, 6), (1, 2.6)])

    main = main.simplify(0.18, preserve_topology=True)
    far = far.simplify(0.18, preserve_topology=True)
    tail = tail.simplify(0.18, preserve_topology=True)

    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="img" aria-labelledby="title desc">
  <title id="title">Cheater OS leaping cheetah</title>
  <desc id="desc">Original minimalist metallic cheetah leaping to the right, with extended legs, a long curved tail and subtle markings.</desc>
  <defs>
    <linearGradient id="metal" gradientUnits="userSpaceOnUse" x1="0" y1="112" x2="0" y2="342">
      <stop offset="0" stop-color="#FAFAFA"/>
      <stop offset="0.20" stop-color="#E2E2E2"/>
      <stop offset="0.47" stop-color="#C4C4C4"/>
      <stop offset="0.74" stop-color="#A7A7A7"/>
      <stop offset="1" stop-color="#707070"/>
    </linearGradient>
    <linearGradient id="metalFar" gradientUnits="userSpaceOnUse" x1="0" y1="170" x2="0" y2="342">
      <stop offset="0" stop-color="#B4B4B4"/>
      <stop offset="0.55" stop-color="#8B8B8B"/>
      <stop offset="1" stop-color="#5F5F5F"/>
    </linearGradient>
    <linearGradient id="metalTail" gradientUnits="userSpaceOnUse" x1="90" y1="70" x2="322" y2="188">
      <stop offset="0" stop-color="#F1F1F1"/>
      <stop offset="0.55" stop-color="#C9C9C9"/>
      <stop offset="1" stop-color="#9B9B9B"/>
    </linearGradient>
  </defs>
  <path fill="url(#metalTail)" d="{path_data(tail)}"/>
  <path fill="url(#metalFar)" d="{path_data(far)}"/>
  <path fill="url(#metal)" fill-rule="evenodd" d="{path_data(main)}"/>
</svg>
'''


if __name__ == "__main__":
    OUT.write_text(build())
    print(f"wrote {OUT} ({OUT.stat().st_size} bytes)")
