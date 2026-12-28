#!/usr/bin/env python3
"""Writes the SolidCraft steps of the stadium case, one JSON batch per stage.
Usage: python3 build_steps.py OUTPUT_FOLDER   then run stage1.json, stage2.json ... in SolidCraft."""
import json
import sys
from math import cos, radians, sin, tan

W, PW, PD, PH, PL = 196, 120, 64, 1.6, 2.4      # width, pitch, raised pitch, base plate
YH, HD, HH, T, WALL, CV = 78, 48, 74, radians(15), 2.8, 2.4   # screen house, lean, wall, cover
ROW, SKIN, SH, G = 5.5, 2, 56, 0.3              # seat rows, thin walls, stand height, gap
WX, WZ, WV = 59, 44.6, 42                       # window, height of its middle up the front
TOP, IN = PL + HH, W / 2 - WALL                 # top of the house, inside of its side wall
STAND_Y, HOUSE_Y, ROOF_Y = [20, 60], [YH + 16, YH + 34], [16, 74]
steps = []


def do(command, **params): steps.append({"command": command, "params": params})


def solid(name, plane, polys, start, dist, op="join", body=None, circles=(), taper=None, new=None):
    where = plane if isinstance(plane, dict) else plane
    do("sketch.create", plane=where, name=name + " sketch")
    for p in polys: do("sketch.line", points=[[round(a, 4), round(b, 4)] for a, b in p], closed=True, connect=False)
    for x, y, r in circles: do("sketch.circle.center", center=[x, y], radius=r)
    do("sketch.finish")
    q = dict(sketch=name + " sketch", distance=round(abs(dist), 4), start_offset=round(start, 4), operation=op, name=name)
    if dist < 0: q["direction"] = "negative"
    if body: q["targets"] = [body]
    if new: q["body_name"] = new
    if taper: q["taper"] = taper
    do("solid.extrude", **q)


def box(name, x0, x1, y0, y1, z0, z1, op="join", body=None, new=None):
    q = dict(corner=[round(v, 4) for v in (min(x0, x1), y0, z0)], length=round(abs(x1 - x0), 4), width=round(y1 - y0, 4),
             height=round(z1 - z0, 4), operation=op, name=name)
    if body: q["targets"] = [body]
    if new: q["body_name"] = new
    do("solid.box", **q)


def rect(x0, x1, y0, y1): return [[x0, y0], [x1, y0], [x1, y1], [x0, y1]]
def xz(p): return [[x, -z] for x, z in p]        # sketch y is -Z on the XZ plane


# The click: a springy tongue with a bump. a = towards the wall it clicks into, b = along the tongue.
TONGUE = [(-0.15, -0.6), (-0.15, 11.1), (0.75, 12), (-0.15, 12.9), (-0.15, 13.6), (-0.65, 14.3), (-1.95, 14.3), (-1.95, 2), (-3.15, 0), (-3.15, -0.6)]


def face(u, v, d): return [u, round(YH + v * sin(T) + d * cos(T), 4), round(PL + v * cos(T) - d * sin(T), 4)]
def lean(z, g): return YH + (z - PL) * tan(T) - g / cos(T)


FRONT = {"origin": [0, YH, PL], "x_dir": [1, 0, 0], "y_dir": [0, sin(T), cos(T)]}   # normal points at the viewer


def behind(name, body):                         # what is in the way of the screen house
    solid(name, "YZ", [[[lean(-2, G), -2], [lean(90, G), 90], [200, 90], [200, -2]]], -110, 220, "cut", body)


def stage(n):
    global steps
    json.dump({"commands": steps}, open(f"{sys.argv[1]}/stage{n}.json", "w"))
    print("stage", n, len(steps), "steps")
    steps = []


# ---- 1: white lines, green base
z0, z1, l = PL + PH - 0.8, PL + PH, 1.6
gx, gy, my = PW / 2 - 9, PD / 2 - 4, PD / 2
bars = [(-gx, gx, my - gy, my - gy + l), (-gx, gx, my + gy - l, my + gy), (-gx, -gx + l, my - gy, my + gy), (gx - l, gx, my - gy, my + gy),
        (-l / 2, l / 2, my - gy, my + gy)]
for s in (-1, 1):
    for deep, half in ((16, 18), (7, 10)):
        a, b = sorted((s * gx, s * (gx - deep)))
        bars += [(a, b, my - half, my - half + l), (a, b, my + half - l, my + half)]
        c, e = sorted((s * (gx - deep), s * (gx - deep + l)))
        bars.append((c, e, my - half, my + half))
for i, (a, b, c, e) in enumerate(bars): box(f"Line {i + 1}", a, b, c, e, z0, z1, "join" if i else "new", "Lines" if i else None, None if i else "Lines")
solid("Centre circle", "XY", [], z0, 0.8, "join", "Lines", [(0, my, 9.5), (0, my, 7.9)])
box("Plate", -W / 2, W / 2, 0, YH + HD + CV, 0, PL, "new", None, "Base")
box("Pitch", -PW / 2 + 0.2, PW / 2 - 0.2, 0, PD - 0.2, PL - 0.5, PL + PH, "join", "Base")
do("solid.combine", target="Base", tools=["Lines"], operation="cut", keep_tools=True, offset=0.1, name="Line grooves")
for s in (-1, 1):
    n = "R" if s > 0 else "L"
    for y in (-7.5, 7.5): box(f"Goal slot {n}{y}", s * (gx + 0.85), s * (gx + 2.75), my + y - 1.7, my + y + 1.7, 1.2, 6, "cut", "Base")
    for y in STAND_Y: solid(f"Stand click {n}{y}", "XZ", [xz([(s * (W / 2 - SKIN + a), PL + b) for a, b in TONGUE])], y - 4, 8, "join", "Base")
    for y in HOUSE_Y: solid(f"House click {n}{y}", "XZ", [xz([(s * (IN + a), PL + b) for a, b in TONGUE])], y - 4, 8, "join", "Base")
stage(1)

# ---- 2: right stand, then the left one as its mirror image; the rows below the screen
X = PW / 2
prof = [(0, 0)]
for k in range(6): prof += [(k * ROW, 5 + k * ROW), ((k + 1) * ROW, 5 + k * ROW)]
prof += [(6 * ROW, 5 + 6 * ROW), (36, 5 + 6 * ROW), (36, SH), (38, SH), (38, 0)]
solid("Stand", "XZ", [xz([(X + a, PL + b) for a, b in prof])], 0, 100, "new", None, new="Stand right")


def seats(length, stairs): return [y for y in [3 + 4.6 * i for i in range(60)] if y < length - 5 and min(abs(y + 1.7 - s) for s in stairs) > 3.4]


solid("Seats", "XY", [rect(X + ROW - 1.3, X + ROW + 0.4, y, y + 3.4) for y in seats(97, (30, 61))], PL + 4.7, 2.9, "join", "Stand right")
do("solid.pattern.rectangular", features=["Seats"], dir1=[1, 0, 1], count1=6, spacing1=round(ROW * 2 ** 0.5, 6), join=True, name="Seat rows")
solid("Stand inside", "XZ", [xz([(X + 2.4, PL - 1), (X + 36, PL + 32.6), (X + 36, PL - 1)])], SKIN, 110, "cut", "Stand right")
behind("Stand end", "Stand right")
for y in STAND_Y: box(f"Stand catch {y}", X + 35, X + 40, y - 4.3, y + 4.3, PL + 10.8, PL + 13.2, "cut", "Stand right")
for y in ROOF_Y: box(f"Roof catch {y}", X + 35, X + 40, y - 4.3, y + 4.3, PL + SH - 13.2, PL + SH - 10.8, "cut", "Stand right")
solid("Arches", "YZ", [[(y - 2.4, PL + 4), (y + 2.4, PL + 4), (y + 2.4, PL + 20), (y, PL + 22.6), (y - 2.4, PL + 20)] for y in (6, 30, 38, 46, 70, 78)],
      X + 35.5, 5, "cut", "Stand right")
box("Tier notch", X - 1, X + 4, PD + 3.7, PD + 12.3, PL - 1, PL + 2.1, "cut", "Stand right")
do("solid.mirror", bodies=["Stand right"], plane="YZ", name="Stand left side", body_name="Stand left")
w = X - G
solid("Tier", "YZ", [[(PD + a, PL + b) for a, b in [(0, 0), (0, 8), (ROW, 8), (ROW, 8 + ROW), (22, 8 + ROW), (22, 0)]]], -w, 2 * w, "new", None, new="Tier")
row = [y - w for y in seats(2 * w, (w - 22, w + 22))]
solid("Tier seats 1", "XY", [rect(x, x + 3.4, PD + ROW - 1.3, PD + ROW + 0.4) for x in row], PL + 7.7, 2.9, "join", "Tier")
solid("Tier seats 2", "XY", [rect(x, x + 3.4, PD + 2 * ROW - 0.6, PD + 2 * ROW + 0.7) for x in row], PL + 7.7 + ROW, 2.9, "join", "Tier")
solid("Tier inside", "YZ", [[(PD + a, PL + b) for a, b in [(2, -1), (2, 1.6), (12, 11.6), (12, -1)]]], -w + SKIN, 2 * (w - SKIN), "cut", "Tier")
behind("Tier back", "Tier")
for s in (-1, 1): box(f"Tier ear {s}", s * (w - 1), s * (X + 3.2), PD + 4, PD + 12, PL, PL + 1.8, "join", "Tier")
stage(2)

# ---- 3: goals, roofs, floodlights
g, zg, GW, GH, POST = gx + 1, PL + PH, 18, 8, 1.4   # a flat goal just behind the line: frame, and a thin net at its back
box("Goal frame", g, g + 1.6, my - GW / 2, my + GW / 2, zg, zg + GH, "new", None, "Goal right")
box("Goal opening", g - 1, g + 1, my - GW / 2 + POST, my + GW / 2 - POST, zg - 1, zg + GH - POST, "cut", "Goal right")
cw, ch = (GW - 2 * POST - 5 * 0.6) / 6, (GH - POST - 3 * 0.6) / 3     # 6 x 3 holes, strings 0.6 wide
solid("Goal net", "YZ", [rect(my - GW / 2 + POST + i * (cw + 0.6), my - GW / 2 + POST + i * (cw + 0.6) + cw, zg + 0.6 + j * (ch + 0.6), zg + 0.6 + j * (ch + 0.6) + ch)
                         for i in range(6) for j in range(3)], g - 1, 4, "cut", "Goal right")
for y in (-7.5, 7.5): box(f"Goal foot {y}", g, g + 1.6, my + y - 1.5, my + y + 1.5, zg - 2.5, zg, "join", "Goal right")
do("solid.mirror", bodies=["Goal right"], plane="YZ", name="Goal left side", body_name="Goal left")
zr, xe = PL + SH, W / 2
box("Roof", xe - 25, xe, 0, 91, zr, zr + 2, "new", None, "Roof right")
for y in (1, 23, 45, 66, 88.4):
    solid(f"Truss {y}", "XZ", [xz([(xe - 25, zr + 0.3), (xe - 2.4, zr + 0.3), (xe - 2.4, zr - 6), (xe - 25, zr - 1.2)])], y, 1.6, "join", "Roof right")
for y in ROOF_Y: solid(f"Roof click {y}", "XZ", [xz([(xe - SKIN + a, zr - b) for a, b in TONGUE])], y - 4, 8, "join", "Roof right")
do("solid.mirror", bodies=["Roof right"], plane="YZ", name="Roof left side", body_name="Roof left")
LX, LY = 84, YH + 32
mast = [(-2.5, -9), (2.5, -9), (2.5, 0), (4.5, 0), (4.5, 2), (3, 2), (1.8, 24), (10, 24), (10, 37), (-10, 37), (-10, 24), (-1.8, 24), (-3, 2), (-4.5, 2), (-4.5, 0), (-2.5, 0)]
solid("Floodlight", "XZ", [xz([(LX + a, TOP + b) for a, b in mast])], LY, 2.2, "new", None,
      [(LX - 6.6 + i * 4.4, -(TOP + 27.8 + j * 5.4), 1.7) for i in range(4) for j in (0, 1)], new="Floodlight right")
do("solid.mirror", bodies=["Floodlight right"], plane="YZ", name="Floodlight left side", body_name="Floodlight left")
stage(3)

# ---- 4: the screen house
f = WALL / cos(T)
solid("House", "YZ", [[(YH, PL), (YH + HD, PL), (YH + HD, TOP), (YH + HH * tan(T), TOP)]], -W / 2, W, "new", None, new="Screen house")
solid("House inside", "YZ", [[(YH + f + WALL * tan(T), PL + WALL), (YH + HD + 1, PL + WALL), (YH + HD + 1, TOP - WALL), (YH + f + (HH - WALL) * tan(T), TOP - WALL)]],
      -IN, 2 * IN, "cut", "Screen house")
axis = [0, cos(T), -sin(T)]
for u, v in ((-36.2, 21), (42.3, 21), (-36.2, 63), (42.3, 63)):
    do("solid.cylinder", base=face(u, v, 2.6), axis=axis, radius=3.2, height=4.8, operation="join", targets=["Screen house"], name=f"Board post {u} {v}")
    do("solid.cylinder", base=face(u, v, 1.6), axis=axis, radius=1.3, height=8, operation="cut", targets=["Screen house"], name=f"Board screw {u} {v}")
# Cuts start outside the wall: one that starts exactly in the surface leaves a skin of no thickness.
solid("Window", FRONT, [rect(-WX / 2, WX / 2, WV - WZ / 2, WV + WZ / 2)], 1, -6, "cut", "Screen house")
solid("Window bevel", FRONT, [rect(-WX / 2 - 2.2, WX / 2 + 2.2, WV - WZ / 2 - 2.2, WV + WZ / 2 + 2.2)], 0.5, -2.7, "cut", "Screen house", taper="-39.17 deg")
solid("Facade", FRONT, [rect(s * (47 + i * 8) - 1, s * (47 + i * 8) + 1, 16, 69) for s in (-1, 1) for i in range(6)], 1, -1.8, "cut", "Screen house")
for s in (-1, 1):
    n = "R" if s > 0 else "L"
    for y in HOUSE_Y:
        box(f"House catch {n}{y}", s * (IN - 0.5), s * (IN + 5), y - 4.3, y + 4.3, PL + 10.8, PL + 13.2, "cut", "Screen house")
        box(f"House slot {n}{y}", s * (IN - 3.6), s * IN, y - 4.3, y + 4.3, PL - 1, PL + WALL + 1, "cut", "Screen house")
    box(f"Cover catch bottom {n}", s * 35 - 4.3, s * 35 + 4.3, YH + HD - 13.2, YH + HD - 10.8, PL - 1, PL + WALL + 0.5, "cut", "Screen house")
    box(f"Cover catch top {n}", s * 50 - 4.3, s * 50 + 4.3, YH + HD - 13.2, YH + HD - 10.8, TOP - WALL - 0.5, TOP + 2, "cut", "Screen house")
    box(f"Floodlight slot {n}", s * LX - 2.6, s * LX + 2.6, LY - 0.08, LY + 2.28, TOP - 5, TOP + 2, "cut", "Screen house")
solid("Air", "XY", [rect(x - 1.25, x + 1.25, YH + 27, YH + 43) for x in range(-36, 37, 6)], TOP - 5, 8, "cut", "Screen house")
stage(4)

# ---- 5: back cover
yc, zs = YH + HD, PL + 38
box("Cover", -W / 2, W / 2, yc, yc + CV, PL, TOP, "new", None, "Back cover")
for s in (-1, 1):
    n = "R" if s > 0 else "L"
    solid(f"Cover click bottom {n}", "YZ", [[(yc - b, PL + WALL - a) for a, b in TONGUE]], s * 35 - 4, 8, "join", "Back cover")
    solid(f"Cover click top {n}", "YZ", [[(yc - b, TOP - WALL + a) for a, b in TONGUE]], s * 50 - 4, 8, "join", "Back cover")
solid("Speaker ring", "XZ", [], yc - 2, 2.4, "join", "Back cover", [(0, -zs, 22.3), (0, -zs, 20.3)])
solid("Speaker posts", "XZ", [], yc - 8, 8.4, "join", "Back cover", [(-27, -zs, 4), (27, -zs, 4)])
solid("Speaker screws", "XZ", [], yc - 9, 9, "cut", "Back cover", [(-27, -zs, 1.3), (27, -zs, 1.3)])
dots = [(0, -zs, 1.3)] + [(round(r * 5 * cos(radians(a * 60 / r)), 3), round(-zs + r * 5 * sin(radians(a * 60 / r)), 3), 1.3) for r in (1, 2, 3) for a in range(6 * r)]
solid("Grille", "XZ", [], yc - 1, 5, "cut", "Back cover", dots)
solid("Cover air", "XZ", [xz(rect(s * (44 + i * 8) - 1.25, s * (44 + i * 8) + 1.25, PL + 20, PL + 54)) for s in (-1, 1) for i in range(5)], yc - 1, 5, "cut", "Back cover")
solid("Cable notch", "XZ", [xz([(57.25, PL - 1), (62.75, PL - 1), (62.75, PL + 8), (61, PL + 9.75), (59, PL + 9.75), (57.25, PL + 8)])], yc - 1, 5, "cut", "Back cover")
colours = {"Base": "#3f9e3f", "Lines": "#ffffff", "Goal right": "#ffffff", "Goal left": "#ffffff", "Stand right": "#d51423", "Stand left": "#d51423", "Tier": "#d51423",
           "Roof right": "#e8e8e8", "Roof left": "#e8e8e8", "Floodlight right": "#e8e8e8", "Floodlight left": "#e8e8e8", "Screen house": "#3a3f4a", "Back cover": "#3a3f4a"}
for b, c in colours.items(): do("appearance.assign", bodies=[b], color=c)
stage(5)
