"""Airflow overlay for the assembled frame: animated SVG flow lines in frame pixels.

Runs after the frames exist (needs draw.py's framing). Writes airflow.svg next to this script.
"""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
import math, sys
sys.path.insert(0, HERE)
import cadquery as cq
import papr_card as C
import draw  # loads frames, defines T (model 2D -> frame px)

C.mask_and_hose()                 # sets C.HOSE_EDGE and C.HEAD_POINT
V = cq.Vector
px = lambda p: draw.T(C.proj((p.x, p.y, p.z)))


def spline(points, n=60):
    e = cq.Edge.makeSpline([V(*p) if not isinstance(p, V) else p for p in points])
    return [e.positionAt(i / n) for i in range(n + 1)]


def offset2d(pts, d):
    out = []
    for i, (x, y) in enumerate(pts):
        a = pts[max(0, i - 1)]; b = pts[min(len(pts) - 1, i + 1)]
        tx, ty = b[0] - a[0], b[1] - a[1]; n = math.hypot(tx, ty) or 1
        out.append((x - ty / n * d, y + tx / n * d))
    return out


def d_attr(pts):
    return "M" + " L".join(f"{x:.1f},{y:.1f}" for x, y in pts)


DIRTY, CLEAN, OUT = "#ff8a5c", "#9ff5d0", "#7fd8ff"
TOPZ, BOSSZ = C.BOSS_TOP + 40.5, C.BOSS_TOP

paths, grads = [], []
# 1. in through each filter: warm (dirty) above, mint (clean) once through the cartridge
for i, (fx, fy) in enumerate(C.BOSSES):
    for j, (ox, oy) in enumerate(((-30, 10), (0, -26), (28, 18))):
        pts3 = spline([(fx + ox * 1.6, fy + oy * 1.6, 255), (fx + ox * 0.9, fy + oy * 0.9, 175),
                       (fx + ox * 0.45, fy + oy * 0.45, TOPZ), (fx, fy, BOSSZ)], 40)
        p2 = [px(p) for p in pts3]
        a, b = px(V(fx, fy, TOPZ + 6)), px(V(fx, fy, BOSSZ + 8))
        gid = f"g{i}{j}"
        grads.append(f'<linearGradient id="{gid}" gradientUnits="userSpaceOnUse" x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{b[0]:.1f}" y2="{b[1]:.1f}">'
                     f'<stop offset="0" stop-color="{DIRTY}"/><stop offset="1" stop-color="{CLEAN}"/></linearGradient>')
        zs = [p.z for p in pts3]
        k_top = min(range(len(zs)), key=lambda q: abs(zs[q] - TOPZ))
        paths.append((p2, "dirty", k_top))

# 2. through the unit and hose, then over the head and down behind the shield
inside = spline([(-3.8, -1.5, 66), (-3.8, -1.5, 46), (-2, 12, 22), (-36, 39, 17), (-95, 66, 16.5), (C.SOCKET.x, C.SOCKET.y, C.SOCKET.z)], 40)
e = C.HOSE_EDGE
hose = [e.positionAt(i / 120) for i in range(121)]
H = C.HEAD_POINT
head = spline([H((0, 38, -84)), H((0, 70, -60)), H((0, 140, -50)), H((0, 190, -30))], 40)   # up behind the lens
route = [px(p) for p in inside + hose + head]
for k, off in enumerate((-5.5, 0.0, 5.5)):
    paths.append((offset2d(route, off), "clean", None))
# feed from each boss into the plenum centre
for i, (fx, fy) in enumerate(C.BOSSES):
    pts3 = spline([(fx, fy, BOSSZ), (fx * 0.6, fy * 0.6, 70), (-3.8, -1.5, 64)], 20)
    paths.append(([px(p) for p in pts3], "clean", None))

# 3. out under the chin, fanning toward the viewer
for k, xo in enumerate((-1, -0.45, 0.45, 1)):    # out round the face seal
    pts3 = spline([H((xo * 30, 150, -40)), H((xo * 95, 120, -5)), H((xo * 150, 100, 40))], 20)
    paths.append(([px(p) for p in pts3], "out", None))

W, Hh = draw.FW, draw.FH
SPEED = 95.0          # px per second, the same on every streamline
GAP = 26.0            # px between arrows on a streamline


def length(pts):
    return sum(math.dist(pts[i], pts[i + 1]) for i in range(len(pts) - 1))


def point_at(pts, dist):
    """Point and heading (deg) at a distance along a polyline."""
    for i in range(len(pts) - 1):
        seg = math.dist(pts[i], pts[i + 1])
        if dist <= seg or i == len(pts) - 2:
            t = 0 if seg == 0 else min(1, dist / seg)
            x = pts[i][0] + (pts[i + 1][0] - pts[i][0]) * t
            y = pts[i][1] + (pts[i + 1][1] - pts[i][1]) * t
            return x, y, math.degrees(math.atan2(pts[i + 1][1] - pts[i][1], pts[i + 1][0] - pts[i][0]))
        dist -= seg


COLOR = {"clean": CLEAN, "out": OUT}
svg = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {Hh}" width="{W}" height="{Hh}">',
       '<defs>',
       '<path id="a" d="M-5.5,-4 L5,0 L-5.5,4 L-3,0 Z"/>',
       '<filter id="glow" x="-10%" y="-10%" width="120%" height="120%"><feGaussianBlur stdDeviation="1.6" result="b"/>'
       '<feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>']
guides, moving, still = [], [], []
for n, (pts, kind, k_top) in enumerate(paths):
    pid = f"p{n}"
    L = length(pts)
    svg.append(f'<path id="{pid}" d="{d_attr(pts)}"/>')
    guide = f"url(#gd{n})" if kind == "dirty" else COLOR[kind]
    if kind == "dirty":
        a0, b0 = pts[k_top], pts[-1]
        svg.append(f'<linearGradient id="gd{n}" gradientUnits="userSpaceOnUse" x1="{a0[0]:.1f}" y1="{a0[1]:.1f}" x2="{b0[0]:.1f}" y2="{b0[1]:.1f}">'
                   f'<stop offset="0" stop-color="{DIRTY}"/><stop offset="1" stop-color="{CLEAN}"/></linearGradient>')
        f_top = length(pts[:k_top + 1]) / L
    guides.append(f'<use href="#{pid}" fill="none" stroke="{guide}" stroke-width="1.2" stroke-opacity="0.28"/>')
    dur = L / SPEED
    count = max(2, int(L / GAP))
    for j in range(count):
        begin = -dur * j / count
        if kind == "dirty":
            fill = (f'<animate attributeName="fill" dur="{dur:.2f}s" begin="{begin:.2f}s" repeatCount="indefinite" '
                    f'keyTimes="0;{f_top:.3f};1" values="{DIRTY};{DIRTY};{CLEAN}"/>')
            col = DIRTY
        else:
            fill, col = "", COLOR[kind]
        moving.append(f'<use href="#a" fill="{col}">{fill}<animateMotion dur="{dur:.2f}s" begin="{begin:.2f}s" '
                      f'repeatCount="indefinite" rotate="auto"><mpath href="#{pid}"/></animateMotion></use>')
    # still field for reduced motion
    for j in range(max(2, int(L / (GAP * 1.6)))):
        x, y, ang = point_at(pts, (j + 0.5) * L / max(2, int(L / (GAP * 1.6))))
        c = COLOR.get(kind) or (DIRTY if (j + 0.5) / max(2, int(L / (GAP * 1.6))) < f_top else CLEAN)
        still.append(f'<use href="#a" fill="{c}" transform="translate({x:.1f} {y:.1f}) rotate({ang:.0f})"/>')
svg += ['</defs>',
        '<style>.still{display:none}@media (prefers-reduced-motion:reduce){.moving{display:none}.still{display:inline}}</style>',
        '<g class="guides">', *guides, '</g>',
        '<g class="moving" filter="url(#glow)">', *moving, '</g>',
        '<g class="still" filter="url(#glow)">', *still, '</g>',
        '</svg>']
open(HERE + "/airflow.svg", "w").write("\n".join(svg))
print(len(paths), "streamlines,", len(moving), "moving arrows")
