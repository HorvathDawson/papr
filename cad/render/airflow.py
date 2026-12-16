"""Airflow overlay for the assembled frame: animated SVG flow lines in frame pixels.

Runs after the frames exist (needs draw.py's framing). Writes /home/claude/art/airflow.svg.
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
        paths.append((d_attr(p2), f"url(#{gid})", 0.15 * j + 0.4 * i, 2.6))

# 2. through the unit and hose, then over the head and down behind the shield
inside = spline([(-3.8, -1.5, 66), (-3.8, -1.5, 46), (-2, 12, 22), (-36, 39, 17), (-95, 66, 16.5), (C.SOCKET.x, C.SOCKET.y, C.SOCKET.z)], 40)
e = C.HOSE_EDGE
hose = [e.positionAt(i / 120) for i in range(121)]
H = C.HEAD_POINT
head = spline([H((0, 38, -84)), H((0, 70, -60)), H((0, 140, -50)), H((0, 190, -30))], 40)   # up behind the lens
route = [px(p) for p in inside + hose + head]
for k, off in enumerate((-5.5, 0.0, 5.5)):
    paths.append((d_attr(offset2d(route, off)), CLEAN, 0.3 * k, 2.6))
# feed from each boss into the plenum centre
for i, (fx, fy) in enumerate(C.BOSSES):
    pts3 = spline([(fx, fy, BOSSZ), (fx * 0.6, fy * 0.6, 70), (-3.8, -1.5, 64)], 20)
    paths.append((d_attr([px(p) for p in pts3]), CLEAN, 0.2 * i, 2.6))

# 3. out under the chin, fanning toward the viewer
for k, xo in enumerate((-1, -0.45, 0.45, 1)):    # out round the face seal
    pts3 = spline([H((xo * 30, 150, -40)), H((xo * 95, 120, -5)), H((xo * 150, 100, 40))], 20)
    paths.append((d_attr([px(p) for p in pts3]), OUT, 0.25 * k, 2.4))

W, Hh = draw.FW, draw.FH
svg = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {Hh}" width="{W}" height="{Hh}">',
       '<defs>', *grads,
       '<filter id="glow" x="-10%" y="-10%" width="120%" height="120%"><feGaussianBlur stdDeviation="2.2" result="b"/>'
       '<feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>',
       '</defs>',
       '<style>'
       'path{fill:none;stroke-linecap:round;stroke-dasharray:12 20;animation:flow 0.9s linear infinite}'
       '@keyframes flow{to{stroke-dashoffset:-64}}'
       '@media (prefers-reduced-motion:reduce){path{animation:none}}'
       '</style>',
       '<g filter="url(#glow)">']
for d, stroke, delay, w in paths:
    svg.append(f'<path d="{d}" stroke="{stroke}" stroke-width="{w}" style="animation-delay:-{delay:.2f}s"/>')
svg += ['</g>', '</svg>']
open(HERE + "/airflow.svg", "w").write("\n".join(svg))
print(len(paths), "paths")
