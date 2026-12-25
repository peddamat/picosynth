"""picosynth enclosure: a base with the port face, and a ribbed cover that slides on from behind.

    uv run --with build123d python enclosure.py      writes base and cover as STL and STEP

Seen from the port face: X right, Y into the box, Z up. X = 0 is the middle of the Luckfox.
Sizes marked A to H were measured by the owner. measure.png shows where.
"""
from math import cos, radians, sin
from pathlib import Path

from build123d import *

# Parts
DONGLE_W, DONGLE_L, DONGLE_H = 16.11, 19.34, 8.2  # A, B, C: metal body of the USB-C to USB-A dongle, without plug
PCB_GAP = 5.5                                   # D: dongle body to board edge when plugged in
COLLAR = 12.6                                   # room for the black collar of the plug, which is about 11 wide
JACK_FLANGE, JACK_BARREL, JACK_L = 14.0, 12.0, 13.74  # E, F, G: round USB-C power jack
JACK_CLIP = 2.0                                 # H: the panel must be a little thinner than this
PCB_W, PCB_L, PCB_T = 21.0, 28.14, 1.0          # Luckfox Pico Mini B, vendor drawing
USB_AXIS = 1.6                                  # middle of the USB-C socket above the board
DUPONT_W, DUPONT_H, DUPONT_L = 2.54, 7.62, 14.0  # 1x3 female housing, standing upright

# Box
X0, X1, H = -14.3, 31.7, 17.0
WALL, FLOOR, FACE, TOP = 2.0, 2.0, 2.4, 2.8
AXIS = 8.3                                      # height of all three openings
LIP = 1.0                                       # what is left of the face in front of dongle and console
FIT = 0.2
RIB_PITCH, RIB_DEPTH, RIB_ANGLE = 5.2, 1.2, 52
BADGE = "picosynth"

PCB_Y = LIP + DONGLE_L + PCB_GAP
LENGTH = round(PCB_Y + PCB_L + 1.2 + WALL, 1)
CONSOLE_X, JACK_X = DONGLE_W / 2 + 3.0, 21.9
SCREW_X, SCREW_Y = 25.2, LENGTH - 6.4           # one M2.5 x 8 self-tapping, from below
PCB_Z = AXIS - USB_AXIS - PCB_T


def box(x0, x1, y0, y1, z0, z1):
    return Pos((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2) * Box(x1 - x0, y1 - y0, z1 - z0)


def prism_y(pts, y0, y1):
    """XZ outline, extruded along Y."""
    return Pos(0, y0, 0) * extrude(Plane.XZ * make_face(Polyline(*pts, close=True)), -(y1 - y0))


def corner(cx, cz, r, a0, a1, n=10):
    return [(cx + r * cos(radians(a0 + (a1 - a0) * i / n)), cz + r * sin(radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def end_view(grow=0.0, r=2.6):
    a, b, h, c = X0 - grow, X1 + grow, H + grow, 0.5
    return [(a + c, 0), (b - c, 0), (b, c)] + corner(b - r, h - r, r, 0, 90) + corner(a + r, h - r, r, 90, 180) + [(a, c)]


def dovetail(clear):
    """The floor is wider at the top, so the cover can slide but not lift."""
    a, b = X0 + WALL + clear, X1 - WALL - clear
    return [(a + 0.3, 0), (b - 0.3, 0), (b + 0.7, FLOOR), (a - 0.7, FLOOR)]


def make_base():
    face = prism_y(end_view(), 0, FACE)
    face = chamfer(face.faces().sort_by(Axis.Y)[0].edges(), 0.6)
    b = face + prism_y(dovetail(FIT), FACE, LENGTH - WALL - 0.3)

    # Dongle: cheeks at the sides, a pad below, and a stop behind it, so plugging in never pushes on the Luckfox
    w = DONGLE_W / 2 + FIT
    back = LIP + DONGLE_L + FIT
    for s in (-1, 1):
        b += box(*sorted((s * w, s * (w + 1.4))), FACE, back + 2, FLOOR, AXIS + 3.8)
        b += box(*sorted((s * COLLAR / 2, s * (w + 1.4))), back, back + 2, FLOOR, AXIS + 3.8)
    b += box(-w, w, FACE, back, FLOOR, AXIS - DONGLE_H / 2 - 0.1)
    b -= box(-w, w, LIP, FACE + 0.01, AXIS - DONGLE_H / 2 - 0.1, AXIS + DONGLE_H / 2 + 0.2)
    b -= box(-7, 7, -1, LIP + 0.01, AXIS - 3.3, AXIS + 3.3)

    # Console: a 1x3 Dupont housing behind three pin holes
    cw, z0 = DUPONT_W / 2 + 0.13, AXIS - DUPONT_H / 2 - 0.1
    end = LIP + DUPONT_L + FIT
    b += box(CONSOLE_X + cw, CONSOLE_X + cw + 1.2, FACE, end + 1.5, FLOOR, AXIS + 3.8)
    b += box(CONSOLE_X - cw - 0.2, CONSOLE_X + cw, FACE, end + 1.5, FLOOR, z0)
    for s in (-1, 1):
        b += box(*sorted((CONSOLE_X + s * 0.75, CONSOLE_X + s * (cw + 0.1))), end, end + 1.5, FLOOR, AXIS + 3.8)
    b -= box(CONSOLE_X - cw, CONSOLE_X + cw, LIP, FACE + 0.01, z0, AXIS + DUPONT_H / 2 + 0.15)
    for i in (-1, 0, 1):
        b -= box(CONSOLE_X - 0.8, CONSOLE_X + 0.8, -1, LIP + 0.01, AXIS + i * 2.54 - 0.8, AXIS + i * 2.54 + 0.8)
    b -= Pos(CONSOLE_X, 0, AXIS - 5.4) * Rot(90, 0, 0) * Cylinder(0.6, 1.0)  # dot: ground

    b -= Pos(JACK_X, FACE / 2, AXIS) * Rot(90, 0, 0) * Cylinder(JACK_BARREL / 2 + 0.15, FACE + 1)
    b -= box(JACK_X - 8, JACK_X + 8, JACK_CLIP - 0.2, FACE + 0.01, FLOOR, AXIS + 5)  # thin enough for the clips

    # Luckfox: rests on its long edges. The right rail leaves pins 1 to 5 free for the header
    for s, y0 in ((-1, PCB_Y + 1), (1, PCB_Y + 15)):
        e = PCB_W / 2
        b += box(*sorted((s * (e - 1.2), s * (e + 1.4))), y0, PCB_Y + PCB_L - 1, FLOOR, PCB_Z)
        b += box(*sorted((s * (e + 0.25), s * (e + 1.4))), y0, PCB_Y + PCB_L - 1, FLOOR, PCB_Z + 2)

    b += Pos(SCREW_X, SCREW_Y, FLOOR + 0.9) * Cylinder(4.2, 1.8)
    b -= Pos(SCREW_X, SCREW_Y, 2) * Cylinder(1.45, 6)
    b -= Pos(SCREW_X, SCREW_Y, 1) * Cylinder(2.7, 2.2)
    return b


def soft_end(length, half_or_h, r):
    """Quarter arc that turns into 45 degrees, so the end wall prints flat on the bed without support."""
    return [(length - r + r * sin(radians(a)), half_or_h - r + r * cos(radians(a))) for a in range(0, 46, 5)] + \
           [(length, half_or_h - r + r * (2 * cos(radians(45)) - 1))]


def make_cover():
    outer = prism_y(end_view(), FACE, LENGTH)
    mid, half = (X0 + X1) / 2, (X1 - X0) / 2
    side = soft_end(LENGTH, half, 5)
    plan = [(FACE, half)] + side + [(y, -x) for y, x in reversed(side)] + [(FACE, -half)]
    outer &= extrude(make_face(Polyline(*[(mid + x, y) for y, x in plan], close=True)), H)
    prof = [(FACE, 0), (FACE, H)] + soft_end(LENGTH, H, 3) + [(LENGTH, 0.5), (LENGTH - 0.5, 0)]
    outer &= Pos(X0 - 1, 0, 0) * extrude(Plane.YZ * make_face(Polyline(*prof, close=True)), X1 - X0 + 2)

    # Shingles across one half of the top. Each one falls gently and then steps up again
    d = (cos(radians(RIB_ANGLE)), sin(radians(RIB_ANGLE)))
    n = (d[1], -d[0])
    start = (mid - 7.0, LENGTH - 24)
    plane = Plane(origin=(start[0], start[1], H), x_dir=(-n[0], -n[1], 0), z_dir=(d[0], d[1], 0))
    up = 1 if plane.y_dir.Z > 0 else -1
    saw = Sketch()
    for i in range(12):
        x = i * RIB_PITCH
        saw += make_face(Polyline((x, up), (x, -up * RIB_DEPTH), (x + 0.5, -up * RIB_DEPTH), (x + RIB_PITCH, 0),
                                  (x + RIB_PITCH, up), close=True))
    outer -= extrude(plane * saw, 100, both=True)

    c = outer - box(X0 + WALL, X1 - WALL, FACE - 1, LENGTH - WALL, -1, H - TOP)
    c -= prism_y(dovetail(0), FACE - 1, LENGTH - WALL)

    c -= box(JACK_X - 5, JACK_X + 5, FACE - 1, JACK_L + 1.5, H - TOP - 0.1, H - TOP + 0.6)  # room for the jack

    # Screw boss in the corner, and ribs that keep the dongle and the console housing down
    boss = box(SCREW_X - 4, X1 - WALL + 0.1, SCREW_Y - 4, LENGTH - WALL + 0.1, FLOOR + 2, H - TOP + 0.1)
    c += boss - Pos(SCREW_X, SCREW_Y, FLOOR + 2 + 4) * Cylinder(1.05, 10)
    for x, z, y1 in ((-4, AXIS + DONGLE_H / 2 + 0.2, 16), (4, AXIS + DONGLE_H / 2 + 0.2, 16),
                     (CONSOLE_X, AXIS + DUPONT_H / 2 + 0.3, 11)):
        z1 = H - TOP + 0.1
        rib = Plane.YZ * make_face(Polyline((FACE + 0.6, z), (y1, z), (y1 + z1 - z, z1), (FACE + 0.6, z1), close=True))
        c += Pos(x - 0.7, 0, 0) * extrude(rib, 1.4)

    # Read from the closed end, with the cables pointing away
    text = Text(BADGE, font_size=5.2, font_style=FontStyle.BOLD, align=(Align.MIN, Align.MAX))
    c -= Pos(X1 - 4.5, 6.5, H - 0.5) * Rot(0, 0, 180) * extrude(text, 2)
    return c


if __name__ == "__main__":
    here = Path(__file__).parent
    for name, part in (("base", make_base()), ("cover", make_cover())):
        assert part.is_valid and len(part.solids()) == 1, f"{name}: {len(part.solids())} solids"
        export_step(part, str(here / f"{name}.step"))
        # The cover stands on its closed end, the base lies on its floor
        out = Rot(-90, 0, 0) * part if name == "cover" else part
        out = Pos(0, 0, -out.bounding_box().min.Z) * out
        export_stl(out, str(here / f"{name}.stl"), tolerance=0.02, angular_tolerance=0.2)
        print(name, out.bounding_box().size, f"{part.volume / 1000:.1f} cm3")
