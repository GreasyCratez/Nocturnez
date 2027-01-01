#!/usr/bin/env python3
"""Nocturnez skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the blue pedal, every control works on its face, and a narrow deck with the eight most played ones on two Q-Link columns
  SOUND   the whole panel as a roomy deck, four Q-Link columns, and a night over the sea that shows the sound
  DEEP    the mix, the footswitches and the functions the original hides behind a second press; stars that turn while a sound is held
  SEQ     eight steps as stars at their pitch, the step keys, rate and glide
  MORPH   the second place of nine knobs
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--page sound|deep|seq|morph]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import Obj, obj, dump_json, entry, component_definition, knob_overlay_data, menu_overlay_data, overlay_component, button_data  # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402
import night_art as N  # noqa: E402

FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
VALUE_COL = (232, 241, 255)

STEPS = ["Step %d" % (k + 1) for k in range(8)]
ONS = ["On %d" % (k + 1) for k in range(8)]
PARAMS = ["Level", "Speed", "Target", "Depth", "Shape", "Length", "Texture", "Size/Pitch", "Quantize", "Reverb", "Dry", "Low Cut", "Filter", "High Cut",
          "Interval", "Shim Type", "Shimmer", "Glimmer", "Drive", "Engage", "Favorite", "Infinite", "Pre-Delay", "Resonance", "Glim Gain", "Drive Gain",
          "Glide", "Scale", "Inf Input", "Run", "Rate", "Step Time", "Tap", "Step"] + STEPS + ONS + [
          "Morph Key", "Morph", "Morph Time", "M Length", "M Size", "M Shimmer", "M Reverb", "M High Cut", "M Low Cut", "M Speed", "M Depth", "M Dry",
          "Width", "Duck", "Trails", "Save Fav", "Wow", "Slip", "Crush", "Leak", "Ice", "Owl", "Clock", "Bend", "Step Now", "Morph Now", "Morph Touch"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Target": ["Verb", "Pitch", "Filter"], "Shape": ["Tri", "Square", "Ramp", "Saw", "Random", "Env"], "Texture": ["Sparse", "Dense", "Diffuse"],
           "Quantize": ["Smooth", "Half Step", "Scale"], "Filter": ["Regen", "Low Pass"],
           "Interval": ["-8va", "-5th", "-4th", "-2nd", "-Detune", "+Detune", "+2nd", "+4th", "+5th", "+8va"], "Shim Type": ["Input", "Regen"],
           "Glimmer": ["Off", "High", "Low"], "Drive": ["Off", "Pre", "Post"],
           "Scale": ["Min Penta", "Maj Penta", "Major", "Dorian", "Min Blues", "Harm Minor", "Whole Tone", "Diminished"],
           "Rate": ["Free", "4 Bars", "2 Bars", "1 Bar", "1/2", "1/2T", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16", "1/16T", "1/32"],
           "Clock": ["STOCK", "THIRD", "SIXTH"], "Step Now": ["-", "1", "2", "3", "4", "5", "6", "7", "8"],
           "Morph Now": ["0", "1", "2", "3", "4", "5", "6", "7"]}
BOOLS = ["Engage", "Favorite", "Infinite", "Inf Input", "Run", "Tap", "Step", "Morph Key", "Trails", "Save Fav", "Bend"] + ONS
MOMENTARY = {"Tap", "Step", "Morph Key", "Save Fav"}

# Q-Link columns, top to bottom, the most played first. None = a touch key that is not on a knob.
COLUMNS = {
    "": [["Length", "Size/Pitch", "Shimmer", "Reverb"], ["High Cut", "Interval", "Speed", "Depth"]],
    "sound": [["Length", "Texture", "Size/Pitch", "Quantize"], ["Shimmer", "Interval", "Shim Type", "Glimmer"], ["Speed", "Target", "Depth", "Shape"],
              ["High Cut", "Filter", "Resonance", "Low Cut"]],
    "deep": [["Reverb", "Dry", "Width", "Duck"], ["Pre-Delay", "Drive", "Drive Gain", "Glim Gain"], ["Engage", "Favorite", "Infinite", "Inf Input"], ["Level", "Trails"]],
    "seq": [STEPS[:4], STEPS[4:], ["Rate", "Step Time", "Glide", "Scale"], ["Run"]],
    "morph": [["Morph", "Morph Time", "M Length", "M Size"], ["M Shimmer", "M Reverb", "M Dry", "M High Cut"], ["M Low Cut", "M Speed", "M Depth", "Morph Key"]],
}
# touch keys that share a deck's empty cells: param -> (column, row)
EXTRA = {"deep": {"Save Fav": (3, 2)}, "seq": {"Tap": (3, 1), "Step": (3, 2)}}
NAMES = {"Size/Pitch": "SIZE / PITCH", "Engage": "ON / OFF", "M Length": "LENGTH", "M Size": "SIZE / PITCH", "M Shimmer": "SHIMMER", "M Reverb": "REVERB", "M High Cut": "HIGH CUT",
         "M Low Cut": "LOW CUT", "M Speed": "SPEED", "M Depth": "DEPTH", "M Dry": "DRY", "Shim Type": "SHIMMER AT", "Glim Gain": "GLIM GAIN"}
PAGES = [("PEDAL", ""), ("SOUND", "sound"), ("DEEP", "deep"), ("SEQ", "seq"), ("MORPH", "morph")]

DEMO = {"Level": .5, "Speed": .40, "Depth": .25, "Length": .48, "Texture": .5, "Size/Pitch": .5, "Reverb": .5, "Dry": .5, "Low Cut": .20, "High Cut": .22, "Interval": 1, "Shim Type": 1,
        "Engage": 1, "Resonance": .40, "Glim Gain": .5, "Drive Gain": .4, "Glide": .12, "Inf Input": 1, "Rate": .5, "Step Time": .45, "Morph Time": .45,
        "M Length": .675, "M Size": .65, "M Shimmer": .70, "M Reverb": .55, "M High Cut": .5, "M Low Cut": .5, "M Speed": .5, "M Depth": .5, "M Dry": .5, "Width": 100 / 150, "Trails": 1,
        "Step 1": .5, "Step 2": .375, "Step 3": .2083, "Step 4": .375, "Step 5": .5, "Step 6": .7083, "Step 7": 1, "Step 8": .7083, "On 1": 1, "On 2": 1, "On 3": 1, "On 4": 1}
DEMO_TEXT = {"Level": "+0.0 dB", "Speed": "0.50 Hz", "Target": "Verb", "Depth": "25 %", "Shape": "Tri", "Length": "4.06 s", "Texture": "Dense", "Size/Pitch": "0 st", "Quantize": "Smooth",
             "Reverb": "0 dB", "Dry": "0 dB", "Low Cut": "44 Hz", "Filter": "Regen", "High Cut": "6.9 kHz", "Interval": "+8va", "Shim Type": "Regen", "Shimmer": "Off", "Glimmer": "Off",
             "Drive": "Off", "Pre-Delay": "Off", "Resonance": "40 %", "Glim Gain": "50 %", "Drive Gain": "+14 dB", "Glide": "23 ms", "Scale": "Min Penta", "Rate": "1/4", "Step Time": "397 ms",
             "Morph": "Off", "Morph Time": "741 ms", "M Length": "10.4 s", "M Size": "-9 st", "M Shimmer": "40 %", "M Reverb": "+1.2 dB", "M High Cut": "Stay", "M Low Cut": "Stay",
             "M Speed": "Stay", "M Depth": "Stay", "M Dry": "Stay", "Width": "100 %", "Duck": "Off", "Step 1": "0 st", "Step 2": "+3 st", "Step 3": "+7 st", "Step 4": "+3 st",
             "Step 5": "0 st", "Step 6": "-5 st", "Step 7": "-12 st", "Step 8": "-5 st"}
MOON_N, PATH_N, STAR_N, STEP_N, ARC_N, TRAIL_N = 21, 12, 9, 25, 8, 4
MOON_W, SKIRT = 330, 74


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


def strip_of(frames):
    w, h = frames[0].size
    s = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        s.paste(f, (0, i * h))
    return s


KEY_WORDS = {"Engage": ("OFF", "ON"), "Favorite": ("OFF", "RECALLED"), "Infinite": ("OFF", "HOLDING"), "Inf Input": ("OFF", "ON"), "Trails": ("OFF", "ON"), "Run": ("OFF", "RUNNING"),
             "Tap": ("TAP", None), "Step": ("STEP", None), "Save Fav": ("SAVE", None), "Morph Key": ("HOLD", "HOLDING")}


def _key(p, x, y):
    off, on = KEY_WORDS[p]
    name = "".join(c for c in p.lower() if c.isalnum())
    return dict(kind="button", param=p, id="key " + p, cx=x, cy=y, w=108, h=54, sizes=[20], text=off, text_on=on, lit=(150, 255, 110) if p in ("Engage", "Run") else (186, 206, 255), ink=(232, 241, 255),
                ink_on=(8, 20, 40), off="key_%s_off.png" % name, on="key_%s_on.png" % name, pad=9, pad_y=10, momentary=p in MOMENTARY and p != "Morph Key")     # HOLD lights while the finger is on it


def _knob(p, x, y, pre, wy, size, ww, wh=F.WIN_H):
    return dict(kind="knob", param=p, id=pre + p, cx=x, cy=y, wy=wy, size=size, style="deck", ww=ww, wh=wh)


def pedal_widgets():
    wg = [dict(kind="knob", param=p, id="face " + p, cx=x, cy=y, wy=None, size=F.FACE_D, style="face") for p, (x, y) in F.KNOBS.items()]
    for p, g in F.GROUPS.items():
        n = len(CHOICES[p])
        first = n - len(g[3])                                       # Glimmer and Drive: "Off" has no light
        for k, (x, y, _, _) in enumerate(g[3]):
            order = tuple(int(i == k + first) for i in range(n))
            wg.append(dict(kind="led", param=p, id="light %s %d" % (p, k), cx=x, cy=y, r=6.6, colors=[F.GREEN], off=F.LENS, frames=n, order=order,
                           strip="led_%s_%d.png" % ("".join(c for c in p.lower() if c.isalnum()), k)))
    for k, x in enumerate(F.STEP_X):
        wg.append(dict(kind="led", param=ONS[k], id="step %d" % (k + 1), cx=x, cy=F.STEP_Y, r=F.STEP_R, colors=[F.GREEN, F.AMBER, F.RED], off=F.PEARL, frames=2, strip="step_%d.png" % (k + 1)))
    for p, (x, y) in F.FOOT.items():
        wg.append(dict(kind="led", param=p, id="lamp " + p, cx=x, cy=F.LAMP_Y, r=8, colors=[F.GREEN], off=F.LENS, frames=2, strip="led_%s.png" % p.lower()))
        wg.append(dict(kind="stomp", param=p, id="foot " + p, cx=x, cy=y, size=F.FOOT_D))
    for c, names in enumerate(COLUMNS[""]):
        for r, p in enumerate(names):
            y = F.DROWS[r]
            wg.append(_knob(p, F.DCOLS[c], y, "deck ", y + F.WIN_DY, F.DECK_KNOB, F.WIN_W))
    return wg


def cells(page):
    out = {p: (c, r) for c, col in enumerate(COLUMNS[page]) for r, p in enumerate(col)}
    out.update(EXTRA.get(page, {}))
    return out


def page_widgets(page):
    wg = []
    for p, (c, r) in cells(page).items():
        x, y = F.BCOLS[c], F.BROWS[r]
        wg.append(_key(p, x, y + 2) if p in KEY_WORDS else _knob(p, x, y, page + " ", y + F.BWIN_DY, F.BIG_KNOB, F.BWIN_W))
    if page == "seq":
        for k, x in enumerate(F.SEQ_X):
            wg.append(dict(kind="led", param=ONS[k], id="step %d" % (k + 1), cx=x, cy=F.SEQ_BTN_Y, r=17, colors=[F.GREEN, F.AMBER, F.RED], off=F.PEARL, frames=2, strip="seqstep_%d.png" % (k + 1)))
    return wg


def widgets_of(page):
    return page_widgets(page) if page else pedal_widgets()


def printed_columns(page):
    cols = [[None] * 4 for _ in range(4)]
    for p, (c, r) in cells(page).items():
        cols[c][r] = p
    return cols


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
R = "%d %d %d %d"
BGC = "ff121214"


def still(name, image, box, handles=()):
    return entry(name, "Image", obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", image)), R % tuple(box), "No", "Show", "Always", invalidating=list(handles) or None)


def film(name, image, frames, box, param, handles=()):
    data = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))
    return entry(name, "Image", data, R % tuple(box), "No", "Hide", "Always", remap=[("Data", H(param))], invalidating=list(handles) or None)


def when(param, k, n):
    return "IndexedEnabling/%d/%d/%s" % (k, n, H(param))


def hold_open(w, remap, momentary=False):
    """A press-and-hold key. "Hold" keeps the touch open until the finger lifts, so ResetOnGestureEnd lets go then; with "Instant" on and off come at once."""
    on, off = ("clear.png", "clear.png") if w["kind"] == "stomp" else (w["off"] if momentary else w["on"], w["off"])
    data = obj(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", 1), ("numButtonsInGroup", 1), ("handleName", "Data"), ("gestureBehaviour", "Hold"))
    return entry(skin.ident(w), "Button", data, R % tuple(w["box"]), "No", "Hide", "Always", remap=remap)


def hold_strip(w, edge):
    """The morph HOLD key. A Button with ResetOnGestureEnd lets go at once on a real MPC; a clear slider holds and springs back
    (Jitterz 0.1.2, played by the owner). Where the finger lands is the value, anything above 0 is down. The slider starts
    `edge` px left of the key, so its zero end is never under the finger."""
    x, y, bw, bh = w["box"]
    name, pics = skin.ident(w), []
    if w["kind"] != "stomp":
        pics = [still(name + " up", w["off"], w["box"], [])]
        pics += [still(name + word, w["on"], w["box"], ["NonZero/" + H(p)]) for p, word in (("Morph Touch", " touched"), ("Morph Key", " down"))]
    data = obj(("version", 4), ("sliderType", "TrackAndThumb"), ("direction", "Horizontal"), ("thumbImage", "clear.png"), ("thumbTrackVisible", False),
               ("revealedImage", ""), ("revealType", "Normal"), ("handleName", "Data"))
    return pics + [entry(name, "Slider", data, R % (x - edge, y, bw + edge, bh), "No", "Show", "Always", remap=[("Data", "ResetOnGestureEnd/" + H("Morph Touch"))])]


def hit(name, box, handle, idx=1, n=1, handles=()):
    if handle.startswith("ResetOnGestureEnd/"):
        return hold_open(dict(kind="stomp", id=name, param=name, box=box), [("Data", handle)])
    b = button_data("clear.png", "clear.png", idx, n)
    return entry(name, "Button", b, R % tuple(box), "No", "Hide", "Always", remap=[("Data", handle)], invalidating=list(handles) or None)


def column_rect(widgets, params, pad=3):
    b = [w.get("cell") or w["box"] for w in widgets if w["param"] in params]
    x0, y0 = min(v[0] for v in b) - pad, max(1, min(v[1] for v in b) - 3)
    return "%d %d %d %d" % (x0, y0, max(v[0] + v[2] for v in b) + pad - x0, max(v[1] + v[3] for v in b) + 3 - y0)


def order(wg):
    return sorted(wg, key=lambda w: {"led": 0, "knob": 1, "stomp": 3, "button": 4}[w["kind"]])


class Page:
    """One baked page: its widgets in place, its pictures (drawn in order), its extra touch zones."""

    def __init__(self, page, save):
        self.page, self.pics, self.hits, self.soft = page, [], [], {}
        self.ch = stomp3d.Chassis(os.path.join(HERE, "chassis_" + page if page else "chassis"))
        self.wg = [q for q in skin.place(self.ch, widgets_of(page)) if not q["id"].startswith("step ")]     # the unlit step buttons are in the plate
        for w in self.wg:
            if w["kind"] == "knob":
                w["strip"] = "ptr_%s_%s_%d.png" % ("deck" if page else "pedal", w["style"], w["size"])
        for w in self.wg:                                          # a small light's glow ends before its neighbour
            if w["kind"] == "led" and w["id"].startswith("light "):
                st, n, _ = self.ch.patch("led", w["id"])
                yy, xx = np.mgrid[0:st.height // n, 0:st.width]
                soft = np.clip((19 - np.hypot(xx + .5 - st.width / 2, yy + .5 - st.height / n / 2)) / 8, 0, 1)
                self.soft[w["strip"]] = Image.fromarray((soft * 255).astype(np.uint8))
        save = self.feathered(save)
        line = dict(color=(250, 251, 252), edge=(0, 0, 0, 200), r0=.06, r1=.80)
        skin.save_parts(self.ch, self.wg, save, {"face": dict(line, width=5.0), "deck": dict(line, width=4.4)}, FONT_SEMI)
        getattr(self, "add_" + (page or "pedal"))(save)
        self.touch = [w for w in self.wg if w["kind"] in ("knob", "button") and (page or w["id"].startswith("deck "))]
        self.rects = [column_rect(self.touch, c) for c in COLUMNS[page]]

    # what is drawn between the background and the widgets: (kind, name, image, frames, box, param, [(param, index, count)])
    def still(self, name, image, box, conds=()):
        self.pics.append(("still", name, image, 1, box, None, conds))

    def film(self, name, image, frames, box, param, conds=()):
        self.pics.append(("film", name, image, frames, box, param, conds))

    def zone(self, flat, name, handle, idx=1, n=1, conds=()):
        x, y, w, h = flat
        self.hits.append((name, self.ch.rect(x - w / 2, y - h / 2, w, h), handle, idx, n, conds))

    def step_lights(self, save, pre, y, w, h):
        """Amber while the sequence runs, red on the step that sounds."""
        cell = F.SEQ_X[1] - F.SEQ_X[0] if self.page else F.STEP_X[1] - F.STEP_X[0]
        r = 17 if self.page else F.STEP_R
        for k in range(8):
            st, n, box = self.ch.patch("led", "step %d" % (k + 1))
            w0, h0 = st.width, st.height // n
            yy, xx = np.mgrid[0:h0, 0:w0]
            far = np.hypot(xx + .5 - w0 / 2, yy + .5 - h0 / 2)
            soft = np.clip((cell / 2 + 5 - far) / (cell / 2 + 5 - r * 1.42), 0, 1)       # a glow ends before the next button
            for f, col, conds in ((1, "green", [(ONS[k], 1, 2), ("Run", 0, 2)]), (2, "amber", [(ONS[k], 1, 2), ("Run", 1, 2)]), (3, "red", [("Step Now", k + 1, 9)])):
                img = "%s_%s_%d.png" % (pre, col, k + 1)
                lit = stomp3d.frame(st, f, n).convert("RGBA")
                lit.putalpha(Image.fromarray((soft * 255).astype(np.uint8)))
                save(img, lit)
                self.over.append(("still", "%s %s %d" % (pre, col, k + 1), img, 1, box, None, conds))
            self.zone(((F.SEQ_X if self.page else F.STEP_X)[k], y, w, h), "touch step %d" % (k + 1), H(ONS[k]))

    over = None

    def feathered(self, save):
        def go(name, im):
            m = self.soft.get(name)
            if m:
                im = im.convert("RGBA")
                for k in range(im.height // m.height):
                    f = im.crop((0, k * m.height, m.width, (k + 1) * m.height))
                    f.putalpha(ImageChops.multiply(f.getchannel("A"), m))
                    im.paste(f, (0, k * m.height))
            save(name, im)
        return go

    def add_pedal(self, save):
        self.over = []
        self.step_lights(save, "step", F.STEP_Y - 4, 60, 58)
        for p, g in F.GROUPS.items():                              # one key that walks through the choices
            n = len(CHOICES[p])
            for k in range(n):
                self.zone((g[4], g[5], 53, 53), "%s to %s" % (p, CHOICES[p][(k + 1) % n]), H(p), (k + 1) % n, n, [(p, k, n)])
        spring = "ResetOnGestureEnd/"
        ex, ey = F.FOOT["Engage"]
        self.zone((ex, F.LAMP_Y + 14, 120, 51), "sequence step", spring + H("Step"))
        self.zone((ex, ey + 60, 120, 51), "hold morph", spring + H("Morph Key"))
        self.zone((F.FOOT["Favorite"][0], F.LAMP_Y + 14, 120, 51), "sequence tap", spring + H("Tap"))
        self.zone((F.FOOT["Infinite"][0], ey + 60, 130, 51), "hold sequence", H("Run"))

    def night(self, save, view, pre, sea=N.SEA):
        x, y, w, h = view
        box = self.ch.rect(x + 3, y + 3, w - 6, h - 6)
        save(pre + "_sky.png", N.sky(box[2], box[3], sea))
        self.still(pre + " sky", pre + "_sky.png", box)
        return box

    def add_sound(self, save):
        bx, by, w, h = self.night(save, F.VIEW, "night")
        sea = int(h * N.SEA)
        save("night_stars.png", strip_of([N.stars(w, sea, i / (STAR_N - 1), 1.0) for i in range(STAR_N)]))
        self.film("stars", "night_stars.png", STAR_N, (bx, by, w, sea), "Shimmer")
        mx = bx + (w - MOON_W) // 2
        save("night_moon.png", strip_of([N.moon(MOON_W, h, i / (MOON_N - 1)).crop((0, 0, MOON_W, sea)) for i in range(MOON_N)]))
        self.film("moon", "night_moon.png", MOON_N, (mx, by, MOON_W, sea), "Size/Pitch")
        save("night_path.png", strip_of([N.path(MOON_W, h - sea, i / (PATH_N - 1)) for i in range(PATH_N)]))
        self.film("path", "night_path.png", PATH_N, (mx, by + sea, MOON_W, h - sea), "Length")
        gh = 116
        save("night_air.png", strip_of([N.grain(w, gh, k) for k in range(3)]))
        self.film("air", "night_air.png", 3, (bx, by + sea - gh + 30, w, gh), "Texture")

    def add_deep(self, save):
        bx, by, w, h = self.night(save, F.DEEP_VIEW, "deep", 1.0)
        for k, how in enumerate(("free", "held")):
            save("trails_%s.png" % how, strip_of([N.trails(w, h, i / (TRAIL_N - 1), k) for i in range(TRAIL_N)]))
            self.film("stars " + how, "trails_%s.png" % how, TRAIL_N, (bx, by, w, h), "Reverb", [("Infinite", k, 2)])

    def add_seq(self, save):
        self.over = []
        bx, by, w, h = self.night(save, F.SEQ_VIEW, "seq", 1.0)
        im = self.assets_im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for t, s in ((0, "+"), (.5, "0"), (1, "\u2013")):
            yy = N.STEP_PAD + (h - 2 * N.STEP_PAD) * t
            for xx in range(50, w - 8, 9):
                d.line([(xx, yy), (xx + 3, yy)], fill=(170, 192, 236, 90), width=1)
            d.text((7, yy), s, font=font(17), fill=(190, 208, 244, 235), anchor="lm")
        save("seq_lines.png", im)
        self.still("seq lines", "seq_lines.png", (bx, by, w, h))
        cw = 62
        for how in ("off", "on", "now"):
            save("star_%s.png" % how, strip_of([N.step(cw, h, i / (STEP_N - 1), how) for i in range(STEP_N)]))
        for k in range(8):
            x = int(round(self.ch.at(F.SEQ_X[k], F.SEQ_BTN_Y)[0] - cw / 2))
            box = (x, by, cw, h)
            self.film("dim star %d" % (k + 1), "star_off.png", STEP_N, box, STEPS[k], [(ONS[k], 0, 2)])
            self.film("star %d" % (k + 1), "star_on.png", STEP_N, box, STEPS[k], [(ONS[k], 1, 2)])
            self.film("sounding star %d" % (k + 1), "star_now.png", STEP_N, box, STEPS[k], [("Step Now", k + 1, 9)])
        self.step_lights(save, "seqstep", F.SEQ_BTN_Y - 8, 65, 76)

    def add_morph(self, save):
        bx, by, w, h = self.night(save, F.MORPH_VIEW, "morph", 1.0)
        save("morph_arc.png", strip_of([N.arc(w, h, i / (ARC_N - 1)) for i in range(ARC_N)]))
        self.film("morph moon", "morph_arc.png", ARC_N, (bx, by, w, h), "Morph Now")

    def background(self):
        return self.ch.background()

    @staticmethod
    def _handles(conds):
        return [when(*c) for c in conds]

    def children(self):
        def pic(q):
            kind, name, image, frames, box, param, conds = q
            return still(name, image, box, self._handles(conds)) if kind == "still" else film(name, image, frames, box, param, self._handles(conds))
        out = [pic(q) for q in self.pics]
        wg = order(self.wg)
        lights = [w for w in wg if w["kind"] == "led"]
        remap = lambda w: [("Data", ("ResetOnGestureEnd/" if w["param"] in MOMENTARY else "") + H(w["param"]))]  # noqa: E731
        out += [skin.entry_for(w, H, remap(w)) for w in lights]
        out += [pic(q) for q in self.over or ()]
        for w in wg:
            if w["kind"] == "led":
                continue
            if w["param"] == "Morph Key" and w["kind"] in ("stomp", "button"):
                out += hold_strip(w, 4)                            # inside its Q-Link frame
            elif w["param"] in MOMENTARY and w["kind"] in ("stomp", "button"):
                out.append(hold_open(w, remap(w), w.get("momentary")))
            else:
                out.append(skin.entry_for(w, H, remap(w)))
        for name, box, handle, idx, n, conds in self.hits:
            if handle == "ResetOnGestureEnd/" + H("Morph Key"):
                out += hold_strip(dict(kind="stomp", id=name, param=name, box=box), 16)
            else:
                out.append(hit(name, box, handle, idx, n, self._handles(conds)))
        return out

    def preview(self, bg, assets, qrect=None, demo=None, text=None):
        norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
        im = bg.convert("RGBA")

        def pic(q):
            kind, _, image, frames, box, param, conds = q
            if all(int(round(norm(p) * (n - 1))) == k for p, k, n in conds):
                a = assets[image]
                im.alpha_composite(a if kind == "still" else stomp3d.frame(a, int(round(norm(param) * (frames - 1))), frames), (int(box[0]), int(box[1])))
        for q in self.pics:
            pic(q)
        wg = order(self.wg)
        draw = lambda w: skin.preview(im, w, assets, norm, {**DEMO_TEXT, **(text or {})}.get(w["param"], ""), font(22), VALUE_COL)  # noqa: E731
        for w in wg:
            if w["kind"] == "led":
                draw(w)
        for q in self.over or ():
            pic(q)
        for w in wg:
            if w["kind"] != "led":
                draw(w)
        if qrect:
            x, y, w_, h = map(int, qrect.split())
            ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
        return im


def build_tui(pages, defs):
    defs = list(defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), BGC)))
    tabs = []
    for i, (tab, name) in enumerate(PAGES):
        pg = pages[name]
        tabs.append(obj(("version", 1), ("tabName", tab), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], pg.children(), BGC, bg_image="bg_%s.png" % tab.lower())), ("qlinkBoundsData", pg.rects)))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", len(PAGES)), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, BGC, bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    uniq = dict((k, v) for k, v in reversed(defs))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", uniq[k])) for k in dict.fromkeys(k for k, _ in defs)]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(cols):
        m = {13 + c - 4 * r: P[p] for c, params in enumerate(cols) for r, p in enumerate(params)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))
    maps = [COLUMNS[n] for _, n in PAGES] + [bent_spec.qlink_columns(bent_spec.SPEC)]
    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for i, c in enumerate(maps)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS[""])))


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters are %s, the skin expects %s" % (names, PARAMS))
    for p in params:
        if p["name"] in CHOICES and p.get("choices") and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--page", default="", help="which scene: '' (PEDAL), sound, deep, seq, morph")
    a = ap.parse_args()
    check_params(a.params)
    if a.scene:
        sc = F.build_page(a.page, page_widgets(a.page), printed_columns(a.page), NAMES) if a.page else F.build(pedal_widgets())
        sc.export(a.scene)
        return
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        if name in assets:
            return
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    pages = {name: Page(name, save) for _, name in PAGES}
    bgs = {}
    for tab, name in PAGES:
        bgs[name] = pages[name].background()
        bgs[name].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % tab.lower()), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    defs = {}
    for _, name in PAGES:
        defs.update(skin.defs(pages[name].wg, VALUE_COL, height=26.0))
    for name, data in (("TUI.json", build_tui(pages, defs)), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        run = {"Run": 1, "On 5": 1, "On 6": 1, "On 7": 1, "On 8": 0, "Step Now": 3 / 8, "Quantize": .5}
        deep = {"Texture": 1, "Target": .5, "Shape": .2, "Quantize": 1, "Filter": 1, "Glimmer": .5, "Drive": 1, "Length": .86, "Size/Pitch": .78, "Shimmer": .66, "Reverb": .62, "High Cut": .5,
                "Speed": .3, "Depth": .62, "Interval": .8, "Infinite": 1, "Favorite": 1}
        dtext = {"Texture": "Diffuse", "Target": "Pitch", "Shape": "Square", "Quantize": "Scale", "Filter": "Low Pass", "Glimmer": "High", "Drive": "Post", "Length": "18.5 s",
                 "Size/Pitch": "-7 st", "Shimmer": "66 %", "Reverb": "+1.4 dB", "High Cut": "1.5 kHz", "Speed": "0.29 Hz", "Depth": "62 %", "Interval": "+4th"}
        small = {"Size/Pitch": .1, "Texture": 0, "Length": .2, "Shimmer": .2}
        stext = {"Size/Pitch": "+12 st", "Texture": "Sparse", "Length": "1.33 s", "Shimmer": "20 %"}
        shots = [("PEDAL (clean)", "", None, None, None), ("PEDAL", "", 0, None, None), ("PEDAL (sequence, all lit)", "", 1, {**deep, **run}, dtext),
                 ("SOUND", "sound", 0, None, None), ("SOUND (large room)", "sound", None, deep, dtext), ("SOUND (small room)", "sound", 2, small, stext),
                 ("DEEP", "deep", 0, None, None), ("DEEP (held)", "deep", 2, deep, dtext), ("SEQ", "seq", None, run, None), ("SEQ (stopped)", "seq", 0, None, None), ("MORPH", "morph", 1, {"Morph": .5, "Morph Now": 4 / 7}, {"Morph": "50 %"}), ("MORPH (held)", "morph", 2, {"Morph Key": 1, "Morph Now": 1}, None)]
        for shot, name, q, demo, text in shots:
            pages[name].preview(bgs[name], assets, None if q is None else pages[name].rects[q], demo, text).convert("RGB").save(os.path.join(a.preview, "Nocturnez - %s.png" % shot))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(os.path.join(a.preview, "Nocturnez - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    raw = sum(im.width * im.height * 4 for im in assets.values()) + (len(PAGES) + 1) * 1280 * 628 * 4
    print("make_skin: %d files, %.1f KB, %.1f MB unpacked" % (len(os.listdir(a.out)), total / 1024, raw / 1048576))


if __name__ == "__main__":
    main()
