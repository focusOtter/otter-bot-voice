#!/usr/bin/env python3
"""Draws docs/breadboard.svg (and .png if cairosvg is installed): the Realtime bench layout.

The ESP32-S3 sits on breadboard A; the amp, call button and mic sit on breadboard B so the mic is
as far from the speaker as a half-size board allows.
"""
from pathlib import Path

P = 24                      # hole pitch in px
W, H = 1320, 1100
BX, BY = 560, 220           # top-left hole (left rail "-") of breadboard B
ROWS = 30
COLS = ["L-", "L+", "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "R+", "R-"]
COL_X = {}
x = BX
for c in COLS:
    COL_X[c] = x
    x += P * (2.2 if c in ("L+", "e", "j") else 1)  # wider gaps: rail | a-e | gap | f-j | rail


def hole(col, row):
    return COL_X[col], BY + (row - 1) * P


AMP = [("LRC", 1), ("BCLK", 2), ("DIN", 3), ("GAIN", 4), ("SD", 5), ("GND", 6), ("VIN", 7)]
MIC = [("SCK", 22), ("WS", 23), ("L/R", 24), ("SD", 25), ("VDD", 26), ("GND", 27)]
J1 = ["3V3", "3V3", "RST", "4", "5", "6", "7", "15", "16", "17", "18", "8", "3", "46",
      "9", "10", "11", "12", "13", "14", "5V", "G"]

# (ESP32 J1 pin, nth, target column, target row, colour, label)
FROM_ESP = [
    ("3V3", 0, "L+", 30, "#e377c2", "3V3"),
    ("G", 0, "L-", 30, "#222222", "GND"),
    ("5V", 0, "R+", 30, "#d62728", "5V"),
    ("4", 0, "a", 13, "#bcbd22", "GPIO4"),
    ("5", 0, "j", 2, "#1f77b4", "GPIO5"),
    ("6", 0, "j", 1, "#2ca02c", "GPIO6"),
    ("7", 0, "j", 3, "#ff7f0e", "GPIO7"),
    ("15", 0, "a", 22, "#9467bd", "GPIO15"),
    ("16", 0, "a", 23, "#17becf", "GPIO16"),
    ("17", 0, "a", 25, "#8c564b", "GPIO17"),
]
# short jumpers on breadboard B: (col, row, col, row, colour)
JUMPERS = [
    ("L-", 29, "R-", 29, "#222222"),   # tie the two ground rails together
    ("i", 6, "R-", 6, "#222222"),      # amp GND
    ("i", 7, "R+", 7, "#d62728"),      # amp VIN 5V
    ("j", 15, "R-", 15, "#222222"),    # button, diagonal leg to GND
    ("b", 24, "L-", 24, "#222222"),    # mic L/R to GND = left slot
    ("b", 26, "L+", 26, "#e377c2"),    # mic VDD 3V3
    ("b", 27, "L-", 27, "#222222"),    # mic GND
]

out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
       'font-family="Helvetica, Arial, sans-serif">',
       f'<rect width="{W}" height="{H}" fill="#fbfaf7"/>',
       '<text x="30" y="42" font-size="26" font-weight="bold" fill="#333">'
       'Otter Bot Voice (Realtime): breadboard wiring</text>',
       '<text x="30" y="70" font-size="15" fill="#555">USB unplugged while wiring. '
       'Go by the labels printed on your boards; the mic\'s pin order varies by maker.</text>']

# breadboard B body
x0, y0 = COL_X["L-"] - 20, BY - 34
x1, y1 = COL_X["R-"] + 20, BY + (ROWS - 1) * P + 20
out.append(f'<rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" rx="10" fill="#eeeeea" stroke="#bbb"/>')
gx = (COL_X["e"] + COL_X["f"]) / 2
out.append(f'<rect x="{gx - 7}" y="{BY - 10}" width="14" height="{(ROWS - 1) * P + 20}" fill="#d8d8d2"/>')
for side, cols in (("L", ("L-", "L+")), ("R", ("R+", "R-"))):
    for c in cols:
        colr = "#d62728" if c.endswith("+") else "#1f4fb4"
        out.append(f'<line x1="{COL_X[c]}" y1="{BY - 14}" x2="{COL_X[c]}" y2="{BY + (ROWS - 1) * P + 10}" '
                   f'stroke="{colr}" stroke-width="2" opacity="0.35"/>')
rail_names = {"L-": "GND", "L+": "3V3", "R+": "5V", "R-": "GND"}
for c in COLS:
    label = rail_names.get(c, c)
    colr = "#d62728" if c.endswith("+") else "#1f4fb4" if c.endswith("-") else "#666"
    out.append(f'<text x="{COL_X[c]}" y="{BY - 18}" font-size="12" text-anchor="middle" fill="{colr}">{label}</text>')
for r in range(1, ROWS + 1):
    for c in COLS:
        hx, hy = hole(c, r)
        out.append(f'<rect x="{hx - 3}" y="{hy - 3}" width="6" height="6" fill="#9a9a94"/>')
    if r in (1, 5, 10, 15, 20, 25, 30):
        out.append(f'<text x="{COL_X["L-"] - 26}" y="{BY + (r - 1) * P + 4}" font-size="11" '
                   f'text-anchor="end" fill="#888">{r}</text>')
out.append(f'<text x="{(x0 + x1) / 2}" y="{y1 + 26}" font-size="15" text-anchor="middle" fill="#444" '
           'font-weight="bold">Breadboard B (audio)</text>')

# amp: header in column f rows 1-7, board hangs over the gap to the left
ax, ay = hole("f", 1)
out.append(f'<rect x="{COL_X["b"] - 8}" y="{ay - 14}" width="{ax - COL_X["b"] + 22}" height="{7 * P + 4}" '
           'rx="6" fill="#5b2a86" opacity="0.92"/>')
out.append(f'<text x="{COL_X["b"] - 2}" y="{ay + 3 * P + 4}" font-size="13" fill="#fff" font-weight="bold">MAX98357A</text>')
for name, r in AMP:
    hx, hy = hole("f", r)
    out.append(f'<circle cx="{hx}" cy="{hy}" r="6" fill="#f5c542" stroke="#000"/>')
    out.append(f'<text x="{hx - 12}" y="{hy + 4}" font-size="11" text-anchor="end" fill="#fff">{name}</text>')
# speaker off the top edge
out.append(f'<rect x="{COL_X["b"] + 4}" y="{ay - 30}" width="46" height="16" fill="#2a8a3a"/>')
out.append(f'<text x="{COL_X["b"] + 8}" y="{ay - 18}" font-size="11" fill="#fff">+  -</text>')
sx, sy = COL_X["L-"] - 90, BY - 40
out.append(f'<path d="M{COL_X["b"] + 12},{ay - 30} V{sy - 50} H{sx + 30}" stroke="#d62728" stroke-width="3" fill="none"/>')
out.append(f'<path d="M{COL_X["b"] + 40},{ay - 30} V{sy - 40} H{sx + 30}" stroke="#222" stroke-width="3" fill="none"/>')
out.append(f'<circle cx="{sx}" cy="{sy - 45}" r="30" fill="#333"/><circle cx="{sx}" cy="{sy - 45}" r="12" fill="#666"/>')
out.append(f'<text x="{sx - 70}" y="{sy + 50}" font-size="12" fill="#333">speaker: red +, black -</text>')

# mic: header in column e rows 22-27, board hangs over the gap to the right
mx, my = hole("e", 22)
out.append(f'<rect x="{mx - 10}" y="{my - 14}" width="{COL_X["i"] - mx + 18}" height="{6 * P + 4}" '
           'rx="6" fill="#1d5f8a" opacity="0.92"/>')
out.append(f'<circle cx="{COL_X["h"]}" cy="{my + 60}" r="5" fill="#ddd" stroke="#333"/>')
out.append(f'<text x="{COL_X["f"]}" y="{my + 20}" font-size="13" fill="#fff" font-weight="bold">ICS-43434</text>')
out.append(f'<text x="{COL_X["f"]}" y="{my + 100}" font-size="10" fill="#dde">mic hole up</text>')
for name, r in MIC:
    hx, hy = hole("e", r)
    out.append(f'<circle cx="{hx}" cy="{hy}" r="6" fill="#f5c542" stroke="#000"/>')
    out.append(f'<text x="{hx + 12}" y="{hy + 4}" font-size="11" fill="#fff">{name}</text>')

# button straddling the gap, rows 13-15
bx0, by0 = hole("e", 13)
bx1, by1 = hole("f", 15)
out.append(f'<rect x="{bx0 - 8}" y="{by0 - 8}" width="{bx1 - bx0 + 16}" height="{by1 - by0 + 16}" rx="4" fill="#333"/>')
out.append(f'<circle cx="{(bx0 + bx1) / 2}" cy="{(by0 + by1) / 2}" r="12" fill="#c33"/>')
for c, r in (("e", 13), ("e", 15), ("f", 13), ("f", 15)):
    hx, hy = hole(c, r)
    out.append(f'<circle cx="{hx}" cy="{hy}" r="4" fill="#ccc"/>')
out.append(f'<text x="{COL_X["R-"] + 50}" y="{hole("a", 14)[1] - 4}" font-size="13" fill="#333">call button</text>')
out.append(f'<text x="{COL_X["R-"] + 50}" y="{hole("a", 14)[1] + 14}" font-size="12" fill="#555">legs e13 e15 f13 f15</text>')

for c0, r0, c1, r1, colr in JUMPERS:
    (ax0, ay0), (ax1, ay1) = hole(c0, r0), hole(c1, r1)
    out.append(f'<path d="M{ax0},{ay0} L{ax1},{ay1}" stroke="{colr}" stroke-width="4" stroke-linecap="round"/>')

# ESP32 J1 header on breadboard A
EX, EY = 70, 270
out.append(f'<rect x="{EX - 30}" y="{EY - 60}" width="230" height="{len(J1) * P + 90}" rx="12" fill="#1d3b2a"/>')
out.append(f'<text x="{EX - 10}" y="{EY - 32}" font-size="15" fill="#fff" font-weight="bold">ESP32-S3 DevKitC</text>')
out.append(f'<text x="{EX - 10}" y="{EY - 14}" font-size="12" fill="#cfe">left header J1, on breadboard A</text>')
PX = EX + 150
used = {w[0] for w in FROM_ESP}
for i, p in enumerate(J1):
    y = EY + i * P
    label = p if not p.isdigit() else f"GPIO{p}"
    on = p in used and (p != "3V3" or i == 0)
    out.append(f'<circle cx="{PX}" cy="{y}" r="7" fill="{"#f5c542" if on else "#777"}" stroke="#000"/>')
    out.append(f'<text x="{PX - 16}" y="{y + 5}" font-size="13" text-anchor="end" '
               f'fill="{"#fff" if on else "#9ab"}">{label}</text>')
out.append(f'<text x="{EX - 10}" y="{EY + len(J1) * P + 12}" font-size="12" fill="#cfe">BOOT also = call button</text>')


def j1_y(name, nth):
    return EY + [i for i, p in enumerate(J1) if p == name][nth] * P


for i, (pin, nth, col, row, colr, label) in enumerate(FROM_ESP):
    y0_ = j1_y(pin, nth)
    tx, ty = hole(col, row)
    lane = PX + 40 + i * 22
    if col.startswith("R") or col in "fghij":
        # route under the board and up the right side
        under = BY + ROWS * P + 50 + i * 6
        right = COL_X["R-"] + 18 + (i % 4) * 8
        if row == 30:
            d = f"M{PX + 7},{y0_} H{lane} V{under} H{tx} V{ty}"
        else:
            d = f"M{PX + 7},{y0_} H{lane} V{under} H{right} V{ty} H{tx}"
    else:
        d = f"M{PX + 7},{y0_} H{lane} V{ty} H{tx}" if row != 30 else \
            f"M{PX + 7},{y0_} H{lane} V{BY + ROWS * P + 30 + i * 6} H{tx} V{ty}"
    out.append(f'<path d="{d}" fill="none" stroke="{colr}" stroke-width="4" stroke-linejoin="round" opacity="0.9"/>')
    out.append(f'<circle cx="{tx}" cy="{ty}" r="5" fill="{colr}"/>')

notes = ["Mic VDD on 3V3 only: 5V can kill it",
         "Amp VIN on 5V; GAIN and SD unconnected",
         "Wires end in the free hole beside each part pin",
         "Nothing on GPIO35-37 (PSRAM) or 0/3/45/46"]
for i, n in enumerate(notes):
    out.append(f'<text x="30" y="{H - 110 + i * 24}" font-size="15" fill="#444">• {n}</text>')
out.append("</svg>")

docs = Path(__file__).resolve().parent.parent / "docs"
svg = "\n".join(out)
(docs / "breadboard.svg").write_text(svg)
print("wrote docs/breadboard.svg")
try:
    import cairosvg
    cairosvg.svg2png(bytestring=svg.encode(), write_to=str(docs / "breadboard.png"), output_width=W * 3 // 2)
    print("wrote docs/breadboard.png")
except ImportError:
    print("pip install cairosvg to also write docs/breadboard.png")
