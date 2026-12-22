"""Stage 1 perfboard layout (SVG), drawn on the same holes as the full board in the
'PAPR electronics build' guide: DevKit on rows B and I, columns 1-22, antenna at column 1.
Stage 1 parts plus the plugs for the ring button (J5-J9) and the OLED + SDP810
(J22-J25) with their back wires.

python3 scripts/board_stage1.py > site/build/board_stage1.svg
python3 scripts/board_stage1.py --buzzer > site/build/board_stage1_buzzer.svg

--buzzer adds the optional 12 V buzzer on the top half (same holes as the full
guide): Q2 in G27-G29, its 1k from GPIO21 (H18) to H29 on the back, a 100k in
F29-F30 from 12 V to the base (sounds when no ESP32 holds it off), and a 2-pin plug at J28 (BUZ-) / J30 (BUZ+ 12 V).
"""
import sys
BUZ = "--buzzer" in sys.argv[1:]
P = 23                       # hole pitch, px
X0 = 62                      # x of column 1
ROWS_TOP = "JIHGF"           # top block, top to bottom
ROWS_BOT = "EDCBA"
Y = {}
for i, r in enumerate(ROWS_TOP):
    Y[r] = 70 + i * P
for i, r in enumerate(ROWS_BOT):
    Y[r] = 70 + 5 * P + 26 + i * P
RAIL = {"t_gnd": 22, "t_33": 44, "b_gnd": Y["A"] + 40, "b_12": Y["A"] + 62}
W, H = X0 + 30 * P + 190, RAIL["b_12"] + 96
x = lambda c: X0 + (c - 1) * P

C12, CGND, C5, CSIG, C33 = "#ff7a6e", "#7cb6ff", "#cfa8ff", "#7fdcaa", "#ffc15a"
INK, DIM, LINE = "#fcf7f0", "#8f99bd", "rgba(252,247,240,0.18)"
o = []
a = o.append
BUZ_ALT = ' Optional buzzer on the top half: transistor Q2 in G27 to G29, its 1k from GPIO21 at H18 to H29 on the back, a 100k from 12 V to its base in F29 to F30, 12 V from D26 to F26 and I26 to I30, ground from D27 to F27, and a 2-pin buzzer plug at J28 (minus) and J30 (12 V).' if BUZ else ''
a(f'<svg xmlns="http://www.w3.org/2000/svg" class="board" viewBox="0 0 {W} {H}" role="img" aria-label="Stage 1 perfboard layout. The ESP32-S3 DevKit plugs into female headers on rows B and I, columns 1 to 22. Under it: the TRACO regulator in D21 to D23 and the battery divider on columns 15 and 16. To the right: transistor Q1 in B27 to B29 with its 1k and 10k resistors, the 4-pin blower header A25 to A28, and the battery Wago across the bottom rails at columns 27 and 28.{BUZ_ALT}">')
a('<style>.board text{font:700 11px "Space Mono",monospace;fill:#fcf7f0}.board .t{font-weight:400;fill:#a3abc9}</style>')
a(f'<rect x="20" y="8" width="{x(30)+40-20}" height="{RAIL["b_12"]+22}" rx="10" fill="#0c1430" stroke="{LINE}" stroke-width="1.5"/>')
# column tints for what each column carries (Stage 1)
tint = {15: CSIG, 16: CSIG, 18: CSIG, 19: CSIG, 21: C5, 22: CGND, 23: C12, 25: CSIG, 26: C12, 27: CGND, 28: CSIG, 29: CSIG, 30: CSIG}
for c, col in tint.items():
    a(f'<rect x="{x(c)-9}" y="{Y["E"]-11}" width="18" height="{Y["A"]-Y["E"]+22}" rx="9" fill="{col}" opacity=".16"/>')
TINT_TOP = {5: CSIG, 6: CSIG, 7: CSIG, 8: CSIG, 9: CSIG, 16: CSIG, 17: CSIG, 22: CGND, 23: C33, 24: CSIG, 25: CSIG}
if BUZ:
    TINT_TOP.update({18: CSIG, 26: C12, 27: CGND, 28: CSIG, 29: CSIG, 30: C12})
for c, col in TINT_TOP.items():   # top strips (F-J) used by the buzzer
    a(f'<rect x="{x(c)-9}" y="{Y["J"]-11}" width="18" height="{Y["F"]-Y["J"]+22}" rx="9" fill="{col}" opacity=".16"/>')
# rails
for k, (col, lab) in {"t_gnd": (CGND, "GND"), "t_33": (C33, "3.3 V"), "b_gnd": (CGND, "GND"), "b_12": (C12, "12 V")}.items():
    later = k == "t_gnd"   # top GND rail is unused; top 3.3 V feeds the OLED plug
    a(f'<line x1="{x(1)-6}" x2="{x(30)+6}" y1="{RAIL[k]}" y2="{RAIL[k]}" stroke="{col}" stroke-width="10" stroke-linecap="round" opacity="{".08" if later else ".22"}"/>')
    a(f'<text x="{x(1)-14}" y="{RAIL[k]+4}" text-anchor="end" style="fill:{col};opacity:{".45" if later else "1"}">{lab}</text>')
    if later:
        a(f'<text class="t" x="{x(30)+16}" y="{RAIL[k]+4}" style="font-size:10px">unused</text>')
# holes
for c in range(1, 31):
    for r in ROWS_TOP + ROWS_BOT:
        a(f'<circle cx="{x(c)}" cy="{Y[r]}" r="2.8" fill="#0a0b0d" stroke="#7d8088" stroke-width=".8" opacity=".7"/>')
    for k in RAIL:
        a(f'<circle cx="{x(c)}" cy="{RAIL[k]}" r="2.8" fill="#0a0b0d" stroke="#7d8088" stroke-width=".8" opacity=".7"/>')
    if c in (1, 5, 10, 15, 20, 25, 30) or c in tint or c in TINT_TOP:
        a(f'<text class="t" x="{x(c)}" y="{Y["F"]+ (Y["E"]-Y["F"])/2 + 4}" text-anchor="middle" style="font-size:9.5px">{c}</text>')
for r in ROWS_TOP + ROWS_BOT:
    a(f'<text class="t" x="{x(30)+16}" y="{Y[r]+4}" style="font-size:10px">{r}</text>')
# DevKit outline (dashed) and its two headers
a(f'<rect x="{x(1)-14}" y="{Y["I"]-14}" width="{x(22)-x(1)+28}" height="{Y["B"]-Y["I"]+28}" rx="6" fill="none" stroke="{INK}" stroke-width="1.6" stroke-dasharray="7 5" opacity=".7"/>')
a(f'<text x="{x(1)}" y="{Y["H"]+4}" style="font-size:12px">ESP32-S3 DevKit (plugs in last)</text>')
a(f'<text class="t" x="{x(1)}" y="{Y["G"]+4}">antenna end ← column 1 · USB → column 22</text>')
for r in "IB":
    a(f'<rect x="{x(1)-8}" y="{Y[r]-6}" width="{x(22)-x(1)+16}" height="12" rx="3" fill="#03050d" stroke="{INK}" stroke-width="1"/>')
J1 = {1: "3V3", 15: "9", 16: "10", 18: "12", 19: "13", 21: "5V", 22: "G"}
for c, lab in J1.items():
    a(f'<text x="{x(c)}" y="{Y["B"]+3.5}" text-anchor="middle" style="font-size:8.5px;fill:#f5b83d">{lab}</text>')
J3 = {5: "2", 6: "42", 7: "41", 8: "40", 9: "39", 16: "48", 17: "47", 22: "G"}   # top header (row I)
for c, lab in J3.items():
    a(f'<text x="{x(c)}" y="{Y["I"]+3.5}" text-anchor="middle" style="font-size:8.5px;fill:#f5b83d">{lab}</text>')

def wire(c1, r1, c2, r2, col, back=False, w=2.6):
    y1 = Y.get(r1, RAIL.get(r1)); y2 = Y.get(r2, RAIL.get(r2))
    dash = ' stroke-dasharray="6 5"' if back else ''
    a(f'<path d="M{x(c1)} {y1} L{x(c2)} {y2}" stroke="{col}" stroke-width="{w}" fill="none" stroke-linecap="round"{dash}/>')
    for cc, yy in ((c1, y1), (c2, y2)):
        a(f'<circle cx="{x(cc)}" cy="{yy}" r="3.6" fill="{col}"/>')

def res(c1, r1, c2, r2, lab, dy=-10, left=False, back=False):
    y1 = Y.get(r1, RAIL.get(r1)); y2 = Y.get(r2, RAIL.get(r2))
    dash = ' stroke-dasharray="6 5"' if back else ''
    a(f'<path d="M{x(c1)} {y1} L{x(c2)} {y2}" stroke="#c9ccd8" stroke-width="1.6"{dash}/>')
    mx, my = (x(c1) + x(c2)) / 2, (y1 + y2) / 2
    horiz = abs(x(c2) - x(c1)) > abs(y2 - y1)
    bw, bh = (24, 10) if horiz else (10, 24)
    a(f'<rect x="{mx-bw/2}" y="{my-bh/2}" width="{bw}" height="{bh}" rx="4" fill="#d8bf86" stroke="#8d7b63"/>')
    tx = mx if horiz else (mx - 9 if left else mx + 9)
    anchor = "middle" if horiz else ("end" if left else "start")
    a(f'<text x="{tx}" y="{my + (dy if horiz else 4)}" text-anchor="{anchor}" style="font-size:10px">{lab}</text>')
    for cc, yy in ((c1, y1), (c2, y2)):
        a(f'<circle cx="{x(cc)}" cy="{yy}" r="3.2" fill="#c9ccd8"/>')

# --- back-side wires (dashed) ---
wire(18, "C", 30, "C", CSIG, back=True)          # GPIO12 to the 1k
wire(19, "E", 25, "E", CSIG, back=True)          # tach to blower header
wire(26, "A", 26, "b_12", C12, back=True, w=3.4) # blower 12 V to the 12 V rail
wire(27, "A", 27, "b_gnd", CGND, back=True, w=3.4)  # blower GND to the Wago (star)
wire(22, "A", 22, "b_gnd", CGND, back=True)      # logic ground to the rail
# --- top side ---
wire(23, "B", 26, "B", C12)                      # TRACO 12 V
wire(15, "E", 16, "E", CSIG)                     # GPIO9 to GPIO10
res(29, "D", 30, "D", "1k")
res(27, "E", 29, "E", "10k", dy=-9)
res(16, "A", 16, "b_gnd", "22k")
res(15, "A", 15, "b_12", "100k", left=True)
# TRACO under the DevKit, D21-D23
a(f'<rect x="{x(21)-10}" y="{Y["D"]-9}" width="{x(23)-x(21)+20}" height="18" rx="3" fill="#2a3566" stroke="{INK}" stroke-width="1.2" stroke-dasharray="4 3"/>')
a(f'<text x="{x(22)}" y="{Y["D"]+4}" text-anchor="middle" style="font-size:9.5px">TRACO</text>')
a(f'<circle cx="{x(23)+6}" cy="{Y["D"]-5}" r="2" fill="{INK}"/>')
# Q1 in B27-B29 (E C B), flat face toward row A
a(f'<path d="M{x(27)-10} {Y["B"]+8} L{x(27)-10} {Y["B"]-2} Q{x(28)} {Y["B"]-18} {x(29)+10} {Y["B"]-2} L{x(29)+10} {Y["B"]+8} Z" fill="#1d2b33" stroke="{INK}" stroke-width="1.2"/>')
a(f'<text x="{x(28)}" y="{Y["B"]+4}" text-anchor="middle" style="font-size:9.5px">Q1</text>')
# blower header A25-A28
a(f'<rect x="{x(25)-10}" y="{Y["A"]-10}" width="{x(28)-x(25)+20}" height="20" rx="4" fill="#03050d" stroke="{INK}" stroke-width="1.4"/>')
for c, (lab, col) in zip(range(25, 29), (("TACH", "#ffd84a"), ("12V", "#ff5a4a"), ("GND", "#bbbbbb"), ("CTRL", "#b8743a"))):
    a(f'<rect x="{x(c)-4}" y="{Y["A"]-4}" width="8" height="8" fill="{col}"/>')
a(f'<text x="{x(30)+30}" y="{Y["A"]+4}" style="font-size:10px">← blower plug</text>')
# Wago across the bottom rails, columns 27-28
a(f'<rect x="{x(27)-10}" y="{RAIL["b_gnd"]-12}" width="{x(28)-x(27)+20}" height="{RAIL["b_12"]-RAIL["b_gnd"]+24}" rx="4" fill="#59636a" fill-opacity=".7" stroke="#9aa6ad" stroke-width="1.5"/>')
a(f'<text x="{x(30)+30}" y="{RAIL["b_gnd"]+15}" style="font-size:10px">← Wago: battery in</text>')
a(f'<text class="t" x="{x(30)+30}" y="{RAIL["b_gnd"]+29}" style="font-size:10px">(star ground)</text>')
a(f'<text x="{x(30)+30}" y="{Y["B"]+4}" style="font-size:10px">← Q1 (E C B)</text>')
# --- panel (ring button) and OLED + sensor plugs, top half ---
wire(17, "G", 24, "G", CSIG, back=True)           # SDA: GPIO47 over to the OLED plug
wire(16, "F", 25, "F", CSIG, back=True)           # SCL: GPIO48 over to the OLED plug
wire(23, "J", 23, "t_33", C33, back=True)         # OLED 3.3 V from the top rail
a(f'<path d="M{x(1)} {Y["E"]} L{x(1)-8} {Y["E"]} L{x(1)-8} {RAIL["t_33"]} L{x(1)} {RAIL["t_33"]}" stroke="{C33}" stroke-width="2.6" fill="none" stroke-dasharray="6 5"/>')
for yy in (Y["E"], RAIL["t_33"]):
    a(f'<circle cx="{x(1)}" cy="{yy}" r="3.6" fill="{C33}"/>')   # DevKit 3V3 (column 1) up to the top 3.3 V rail
def plug(c0, pins, label):
    a(f'<rect x="{x(c0)-10}" y="{Y["J"]-10}" width="{x(c0+len(pins)-1)-x(c0)+20}" height="20" rx="4" fill="#03050d" stroke="{INK}" stroke-width="1.4"/>')
    for i, (lab, col) in enumerate(pins):
        a(f'<rect x="{x(c0+i)-4}" y="{Y["J"]-4}" width="8" height="8" fill="{col}"/>')
        a(f'<text x="{x(c0+i)}" y="{Y["J"]-15}" text-anchor="middle" style="font-size:8px;fill:{col}" stroke="#0c1430" stroke-width="3" paint-order="stroke">{lab}</text>')
    a(f'<text x="{x(c0)-16}" y="{Y["J"]+4}" text-anchor="end" style="font-size:10px">{label}</text>')
plug(5, (("BTN", CSIG), ("R", CSIG), ("G", CSIG), ("B", CSIG), ("RING+", CSIG)), "ring")
plug(22, (("GND", CGND), ("3.3V", C33), ("SDA", CSIG), ("SCL", CSIG)), "OLED + sensor")

if BUZ:
    # --- optional buzzer, top half ---
    a(f'<text x="{x(18)}" y="{Y["I"]+3.5}" text-anchor="middle" style="font-size:8.5px;fill:#f5b83d">21</text>')
    wire(26, "D", 26, "F", C12, back=True)       # 12 V up to the top half
    wire(26, "I", 30, "I", C12, back=True)       # 12 V over to the buzzer plug
    wire(27, "D", 27, "F", CGND, back=True)      # Q2 emitter to the blower ground
    res(18, "H", 29, "H", "", back=True)   # GPIO21 to Q2 base, on the back, legs sleeved
    a(f'<text x="{x(23)+6}" y="{Y["H"]+16}" style="font-size:10px">1k (back)</text>')
    res(29, "F", 30, "F", "100k", dy=15)   # 12 V to Q2 base: buzzer on unless GPIO21 holds it low
    # Q2 in G27-G29 (E C B), flat face toward row F, like Q1
    a(f'<path d="M{x(27)-10} {Y["G"]+8} L{x(27)-10} {Y["G"]-2} Q{x(28)} {Y["G"]-18} {x(29)+10} {Y["G"]-2} L{x(29)+10} {Y["G"]+8} Z" fill="#1d2b33" stroke="{INK}" stroke-width="1.2"/>')
    a(f'<text x="{x(28)}" y="{Y["G"]+4}" text-anchor="middle" style="font-size:9.5px">Q2</text>')
    # buzzer plug: pins in J28 (BUZ-) and J30 (BUZ+), J29 left empty as the key
    a(f'<rect x="{x(28)-10}" y="{Y["J"]-10}" width="{x(30)-x(28)+20}" height="20" rx="4" fill="#03050d" stroke="{INK}" stroke-width="1.4"/>')
    for c, col in ((28, CSIG), (30, C12)):
        a(f'<rect x="{x(c)-4}" y="{Y["J"]-4}" width="8" height="8" fill="{col}"/>')
    a(f'<text class="t" x="{x(29)}" y="{Y["J"]+4}" text-anchor="middle">×</text>')
    a(f'<text x="{x(30)+30}" y="{Y["J"]+4}" style="font-size:10px">← buzzer plug (− , 12 V)</text>')
    a(f'<text x="{x(30)+30}" y="{Y["G"]+4}" style="font-size:10px">← Q2 (E C B)</text>')
# legend
ly = RAIL["b_12"] + 52
items = [("wire on top", INK, ""), ("wire on back", INK, ' stroke-dasharray="6 5"')]
lx = 30
for lab, col, d in items:
    a(f'<path d="M{lx} {ly} h30" stroke="{col}" stroke-width="2.6"{d}/><text class="t" x="{lx+38}" y="{ly+4}">{lab}</text>')
    lx += 160
for lab, col in (("12 V", C12), ("GND", CGND), ("5 V", C5), ("signal", CSIG)):
    a(f'<rect x="{lx}" y="{ly-7}" width="14" height="14" rx="3" fill="{col}"/><text class="t" x="{lx+20}" y="{ly+4}">{lab}</text>')
    lx += 90
a(f'<text class="t" x="30" y="{ly+28}">Each column is one strip in rows A–E and another in F–J. Dashed outline: the DevKit sits over these parts, so solder them first.</text>')
a('</svg>')
print("\n".join(o))
