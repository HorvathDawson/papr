"""Draw pickled frames into outline/colored sprite grids (and single test PNGs)."""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
import glob, pickle, sys, math
import cairocffi as cairo

FW, FH = 900, 630            # one frame
COLS = 6
PAD = 0.05
GRAD = [(0, (0xf6, 0x5e, 0x79)), (0.5, (0x8a, 0x3a, 0xb9)), (1, (0x49, 0x78, 0xf4))]
FILL = (0x36 / 255, 0x1c / 255, 0x7d / 255)
WIDTH = {"outline": 2.6, "sharp": 2.0, "smooth": 1.1}

frames = [pickle.load(open(f, "rb")) for f in sorted(glob.glob(HERE + "/frames/f*.pkl"))]
xs, ys = [], []
for fr in frames:
    tx = [p[0] for t in fr["tris"] for p in t]; ty = [p[1] for t in fr["tris"] for p in t]
    bx0, bx1, by0, by1 = min(tx), max(tx), min(ty), max(ty)
    m = 0.02 * max(bx1 - bx0, by1 - by0)
    # hidden-line removal occasionally emits a stray edge far outside the model: drop it
    for k, L in fr["lines"].items():
        fr["lines"][k] = [l for l in L if all(bx0 - m <= x <= bx1 + m and by0 - m <= y <= by1 + m for x, y in l)]
    xs += [bx0, bx1]; ys += [by0, by1]
x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
s = min(FW * (1 - 2 * PAD) / (x1 - x0), FH * (1 - 2 * PAD) / (y1 - y0))
ox = (FW - s * (x1 - x0)) / 2 - s * x0
oy = (FH + s * (y1 - y0)) / 2 + s * y0          # flip y
T = lambda p: (ox + s * p[0], oy - s * p[1])


def draw(ctx, fr, colored):
    if colored:
        ctx.set_source_rgb(*FILL)
        for a, b, c in fr["tris"]:
            A, B, C = T(a), T(b), T(c)
            if (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]) < 0:
                B, C = C, B          # same winding for all, so overlaps add up
            ctx.move_to(*A); ctx.line_to(*B); ctx.line_to(*C); ctx.close_path()
        ctx.fill()
        ctx.set_source_rgba(0.55, 0.75, 1.0, 0.16)          # clear shield: faint tint
        for a, b, c in fr.get("glass_tris", []):
            A, B, C = T(a), T(b), T(c)
            if (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]) < 0:
                B, C = C, B
            ctx.move_to(*A); ctx.line_to(*B); ctx.line_to(*C); ctx.close_path()
        ctx.fill()
        g = cairo.LinearGradient(0, 0, FW, 0)
        for o, (r, gg, b) in GRAD:
            g.add_color_stop_rgb(o, r / 255, gg / 255, b / 255)
        ctx.set_source(g)
    else:
        ctx.set_source_rgb(1, 1, 1)
    ctx.set_line_cap(cairo.LINE_CAP_ROUND); ctx.set_line_join(cairo.LINE_JOIN_ROUND)
    for key in ("smooth", "sharp", "outline"):
        ctx.set_line_width(WIDTH[key])
        for line in fr["lines"][key]:
            ctx.move_to(*T(line[0]))
            for p in line[1:]:
                ctx.line_to(*T(p))
        ctx.stroke()


def sheet(colored, path):
    rows = math.ceil(len(frames) / COLS)
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, FW * COLS, FH * rows)
    ctx = cairo.Context(surf)
    for i, fr in enumerate(frames):
        ctx.save(); ctx.translate((i % COLS) * FW, (i // COLS) * FH)
        ctx.rectangle(0, 0, FW, FH); ctx.clip()
        draw(ctx, fr, colored); ctx.restore()
    surf.write_to_png(path)


def test(i, path, bg=(0x2c / 255, 0x11 / 255, 0x2a / 255)):
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, FW * 2, FH)
    ctx = cairo.Context(surf)
    ctx.set_source_rgb(*bg); ctx.paint()
    draw(ctx, frames[i], False)
    ctx.translate(FW, 0); draw(ctx, frames[i], True)
    surf.write_to_png(path)


if __name__ == "__main__":
    if sys.argv[1] == "test":
        for i in range(len(frames)):
            test(i, HERE + f"/test_{i:02d}.png")
    else:
        sheet(False, HERE + "/outline-sheet.png")
        sheet(True, HERE + "/colored-sheet.png")
        print(len(frames), "frames", COLS, "cols", FW, FH)
