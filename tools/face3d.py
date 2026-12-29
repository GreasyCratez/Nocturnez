"""Nocturnez's pages as stomp3d scenes: the blue anodised pedal with its white field, and our midnight-blue decks, on the
butcher-block desk. make_skin.py --scene exports a page, tools/stomp3d/bake.py bakes it into tools/chassis*/.
MIT, (c) 2026 GreasyCratez.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402
import wordmark  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
K = stomp3d.K

# ---- the pedal: x and y of the real panel, stretched a little so that small print can be 16 px ------------------------
PEDAL = (20, 16, 916, 594)
DECK = (956, 16, 306, 594)
FACE_D = 74
R1, R2 = 113, 250                                # the two rows of knobs
KNOBS = {"Speed": (90, R1), "Depth": (259, R1), "Length": (494, R1), "Size/Pitch": (662, R1), "Reverb": (864, R1),
         "Low Cut": (88, R2), "High Cut": (262, R2), "Interval": (402, R2), "Shimmer": (620, R2), "Dry": (864, R2)}
LED3 = (77, 105, 133)                             # rows of three small lights; two lights use LED2
LED2 = (221, 249)
KEY1, KEY2 = 168, 294
GROUPS = {  # param: (header, header x, header y, [(led x, led y, word, side)], key x, key y)
    "Target": ("TARGET", 172, 54, [(190, LED3[0], "verb", -1), (190, LED3[1], "pitch", -1), (190, LED3[2], "filter", -1)], 174, KEY1),
    "Shape": ("SHAPE", 355, 54, [(337, LED3[0], "~tri", -1), (337, LED3[1], "~square", -1), (337, LED3[2], "~ramp", -1),
                                 (373, LED3[0], "~saw", 1), (373, LED3[1], "rand", 1), (373, LED3[2], "env", 1)], 355, KEY1),
    "Texture": ("TEXTURE", 583, 54, [(553, LED3[0], "sparse", 1), (553, LED3[1], "dense", 1), (553, LED3[2], "diffuse", 1)], 576, KEY1),
    "Quantize": ("QUANTIZE", 752, 54, [(720, LED3[0], "smooth", 1), (720, LED3[1], "half step", 1), (720, LED3[2], "scale", 1)], 746, KEY1),
    "Filter": ("FILTER", 177, 198, [(207, LED2[0], "regen", -1), (207, LED2[1], "low pass", -1)], 178, KEY2),
    "Shim Type": ("SHIMMER", 535, 198, [(554, LED2[0], "input", -1), (554, LED2[1], "regen", -1)], 534, KEY2),
    "Glimmer": ("GLIMMER", 703, 198, [(680, LED2[0], "high", 1), (680, LED2[1], "low", 1)], 700, KEY2),
    "Drive": ("DRIVE", 774, 198, [(754, LED2[0], "pre", 1), (754, LED2[1], "post", 1)], 774, KEY2),
}
FIELD = (38, 40, 916, 322)
SPLIT_X, SPLIT_Y = 812, 186
SPLIT1, SPLIT2 = 434, 313                         # MOD | DECAY and TONE | VOICE
TABS = {"MOD": (38, 40), "DECAY": (434, 40), "MIX": (812, 40), "TONE": (38, 186), "VOICE": (313, 186)}
STEP_X = [256 + 63 * k for k in range(8)]
STEP_Y, STEP_R = 367, 13
FOOT = {"Engage": (124, 494), "Favorite": (478, 494), "Infinite": (832, 494)}
FOOT_NAME = {"Engage": ("ON", "sequence step", "hold (morph)"), "Favorite": ("FAVORITE", "sequence tap", ""), "Infinite": ("INFINITE", "", "hold (sequence)")}
FOOT_D, LAMP_Y = 74, 420

# ---- the narrow deck ----------------------------------------------------------------------------------------------------
DCOLS = (1034, 1184)
DROWS = (78, 216, 354, 492)
DECK_KNOB, NAME_DY, WIN_DY, WIN_W, WIN_H = 60, 44, 70, 122, 27

# ---- the roomy decks ------------------------------------------------------------------------------------------------------
BOX = (40, 16, 1200, 594)
BCOLS = (128, 276, 424, 572)
BROWS = (86, 222, 358, 494)
BIG_KNOB, BNAME_DY, BWIN_DY, BWIN_W = 64, 46, 72, 122
VIEW = (672, 48, 536, 420)                        # the window with the night in it: x, y, w, h
SEQ_VIEW = (672, 48, 536, 330)
SEQ_X = [672 + 67 * k + 33.5 for k in range(8)]
SEQ_BTN_Y = 440
MORPH_VIEW = (524, 48, 684, 356)
DEEP_VIEW = (672, 48, 536, 420)

WHITE = (246, 249, 253)
BLUE = (48, 94, 170)
TAB_INK = (34, 72, 146)
MIDNIGHT = (24, 38, 74)
SOFT = (176, 198, 238)
GLASS = (8, 14, 30)
RIM = (92, 112, 154)
GREEN, AMBER, RED = (96, 255, 40), (255, 168, 30), (255, 52, 44)
LENS = (18, 52, 44)                               # an unlit small light
PEARL = (120, 128, 176)                           # an unlit round button
CAM = dict(zoom=.988)

ANODE = dict(color=BLUE, finish="flake", flake_color=(120, 164, 236), bevel=.13,
             finish_opts=dict(metal=.60, rough=.40, coat=.10, spec=.40, flake_scale=210, flake_amount=.22))
DARK_BOX = dict(color=MIDNIGHT, finish="flake", flake_color=(70, 98, 160), bevel=.09,
                finish_opts=dict(metal=.55, rough=.44, coat=.08, spec=.35, flake_scale=210, flake_amount=.16))


def styles():
    knob = dict(shape="spun", cuts=1, flutes=26, skirt=(11, 12, 14), cap_color=(18, 19, 22), metal=0.0, rough=.46, coat=.10)
    return {"face": dict(knob, height=.40), "deck": dict(knob, height=.20)}


def icon(d, kind, x, y, col, w=26, h=11, lw=2.0):
    """One wave drawn beside its light, centred on x, y."""
    a, b, t, u = x - w / 2, x + w / 2, y - h / 2, y + h / 2
    p = {"~tri": [(a, u), (a + w * .25, t), (a + w * .75, u), (b, t)], "~square": [(a, u), (a, t), (a + w * .5, t), (a + w * .5, u), (b, u), (b, t)],
         "~ramp": [(a, u), (a + w * .5, t), (a + w * .5, u), (b, t), (b, u)], "~saw": [(a, u), (a, t), (a + w * .5, u), (a + w * .5, t), (b, u)]}[kind]
    d.line(p, fill=col + (255,), width=lw)


def shade(pr, x, y, w, h):
    """The rolled front lip and the back edge: the blue goes deep there."""
    with pr.layer(opacity=.60, blur=10) as d:
        d.rectangle([x - 4, y - 14, x + w + 4, y + 6], fill=(6, 20, 62, 255))
        d.rectangle([x - 4, y + h - 38, x + w + 4, y + h + 12], fill=(6, 18, 56, 255))


def build(widgets):
    x0, y0, w, h = PEDAL
    sc = stomp3d.Scene(slabs=[dict(id="pedal", rect=list(PEDAL), height=.62, radius=22, **ANODE),
                              dict(id="deck", rect=list(DECK), height=.40, radius=20, **DARK_BOX)], styles=styles(), camera=CAM)
    pr = sc.print
    d = pr.d
    ink = WHITE + (255,)
    shade(pr, x0, y0, w, h)
    # the white field: one frame, its dividing lines, five filled tabs
    fx0, fy0, fx1, fy1 = FIELD
    d.rounded_rectangle([fx0, fy0, fx1, fy1], radius=6, outline=ink, width=2.4)
    d.line([(SPLIT_X, fy0), (SPLIT_X, fy1)], fill=ink, width=2.4)
    d.line([(fx0, SPLIT_Y), (SPLIT_X, SPLIT_Y)], fill=ink, width=2.4)
    d.line([(SPLIT1, fy0), (SPLIT1, SPLIT_Y)], fill=ink, width=2.4)
    d.line([(SPLIT2, SPLIT_Y), (SPLIT2, fy1)], fill=ink, width=2.4)
    for t, (tx, ty) in TABS.items():
        tw = 104 if t == "MIX" else 92
        d.rounded_rectangle([tx, ty, tx + tw, ty + 20], radius=4, fill=ink)
        pr.text((tx + tw / 2, ty + 10), t, SEMI, 19, TAB_INK, track=1.8, bold=.25)
    for p, (cx, cy) in KNOBS.items():
        pr.text((cx, cy + 56), {"Size/Pitch": "SIZE / PITCH"}.get(p, p.upper()), SEMI, 19.5, WHITE, track=1.0, bold=.2)
    for p, (t, hx, hy, leds, _, _) in GROUPS.items():
        pr.text((hx, hy), t, SEMI, 18.5, WHITE, track=.8, bold=.35)
        for lx, ly, word, side in leds:
            if word.startswith("~"):
                ix = lx + side * 29
                icon(d, word, ix, ly, WHITE)
                pr.note(word[1:] + " wave", (ix - 13, ly - 6, ix + 13, ly + 6), None, WHITE)
            else:
                pr.text((lx + side * 13, ly), word, SEMI, 18, WHITE, track=.3, anchor="rm" if side < 0 else "lm", bold=.15)
    cx, cy = KNOBS["Interval"]
    for k, t in enumerate(("2nd", "4th", "5th", "8va")):
        for side, sign in ((-1, "-"), (1, "+")):
            pr.text((cx + side * (44, 47, 47, 44)[k], cy - 33 + 21 * k), sign + t, SEMI, 17, WHITE, track=.1, anchor="rm" if side < 0 else "lm", bold=.1)
    for k, x in enumerate(STEP_X):
        pr.text((x, STEP_Y - 26), str(k + 1), SEMI, 17.5, WHITE, bold=.15)
    for p, (cx, cy) in FOOT.items():
        top, over, under = FOOT_NAME[p]
        pr.text((cx, LAMP_Y - 24), top, SEMI, 20.5, WHITE, track=1.4, bold=.3)
        if over:
            pr.text((cx, LAMP_Y + 21), over, SEMI, 17.5, WHITE, track=.4, bold=.15)
        if under:
            pr.text((cx, cy + 57), under, SEMI, 17.5, WHITE, track=.4, bold=.15)
    pr.mark(gc_mark, 298, 496, 176, WHITE)
    word_w = 218
    art = wordmark.art(word_w * K, WHITE)
    wx, wy = 654, 483
    pr.paste(art, wx - word_w / 2, wy - art.height / K / 2)
    hh = art.height / K / 2
    pr.note("Nocturnez wordmark", (wx - word_w / 2, wy - hh, wx + word_w / 2, wy + hh), None, WHITE, wide=True)
    pr.text((wx, wy + hh + 17), "time-warped reverb", SEMI, 18.5, WHITE, track=3.0, bold=.1)

    # ---- our deck
    dx0, dy0, dw, dh = DECK
    d.rounded_rectangle([dx0 + 9, dy0 + 9, dx0 + dw - 9, dy0 + dh - 9], radius=13, outline=SOFT + (255,), width=1.2)
    for c, names in enumerate((("LENGTH", "SIZE / PITCH", "SHIMMER", "REVERB"), ("HIGH CUT", "INTERVAL", "SPEED", "DEPTH"))):
        for r, t in enumerate(names):
            pr.text((DCOLS[c], DROWS[r] + NAME_DY), t, SEMI, 19.5, WHITE, track=1.0, bold=.15)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=RIM, key=(40, 54, 92))
    for p, g in GROUPS.items():
        sc.key("key " + p, g[4], g[5], (226, 230, 232), (255, 255, 255), w=24, h=24, pad=13, pad_y=14, radius=4)
    return sc


def _deck(widgets, columns, names, view=None, lines=3):
    x0, y0, w, h = BOX
    sc = stomp3d.Scene(slabs=[dict(id="box", rect=list(BOX), height=.46, radius=26, **DARK_BOX)], styles=styles(), camera=CAM)
    pr = sc.print
    d = pr.d
    d.rounded_rectangle([x0 + 12, y0 + 12, x0 + w - 12, y0 + h - 12], radius=18, outline=SOFT + (255,), width=1.3)
    for c, col in enumerate(columns):
        for r, p in enumerate(col):
            if p:
                pr.text((BCOLS[c], BROWS[r] + BNAME_DY), names.get(p, p.upper()), SEMI, 20, WHITE, track=1.1, bold=.15)
    for c in range(1, lines + 1):
        x = (BCOLS[c - 1] + BCOLS[c]) / 2
        d.line([(x, 46), (x, 580)], fill=SOFT + (110,), width=1.0)
    if view:
        x, y, sw, sh = view
        sc.screen(x + sw / 2, y + sh / 2, sw, sh, (10, 18, 44), bezel=9, height=.06, metal=.85, rough=.3, radius=12)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=RIM, key=(40, 54, 92))
    return sc


def _name(pr, cx, cy, word_w=196):
    art = wordmark.art(word_w * K, WHITE)
    hh = art.height / K / 2
    pr.paste(art, cx - word_w / 2, cy - hh)
    pr.note("Nocturnez wordmark", (cx - word_w / 2, cy - hh, cx + word_w / 2, cy + hh), None, WHITE, wide=True)


def _lines(pr, x, y, lines, dy=30):
    for k, t in enumerate(lines):
        pr.text((x, y + dy * k), t, SEMI, 21, WHITE, track=.3, anchor="lm", bold=.05)


def build_page(page, widgets, columns, names):
    if page == "sound":
        sc = _deck(widgets, columns, names, VIEW)
        _name(sc.print, 780, 522, 200)
        sc.print.mark(gc_mark, 1130, 524, 132, WHITE)
    elif page == "deep":
        sc = _deck(widgets, columns, names, DEEP_VIEW)
        _name(sc.print, 780, 522, 200)
        sc.print.mark(gc_mark, 1130, 524, 132, WHITE)
    elif page == "seq":
        sc = _deck(widgets, columns, names, SEQ_VIEW)
        pr = sc.print
        for k, x in enumerate(SEQ_X):
            pr.text((x, SEQ_BTN_Y - 36), str(k + 1), SEMI, 20, WHITE, bold=.15)
        _lines(pr, 676, 506, ("Each lit step tunes the room to its star.",
                              "RATE at Free follows STEP TIME or TAP.",))
    else:
        sc = _deck(widgets, columns, names, MORPH_VIEW, 2)
        pr = sc.print
        _lines(pr, 530, 446, ("Nine knobs have a second place: each window shows where that knob goes.",
                              "Stay = it does not move.",
                              "MORPH goes there by hand. Hold MORPH KEY and it goes by itself,",
                              "in MORPH TIME, and comes back when you let go."))
    return sc
