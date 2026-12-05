"""
Bull/Bear Needle: parametric CAD for the custom servo horn and the clip-on dial plate.

Run:  python3 build_cad.py
Needs: pip install cadquery
Writes horn.step, horn.stl, dial_plate.step, dial_plate.stl and print_plate.stl
(both parts laid out for one print job) next to this file.
The STEP files import into Onshape as editable solids.

Coordinates used below (millimetres), looking at the front of the stand:
  x = right, y = up, z = toward you. The origin is the servo shaft axis,
  at the front face of the class stand.

Every number that depends on a real part is a named parameter at the top,
so a test print that is too tight or too loose is a one-line fix.
"""
import math
from pathlib import Path

import cadquery as cq

OUT = Path(__file__).resolve().parent

# ----------------------------------------------------------------------------
# Parameters: servo (SG90, nominal: 21-tooth shaft about 4.8 mm across)
# ----------------------------------------------------------------------------
SPLINE_BORE_D = 4.75      # plain press-fit hole for the shaft; tune by 0.05-0.1 after a test print
SPLINE_BORE_DEPTH = 3.2   # how far the shaft goes into the hub
SCREW_HOLE_D = 2.3        # clearance for the small servo horn screw
SCREW_HEAD_D = 4.4        # recess so the screw head sits flush
SCREW_HEAD_DEPTH = 1.0

# ----------------------------------------------------------------------------
# Parameters: horn (a candlestick from a stock chart: a body with a wick on each end)
# ----------------------------------------------------------------------------
HUB_D = 8.5
HUB_H = 5.2               # tall hub lifts the candle so it clears the dial plate
BLADE_T = 2.0             # candle thickness; sits at the front end of the hub
BODY_W = 8.5              # candle body width; same as the hub so the hub hides behind it
BODY_BOTTOM = -4.25       # body starts this far below the shaft axis (covers the hub)
BODY_TOP = 10.0           # body ends this far above the shaft axis
WICK_W = 1.6              # width of both wicks
UPPER_WICK_TIP = 16.5     # shaft axis to the tip of the upper wick: this is the pointer
LOWER_WICK_TIP = -8.5     # shaft axis to the tip of the lower wick

# ----------------------------------------------------------------------------
# Parameters: dial plate (clips onto the column of the class stand)
# ----------------------------------------------------------------------------
DIAL_R = 24.0             # radius of the half-circle dial
DIAL_T = 1.6              # plate thickness
DIAL_BAND = 11.0          # flat strip below the shaft line, holds the BEAR / BULL words
DIAL_CORNER_R = 3.0
ENGRAVE_DEPTH = 0.6
HOLE_W = 13.5             # opening around the servo's round gear housing
HOLE_SLIDE = 3.0          # extra height so the plate can slide to centre on the shaft
TICK_PERCENTS = [-3, -2, -1, 0, 1, 2, 3]
TICK_W = 0.9
TEXT_SIZE = 4.2

# Measured from the class stand STL (column that holds the servo):
COLUMN_LEFT = -9.78       # outer face of the column, left of the shaft
COLUMN_RIGHT = 7.37       # outer face of the column, right of the shaft
CLIP_CLEARANCE = 0.15     # gap per side; lower for a tighter grip
CLIP_T = 1.6              # thickness of each clip wall
CLIP_DEPTH = 8.0          # how far the clip walls reach back along the column
CLIP_Y_MIN = -19.0
CLIP_Y_MAX = 20.0


def build_horn():
    """Candlestick needle on a raised hub that presses onto the servo shaft.

    The upper wick is the pointer. The body sits over the hub, so from the
    front you only see the candle.
    """
    z0 = HUB_H - BLADE_T  # candle sits at the front end of the hub

    def slab(x_min, x_max, y_min, y_max):
        return (
            cq.Workplane("XY")
            .workplane(offset=z0)
            .polyline([(x_min, y_min), (x_max, y_min), (x_max, y_max), (x_min, y_max)])
            .close()
            .extrude(BLADE_T)
        )

    body = slab(-BODY_W / 2, BODY_W / 2, BODY_BOTTOM, BODY_TOP)
    # Each wick starts a little inside the body so the pieces fuse into one solid
    upper_wick = slab(-WICK_W / 2, WICK_W / 2, BODY_TOP - 0.5, UPPER_WICK_TIP)
    lower_wick = slab(-WICK_W / 2, WICK_W / 2, LOWER_WICK_TIP, BODY_BOTTOM + 0.5)

    hub = cq.Workplane("XY").circle(HUB_D / 2).extrude(HUB_H)
    horn = hub.union(body).union(upper_wick).union(lower_wick)

    # Socket for the servo shaft (from the back), screw hole and screw-head recess (from the front)
    bore = cq.Workplane("XY").circle(SPLINE_BORE_D / 2).extrude(SPLINE_BORE_DEPTH)
    screw = cq.Workplane("XY").circle(SCREW_HOLE_D / 2).extrude(HUB_H)
    head = (
        cq.Workplane("XY")
        .workplane(offset=HUB_H - SCREW_HEAD_DEPTH)
        .circle(SCREW_HEAD_D / 2)
        .extrude(SCREW_HEAD_DEPTH)
    )
    return horn.cut(bore).cut(screw).cut(head)


def dial_point(percent, radius):
    """Position on the dial for a percent change: -3% far left, 0% straight up, +3% far right."""
    theta = math.radians(90 + percent / 3.0 * 90)  # 0 = left (bear), 180 = right (bull)
    return (-radius * math.cos(theta), radius * math.sin(theta))


def build_dial_plate():
    """Half-circle dial with engraved ticks and words, plus two clip walls that grip the column."""
    r, b, c = DIAL_R, DIAL_BAND, DIAL_CORNER_R
    k = c * (1 - math.sqrt(0.5))
    plate = (
        cq.Workplane("XY")
        .moveTo(-r, 0)
        .lineTo(-r, -b + c)
        .threePointArc((-r + k, -b + k), (-r + c, -b))
        .lineTo(r - c, -b)
        .threePointArc((r - k, -b + k), (r, -b + c))
        .lineTo(r, 0)
        .threePointArc((0, r), (-r, 0))
        .close()
        .extrude(DIAL_T)
    )

    # Opening around the servo's gear housing, taller than wide so the plate can slide
    opening = (
        cq.Workplane("XY")
        .workplane(offset=-1)
        .slot2D(HOLE_W + HOLE_SLIDE, HOLE_W, 90)
        .extrude(DIAL_T + 2)
    )
    plate = plate.cut(opening)

    # Engraved tick marks: long at -3, 0 and +3 percent, short in between
    z_cut = DIAL_T - ENGRAVE_DEPTH
    for p in TICK_PERCENTS:
        major = p in (-3, 0, 3)
        r_in, r_out = (17.5 if major else 19.5), r - 1.2
        length = r_out - r_in
        theta = 90 + p / 3.0 * 90
        tick = (
            cq.Workplane("XY")
            .box(length, TICK_W, ENGRAVE_DEPTH + 0.5, centered=(True, True, False))
            .translate(((r_in + r_out) / 2, 0, z_cut))
            .rotate((0, 0, 0), (0, 0, 1), 180 - theta)
        )
        plate = plate.cut(tick)

    # Engraved words in the strip below the shaft line, where the needle never covers them
    for word, x in (("BEAR", -15.3), ("BULL", 15.3)):
        text = (
            cq.Workplane("XY")
            .workplane(offset=z_cut)
            .center(x, -b / 2)
            .text(word, TEXT_SIZE, ENGRAVE_DEPTH + 0.5, kind="bold", halign="center", valign="center")
        )
        plate = plate.cut(text)

    # Clip walls: reach back along both sides of the column and hold by friction
    left_inner = COLUMN_LEFT - CLIP_CLEARANCE
    right_inner = COLUMN_RIGHT + CLIP_CLEARANCE
    height = CLIP_Y_MAX - CLIP_Y_MIN
    for x0 in (left_inner - CLIP_T, right_inner):
        wall = (
            cq.Workplane("XY")
            .box(CLIP_T, height, CLIP_DEPTH, centered=(False, False, False))
            .translate((x0, CLIP_Y_MIN, -CLIP_DEPTH))
        )
        plate = plate.union(wall)
        # Below the dial, bring each wall forward to the dial's front face. With the
        # part printed face down, the whole wall then rests on the bed (no overhang).
        foot = (
            cq.Workplane("XY")
            .box(CLIP_T, -DIAL_BAND - CLIP_Y_MIN, DIAL_T, centered=(False, False, False))
            .translate((x0, CLIP_Y_MIN, 0))
        )
        plate = plate.union(foot)
    return plate


def export(shape, name):
    cq.exporters.export(shape, str(OUT / f"{name}.step"))
    cq.exporters.export(shape, str(OUT / f"{name}.stl"), tolerance=0.02, angularTolerance=0.1)
    bb = shape.val().BoundingBox()
    print(f"{name}: {bb.xlen:.1f} x {bb.ylen:.1f} x {bb.zlen:.1f} mm, volume {shape.val().Volume():.0f} mm^3")


def build_print_plate(horn, dial):
    """Both parts laid out for one print job, each face down so neither needs supports.

    Face down means the candle face of the horn and the engraved face of the dial
    sit on the print bed, with the hub and the clip walls pointing up.
    """
    gap = 8.0
    horn_flat = horn.rotate((0, 0, 0), (0, 1, 0), 180).translate((DIAL_R + gap + BODY_W / 2, 0, HUB_H))
    dial_flat = dial.rotate((0, 0, 0), (0, 1, 0), 180).translate((0, 0, DIAL_T))
    return cq.Workplane(obj=cq.Compound.makeCompound([dial_flat.val(), horn_flat.val()]))


if __name__ == "__main__":
    horn, dial = build_horn(), build_dial_plate()
    export(horn, "horn")
    export(dial, "dial_plate")
    plate = build_print_plate(horn, dial)
    cq.exporters.export(plate, str(OUT / "print_plate.stl"), tolerance=0.02, angularTolerance=0.1)
    bb = plate.val().BoundingBox()
    print(f"print_plate: {bb.xlen:.1f} x {bb.ylen:.1f} x {bb.zlen:.1f} mm, lowest point z = {bb.zmin:.2f}")
