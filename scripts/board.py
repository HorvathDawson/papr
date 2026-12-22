"""Draws the perfboard for the build guide: one picture per soldering step, plus
the finished board. New parts are bright, parts from earlier steps are dimmed,
later parts aren't drawn. Steps soldered on the back are drawn from the back.

    python3 scripts/board.py        # writes site/build/board/*.svg

The holes: DevKit on rows B and I, columns 1-22, antenna at column 1. Each file
exists twice: name.svg (no buzzer) and name-buzzer.svg (Q2, its 1k and 100k, and
the plug in J28/J30). The pin map is in hardware/README.md.
"""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "site/build/board"
P = 26                                   # hole pitch
TOP, BOT = "JIHGF", "EDCBA"
Y = {"t_gnd": 0, "t_33": 24}
Y.update({r: 76 + i * P for i, r in enumerate(TOP)})
Y.update({r: Y["F"] + 52 + i * P for i, r in enumerate(BOT)})
Y["b_gnd"] = Y["A"] + 46
Y["b_12"] = Y["A"] + 72
NUM_Y = (Y["F"] + Y["E"]) / 2 + 4

C12, CGND, C5, C33, CSIG = "#ff7a6e", "#7cb6ff", "#cfa8ff", "#ffc15a", "#6fd49a"
INK, DIM, BODY = "#ececee", "#868890", "#2a2c31"
RAILS = {"t_gnd": (CGND, "unused"), "t_33": (C33, "3.3 V"), "b_gnd": (CGND, "GND"), "b_12": (C12, "12 V")}
MONO = "ui-monospace,'SF Mono',Menlo,Consolas,monospace"


class Board:
    def __init__(self, step, buzzer, back, cols, rows):
        self.step, self.buz, self.back = step, buzzer, back
        self.c0, self.c1 = cols
        self.r0, self.r1 = rows
        self.o, self.inside, self.n = [], [], 0      # labels and board; parts (clipped to the board)

    # position of column c; the back view is mirrored left to right
    def x(self, c):
        return ((self.c1 - c) if self.back else (c - self.c0)) * P

    def at(self, n):
        """Everything drawn until the next at() belongs to step n."""
        self.n = n

    def add(self, s):
        if self.n == 0:
            self.o.append(s)
        elif self.step is None or self.n == self.step:
            self.inside.append(s)
        elif self.n < self.step:
            self.inside.append(f'<g opacity=".28">{s}</g>')

    def text(self, x, y, s, size=12, col=INK, anchor="middle", halo=True):
        h = ' stroke="#101114" stroke-width="4" stroke-linejoin="round" paint-order="stroke"' if halo else ""
        self.add(f'<text x="{x:g}" y="{y:g}" text-anchor="{anchor}" font-size="{size}" fill="{col}"{h}>{s}</text>')

    def wire(self, c1, r1, c2, r2, col, back=False, w=3, label=None, dy=-7):
        x1, y1, x2, y2 = self.x(c1), Y[r1], self.x(c2), Y[r2]
        dash = ' stroke-dasharray="7 5"' if back and not self.back else ""
        self.add(f'<path d="M{x1} {y1}L{x2} {y2}" stroke="{col}" stroke-width="{w}" stroke-linecap="round"{dash}/>'
                 f'<circle cx="{x1}" cy="{y1}" r="5" fill="{col}"/><circle cx="{x2}" cy="{y2}" r="5" fill="{col}"/>')
        if label:
            self.text((x1 + x2) / 2, (y1 + y2) / 2 + dy, label, 11, col)

    def res(self, c1, r1, c2, r2, lab, back=False, dy=-10, side=1):
        x1, y1, x2, y2 = self.x(c1), Y[r1], self.x(c2), Y[r2]
        mx, my, horiz = (x1 + x2) / 2, (y1 + y2) / 2, y1 == y2
        w, h = (20, 11) if horiz else (11, 26)
        dash = ' stroke-dasharray="7 5"' if back and not self.back else ""
        self.add(f'<path d="M{x1} {y1}L{x2} {y2}" stroke="#c9ccd2" stroke-width="2"{dash}/>'
                 f'<circle cx="{x1}" cy="{y1}" r="4.5" fill="#c9ccd2"/><circle cx="{x2}" cy="{y2}" r="4.5" fill="#c9ccd2"/>'
                 f'<rect x="{mx-w/2}" y="{my-h/2}" width="{w}" height="{h}" rx="4" fill="#d8bf86"/>')
        if horiz:
            self.text(mx, my + dy, lab, 12)
        else:
            self.text(mx + side * 11, my + 4, lab, 12, anchor="start" if side > 0 else "end")

    def transistor(self, c, r, name):
        x, y = self.x(c), Y[r]
        self.add(f'<path d="M{x-12} {y+11}V{y-4}Q{x+P} {y-26} {x+2*P+12} {y-4}V{y+11}Z" fill="{BODY}" stroke="{INK}" stroke-width="1.3"/>')
        for i, leg in enumerate("ECB"):
            self.text(x + i * P, y + 5, leg, 12, "#f2b13a", halo=False)
        self.text(x + P, y - 19, name, 12)

    def plug(self, c, r, pins, label, below=False):
        n, x, y = len(pins), self.x(c), Y[r]
        self.add(f'<rect x="{x-12}" y="{y-12}" width="{(n-1)*P+24}" height="24" rx="4" fill="#050506" stroke="{INK}" stroke-width="1.3"/>')
        for i, (lab, col) in enumerate(pins):
            if lab is None:
                self.text(x + i * P, y + 5, "×", 13, DIM, halo=False)
                continue
            self.add(f'<rect x="{x+i*P-4.5}" y="{y-4.5}" width="9" height="9" fill="{col}"/>')
        self.text(x + (n - 1) * P / 2, y + (28 if below else -18), label, 12)

    def base(self):
        self.at(0)
        a, b = self.c0, self.c1
        xs = (b - a) * P
        inside = lambda k: Y[self.r0] <= Y[k] <= Y[self.r1]
        self.add(f'<rect x="-24" y="{Y[self.r0]-26}" width="{xs+48}" height="{Y[self.r1]-Y[self.r0]+52}" rx="8" fill="#101114" stroke="#33363c"/>')
        for k, (col, _) in RAILS.items():
            if inside(k):
                self.add(f'<path d="M-10 {Y[k]}H{xs+10}" stroke="{col}" stroke-width="13" stroke-linecap="round" opacity="{.07 if k == "t_gnd" else .2}"/>')
        rows = [r for r in TOP + BOT if inside(r)]
        for part in (TOP, BOT):
            rr = [r for r in part if inside(r)]
            if rr:     # each half column is one copper strip
                d = "".join(f"M{i*P} {Y[rr[0]]}V{Y[rr[-1]]}" for i in range(b - a + 1))
                self.add(f'<path d="{d}" stroke="#fff" stroke-width="15" stroke-linecap="round" opacity=".045"/>')
        d = "".join(f"M{i*P} {Y[k]}h0" for k in rows + [k for k in RAILS if inside(k)] for i in range(b - a + 1))
        self.add(f'<path d="{d}" stroke="#6a6d75" stroke-width="6" stroke-linecap="round" opacity=".75"/>')
        for c in range(a, b + 1):        # between the halves, or above row E if only the bottom half shows
            self.text(self.x(c), NUM_Y if inside("F") else Y["E"] - 34, c, 11, DIM)
        for r in rows:
            for xx in (-37, xs + 37):
                self.text(xx, Y[r] + 4, r, 12, DIM)
        for k, (col, lab) in RAILS.items():
            if inside(k):
                self.text(xs + 32, Y[k] + 4, lab, 11, col if k != "t_gnd" else DIM, "start")

    def draw(self):
        self.base()
        b = self.buz
        self.at(1)                                             # thick, back
        self.wire(26, "A", 26, "b_12", C12, True, 5)
        self.wire(27, "A", 27, "b_gnd", CGND, True, 5)
        self.wire(22, "A", 22, "b_gnd", CGND, True, 5)
        self.at(2)                                             # thin, back
        self.wire(18, "C", 30, "C", CSIG, True, label="fan control" if self.step == 2 else None)
        self.wire(19, "E", 25, "E", CSIG, True, label="tach" if self.step == 2 else None, dy=17)
        self.wire(17, "G", 24, "G", CSIG, True, label="SDA" if self.step == 2 else None)
        self.wire(16, "F", 25, "F", CSIG, True, label="SCL" if self.step == 2 else None)
        self.wire(23, "J", 23, "t_33", C33, True)
        x1 = self.x(1)
        out = 16 if self.back else -16                         # round the board's left end
        self.add(f'<path d="M{x1} {Y["E"]}h{out}V{Y["t_33"]}h{-out}" fill="none" stroke="{C33}" stroke-width="3" stroke-linejoin="round"'
                 f'{"" if self.back else " stroke-dasharray=" + chr(34) + "7 5" + chr(34)}/>'
                 f'<circle cx="{x1}" cy="{Y["E"]}" r="5" fill="{C33}"/><circle cx="{x1}" cy="{Y["t_33"]}" r="5" fill="{C33}"/>')
        if b:
            self.wire(26, "D", 26, "F", C12, True)
            self.wire(26, "I", 30, "I", C12, True)
            self.wire(27, "D", 27, "F", CGND, True)
            self.res(18, "H", 29, "H", "1k, legs sleeved" if self.step == 2 else "1k (back)", True)
        self.at(3)
        self.wire(23, "B", 26, "B", C12)
        x, y = self.x(21), Y["D"]
        self.add(f'<rect x="{x-12}" y="{y-13}" width="{2*P+24}" height="26" rx="3" fill="#343b63" stroke="{INK}" stroke-width="1.3"/>'
                 f'<circle cx="{x+2*P+5}" cy="{y-7}" r="3" fill="{INK}"/>')
        self.text(x + P - 3, y + 4, "TRACO", 12, halo=False)
        self.at(4)
        self.wire(15, "E", 16, "E", CSIG)
        self.res(29, "D", 30, "D", "1k", dy=20)
        self.res(27, "E", 29, "E", "10k")
        self.res(16, "A", 16, "b_gnd", "22k")
        self.res(15, "A", 15, "b_12", "100k", side=-1)
        if b:
            self.res(29, "F", 30, "F", "100k", dy=-10)
        self.at(5)
        self.transistor(27, "B", "Q1")
        if b:
            self.transistor(27, "G", "Q2")
        self.at(6)
        for r, labs in (("I", {5: 2, 6: 42, 7: 41, 8: 40, 9: 39, 16: 48, 17: 47, 18: 21, 22: "G"}),
                        ("B", {1: "3V3", 15: 9, 16: 10, 18: 12, 19: 13, 21: "5V", 22: "G"})):
            self.add(f'<rect x="{self.x(1)-12}" y="{Y[r]-10}" width="{21*P+24}" height="20" rx="3" fill="#050506" stroke="{INK}" stroke-width="1.3"/>')
            for c, l in labs.items():
                self.text(self.x(c), Y[r] + 4, l, 11, "#f2b13a", halo=False)
        if self.step in (None, 6):
            self.text(self.x(1) - 6, Y["H"] + 6, "← antenna end", 12, DIM, "start")
            self.text(self.x(7) - 6, Y["C"] + 4, "ESP32 plugs in here", 12, INK, "start")
            if self.step == 6:
                self.text(self.x(22) + 8, Y["H"] + 6, "USB end →", 12, DIM, "end")
        self.at(7)
        self.plug(5, "J", [(s, CSIG) for s in ("BTN", "R", "G", "B", "+")], "ring button")
        self.plug(22, "J", [("GND", CGND), ("3V3", C33), ("SDA", CSIG), ("SCL", CSIG)], "screen + sensor")
        self.plug(25, "A", [("T", "#ffd84a"), ("12", "#ff5a4a"), ("G", "#9a9da5"), ("C", "#b8743a")], "", True)
        self.text(self.x(25) - 18, Y["A"] + 5, "blower", 12, anchor="end")
        x = self.x(27)
        self.add(f'<rect x="{x-13}" y="{Y["b_gnd"]-13}" width="{P+26}" height="{Y["b_12"]-Y["b_gnd"]+26}" rx="4" fill="#6c7178" stroke="#a3a8b0" stroke-width="1.3"/>')
        self.text(x + P / 2, (Y["b_gnd"] + Y["b_12"]) / 2 + 4, "WAGO", 12, "#0e0f11", halo=False)
        if b:
            self.plug(28, "J", [("-", CSIG), (None, None), ("+", C12)], "buzzer")
        inside_top = Y[self.r0] <= Y["F"]
        w = (self.c1 - self.c0) * P
        left, right = 52, 74 if self.r0.startswith("t_") or self.r1.startswith("b_") else 52
        y0, y1 = Y[self.r0] - (34 if inside_top else 48) - (18 if self.back else 0), Y[self.r1] + 34
        if self.back:
            self.at(0)
            self.text(w / 2, y0 + 12, "SEEN FROM THE BACK", 12, "#f2b13a")
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{-left} {y0} {w+left+right} {y1-y0}" fill="none" '
                f'font-family="{MONO}" font-weight="500">' + "".join(self.o)
                + f'<clipPath id="c"><rect x="-25" y="{Y[self.r0]-27}" width="{w+50}" height="{Y[self.r1]-Y[self.r0]+54}"/></clipPath>'
                + '<g clip-path="url(#c)">' + "".join(self.inside) + "</g></svg>\n")


VIEWS = {   # name: (step, from the back, columns, rows)
    "1-power-wires": (1, True, (20, 30), ("E", "b_12")),
    "2-signal-wires": (2, True, (15, 30), ("t_33", "C")),
    "2-left-end": (2, True, (1, 8), ("t_33", "C")),
    "3-regulator": (3, False, (19, 30), ("E", "b_12")),
    "4-resistors": (4, False, (14, 30), ("F", "b_12")),
    "5-transistors": (5, False, (20, 30), ("J", "b_12")),
    "6-headers": (6, False, (1, 30), ("t_gnd", "b_12")),
    "7-plugs": (7, False, (18, 30), ("t_33", "b_12")),
    "7-ring-plug": (7, False, (1, 13), ("t_33", "C")),
    "finished": (None, False, (1, 30), ("t_gnd", "b_12")),
}

if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.svg"):
        old.unlink()
    for name, view in VIEWS.items():
        for buzzer in (False, True):
            (OUT / f"{name}{'-buzzer' if buzzer else ''}.svg").write_text(Board(view[0], buzzer, *view[1:]).draw())
