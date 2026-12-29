"""bent_spec.py - Nocturnez's BENT page: what goes on the moonlit board (drawn by tools/bent_board.py, the family's shared board; this file
only says what is on this plugin's board).

The board is the room's insides: one processor, three memory chips (one per texture), the clock that sets the room's size, and a small reel
that somebody wired in. The bends:
  WOW       the reel's worn bearing                            -> the room drifts in pitch
  SLIP      a thumb on the flange                              -> the reel drags and catches up
  CRUSH     data lines pulled out of the converter             -> fewer steps, a grainy tail
  LEAK      a memory chip bleeding into itself                 -> the tank growls along
  ICE       a finger of ice on the address lines               -> a piece of the tail sticks and repeats
  OWL       a light sensor under the bird's eye                -> the room calls back in two notes
  CLOCK     STOCK / THIRD / SIXTH: the crystal's divider       -> slower, darker, longer
  BEND      the toggle that switches all of it in (down = the stock reverb)
Moonlit (deep night blue, silver-lilac copper) solder mask, a nightjar on a branch in the copper, REV GC-151.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file registers a two-column layout
at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["moonlit"] = dict(sub=(16, 22, 48), pour=(44, 54, 104), hi=(92, 102, 164), hi2=(126, 122, 186), hatch=(34, 42, 84),
                           panel=(10, 14, 32), line=(196, 204, 240), dim=(150, 160, 208), edge=(8, 11, 26), bevel=(120, 130, 190))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    """A nightjar sitting along a branch: flat head, wide whiskered mouth, big eye, long barred wing and tail."""
    if kind != "nightjar":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    curve = lambda a, b, c, e: [tuple(q) for q in bb.bezier(a, b, c, e, 30)]  # noqa: E731
    # the bird, head to the left
    poly(curve((-6, 62), (4, 34), (34, 22), (62, 34)) + curve((62, 34), (110, 44), (168, 74), (236, 116))
         + curve((236, 116), (190, 122), (120, 124), (78, 112)) + curve((78, 112), (44, 106), (14, 92), (-6, 62)))
    d.line([at(*p) for p in curve((-8, 63), (10, 66), (24, 66), (36, 58))], fill=0, width=bb.PW(3.0 * s))             # the wide mouth
    d.ellipse([at(24, 36), at(44, 56)], fill=0)                                                                        # the eye, half shut
    d.ellipse([at(29, 41), at(39, 51)], fill=255)
    d.line([at(22, 42), at(46, 40)], fill=0, width=bb.PW(3.4 * s))
    for k in range(4):                                                                                                 # whiskers
        a = math.radians(200 - 16 * k)
        d.line([at(-4, 64), at(-4 + 24 * math.cos(a), 64 - 24 * math.sin(a))], fill=255, width=bb.PW(1.8 * s))
    d.line([at(*p) for p in curve((66, 52), (100, 58), (150, 82), (206, 112))], fill=0, width=bb.PW(3.0 * s))          # the folded wing
    for k in range(6):                                                                                                 # bars across it
        u = 84 + 21 * k
        d.line([at(u, 68 + 7.6 * k), at(u - 10, 92 + 4.4 * k)], fill=0, width=bb.PW(2.6 * s))
    for k in range(9):                                                                                                 # specks on the breast
        px, py = 48 + 13 * (k % 5), 74 + 12 * (k // 5) + 3 * (k % 2)
        d.ellipse([at(px - 2, py - 2), at(px + 2, py + 2)], fill=0)
    # the branch
    poly(curve((-40, 118), (30, 118), (120, 142), (214, 134)) + [(214, 142)] + curve((214, 142), (120, 154), (30, 132), (-40, 130)))
    d.line([at(150, 144), at(182, 166)], fill=255, width=bb.PW(5 * s))
    d.line([at(20, 122), at(-4, 146)], fill=255, width=bb.PW(4 * s))
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout --------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts ----------------------------------------------------------------------------------------------------

def reel(d, cx, cy, r):
    """A small open tape reel screwed to the board."""
    e = lambda q, f, o=None, w=1.0: d.ellipse([bb.P(cx - q), bb.P(cy - q), bb.P(cx + q), bb.P(cy + q)], fill=f, outline=o, width=bb.PW(w))  # noqa: E731
    e(r, (166, 172, 186), (86, 92, 108), 1.6)
    e(r * .90, (58, 40, 34))
    for k in range(6):
        e(r * (.86 - .055 * k), None, (84, 60, 50), .8)
    e(r * .46, (176, 182, 196), (90, 96, 112), 1.2)
    for k in range(3):
        a = math.radians(90 + 120 * k)
        x, y, q = cx + r * .67 * math.cos(a), cy + r * .67 * math.sin(a), r * .10
        d.line([bb.P(cx + r * .4 * math.cos(a)), bb.P(cy + r * .4 * math.sin(a)), bb.P(cx + r * .95 * math.cos(a)), bb.P(cy + r * .95 * math.sin(a))], fill=(176, 182, 196), width=bb.PW(r * .16))
        d.ellipse([bb.P(x - q / 2), bb.P(y - q / 2), bb.P(x + q / 2), bb.P(y + q / 2)], fill=(120, 126, 140))
    e(r * .14, (40, 44, 54), (90, 96, 112), 1.0)


CPU = (484, 176)
MEM = ((436, 322), (540, 322), (644, 322))
REEL = (690, 462, 50)
XTAL = (640, 150)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, CPU[0], CPU[1], 20, 150, 54, ("NIGHT-8", "ROOM CPU"))
    bb.silk_text(d, (CPU[0] + 90, CPU[1] - 46), "U1", 14)
    for (x, y), t in zip(MEM, ("SPARSE", "DENSE", "DIFFUSE")):
        bb.dip(d, x, y, 8, 80, 38, (t,), socket=False, print_size=13)
    bb.crystal(d, XTAL[0], XTAL[1], "VARI")
    bb.silk_text(d, (XTAL[0] - 10, XTAL[1] + 16), "Y1", 13)
    reel(d, *REEL)
    bb.ldr(d, 868, 262, 15)
    bb.electrolytic(d, 560, 452, 20, "C9")
    bb.resistor(d, 800, 904, 318)
    bb.silk_text(d, (836, 330), "R6 10k", 13)
    bb.ceramic(d, 760, 262, 10, "22p")
    bb.led(d, 424, 560, 8)


SPEC = dict(
    mask="moonlit",
    title="NOCTURNEZ",
    rev="REV GC-151",
    mascot=("nightjar", 716, 86, 0.78),
    seed=151,
    top=[
        dict(kind="knob", param="Wow", name="Wow", pad_dx=LPAD, to=(CPU[0] - 68, CPU[1] + 40),
             path=[lpad(0), (376, lpad(0)[1]), (392, lpad(0)[1] + 16), (392, 232), (CPU[0] - 68, 232), (CPU[0] - 68, CPU[1] + 40)]),
        dict(kind="knob", param="Slip", name="Slip", pad_dx=LPAD, to=(MEM[0][0] - 28, MEM[0][1] - 32),
             path=[lpad(1), (372, lpad(1)[1]), (392, 270), (MEM[0][0] - 28, 270), (MEM[0][0] - 28, MEM[0][1] - 32)]),
        dict(kind="knob", param="Crush", name="Crush", pad_dx=LPAD, to=(MEM[0][0] - 28, MEM[0][1] + 32),
             path=[lpad(2), (366, lpad(2)[1]), (386, 380), (MEM[0][0] - 28, 380), (MEM[0][0] - 28, MEM[0][1] + 32)]),
        dict(kind="knob", param="Leak", name="Leak", pad_dx=LPAD, to=(366, 520),
             path=[lpad(3), (352, lpad(3)[1]), (366, lpad(3)[1] - 14), (366, 520)]),
    ],
    bottom=[
        dict(kind="knob", param="Ice", name="Ice", pad_dx=RPAD, to=(774, 454),
             path=[rpad(0), (934, rpad(0)[1]), (926, 46), (926, 380), (910, 396), (800, 396), (784, 412), (784, 444), (774, 454)]),
        dict(kind="knob", param="Owl", name="Owl", pad_dx=RPAD, to=(904, 318),
             path=[rpad(1), (904, rpad(1)[1] + 44), (904, 318)]),
        dict(kind="seg", param="Clock", name="Clock", options=["STOCK", "THIRD", "SIXTH"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(CPU[0] - 20, CPU[1] + 40), (CPU[0] - 20, 262), (MEM[1][0] - 28, 262), (MEM[1][0] - 28, MEM[1][1] - 32)],
        [(CPU[0] + 10, CPU[1] + 40), (CPU[0] + 10, 248), (MEM[2][0] - 28, 248), (MEM[2][0] - 28, MEM[2][1] - 32)],
        [(CPU[0] + 40, CPU[1] + 40), (CPU[0] + 40, 234), (MEM[2][0] + 10, 234), (MEM[2][0] + 10, MEM[2][1] - 32)],
        [(CPU[0] + 80, CPU[1] - 24), (610, 150)],
        [(MEM[2][0] - 10, MEM[2][1] + 32), (MEM[2][0] - 10, 418)],
        [(MEM[1][0] + 10, MEM[1][1] + 32), (MEM[1][0] + 10, 430)],
    ],
    parts=parts,
    tape=[(MEM[1][0], MEM[1][1] - 2, 52, 18, -14, 5)],
    wires=[
        ((CPU[0] + 55, CPU[1] - 40), (580, 76), (630, 70), (XTAL[0] + 26, XTAL[1] - 6), (240, 240, 240)),
        ((MEM[0][0] + 10, MEM[0][1] + 34), (470, 412), (580, 396), (650, 440), (232, 176, 30)),
        ((854, 270), (826, 290), (800, 296), (800, 318), (30, 150, 220)),
    ],
    leads=[((366, 520), (430, 470), 270, 60, (216, 40, 40), 60)],
    glue=[(MEM[0][0] - 40, MEM[0][1] + 2, 13, 10)],
    kapton=[(XTAL[0], XTAL[1] - 2, 26, 15, 12, 21)],
    sticker=(560, 520),
    notes=[
        (396, 92, "sleepy", 19, -4),
        (584, 188, "slow it", 19, 4),
        (692, 330, "loose!", 19, -5),
        (756, 500, "drags", 19, 5),
        (806, 354, "hoo-hoo", 19, -4),
        (384, 420, "brr", 19, 3),
        (838, 446, "after dark", 19, -6),
    ],
    arrows=[],
    skulls=[(350, 60, 10)],
    stars=[(940, 420), (352, 560), (900, 80)],
    tag=(828, 510),
    legend=(560, 562),
)

PRODUCT = "Nocturnez"
TABS = ["PEDAL", "SOUND", "DEEP", "SEQ", "MORPH", "BENT"]
ACTIVE = 5
DEMO = {"Wow": (0.6, "60 %"), "Slip": (0.4, "40 %"), "Crush": (0.0, "Off"), "Leak": (0.3, "30 %"),
        "Ice": (0.55, "55 %"), "Owl": (0.45, "45 %"), "Clock": (1, ""), "Bend": (1, "")}
