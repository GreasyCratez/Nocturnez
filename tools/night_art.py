"""night_art.py - the pictures of Nocturnez: a night over the sea that is made of the sound's own numbers. Nothing moves by itself.
  sky(w, h)          the still picture: night, a far coast, the water
  moon(w, h, t)      t 0..1 = SIZE / PITCH: small and high up = a small room, tuned up; large and low = a large room, tuned down
  path(w, h, t)      t = LENGTH: how far the moon's light runs over the water
  stars(w, h, t)     t = SHIMMER: stars come out
  grain(w, h, k)     TEXTURE: sparse = single lights, dense = a fine even veil, diffuse = fog that rises
  step(w, h, t, how) one step of the sequence as a star at its pitch: "off", "on", "now"
  trails(w, h, t, hold)  REVERB and INFINITE: the stars turn round the pole; bright = loud, long = held
  arc(w, h, t)       MORPH: the moon on its way from one side of the night to the other
All shapes are made here from noise with fixed seeds. MIT, (c) 2026 GreasyCratez."""
import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SEA = .74                       # where the water begins
SS = 3


def _noise(w, h, sx, sy, seed, octaves=4):
    r = np.random.default_rng(seed)
    out, amp = np.zeros((h, w)), 1.0
    for k in range(octaves):
        gw, gh = max(2, int(w / sx * 2 ** k) + 2), max(2, int(h / sy * 2 ** k) + 2)
        g = Image.fromarray((r.random((gh, gw)) * 255).astype(np.uint8))
        out += amp * np.asarray(g.resize((w, h), Image.BICUBIC), float) / 255
        amp *= .5
    return (out - out.min()) / (out.max() - out.min())


def _mix(a, b, t):
    return a + (b - a) * np.clip(t, 0, 1)[..., None]


def _rgba(rgb, a):
    return Image.fromarray(np.dstack([np.clip(rgb, 0, 255), np.clip(a, 0, 1) * 255]).astype(np.uint8), "RGBA")


def sky(w, h, sea=SEA):
    y = np.repeat(np.linspace(0, 1, h)[:, None], w, 1)
    one = np.ones((h, w, 3))
    im = _mix(one * np.array([7, 12, 36]), one * np.array([30, 62, 128]), (y / max(sea, .01)) ** 1.5)
    im = _mix(im, one * np.array([96, 128, 190]), np.exp(-((sea - y) / .10) ** 2) * (y < sea) * .55)
    n = _noise(w, h, w / 2.6, h / 3.2, 4, 5)                                   # a band of far haze across the sky
    x = np.repeat(np.linspace(0, 1, w)[None, :], h, 0)
    band = np.exp(-((y - .62 + .52 * x) / .17) ** 2)
    im = _mix(im, one * np.array([92, 96, 176]), band * np.clip(n * 1.5 - .45, 0, 1) * .55 * (y < sea))
    if sea < 1:
        t = (y - sea) / (1 - sea)
        im = np.where((y >= sea)[..., None], _mix(one * np.array([44, 78, 142]), one * np.array([8, 16, 42]), np.clip(t, 0, 1) ** .6), im)
        rip = _noise(w, h, w / 5, 5, 9, 3)
        im += np.where((y >= sea)[..., None], (rip[..., None] - .5) * 16, 0)
        ridge = sea - .028 - .05 * _noise(w, 8, w / 5, 8, 12, 4)[3][None, :] * (.4 + .6 * np.abs(np.linspace(-1, 1, w))[None, :])
        im = np.where(((y > ridge) & (y < sea))[..., None], np.array([10, 18, 46]), im)
    im += np.random.default_rng(3).normal(0, .8, im.shape[:2])[..., None]
    return Image.fromarray(np.clip(im, 0, 255).astype(np.uint8)).convert("RGBA")


_MOON = None


def _disc(r):
    """A full moon of radius r px: seas, a few rayed craters, darker to the edge."""
    global _MOON
    if _MOON is None:
        n = 420
        yy, xx = np.mgrid[0:n, 0:n] / (n / 2) - 1
        q = np.sqrt(xx ** 2 + yy ** 2)
        seas = np.clip((_noise(n, n, n / 2.4, n / 2.4, 31, 5) - .50) * 4.0, 0, 1)
        fine = _noise(n, n, n / 18, n / 18, 8, 4)
        v = 236 - 58 * seas + 26 * (fine - .5)
        for cx, cy, s in ((.24, .62, .09), (-.42, .12, .055), (.10, -.46, .05), (-.16, .46, .035), (.52, -.10, .04), (-.55, -.34, .045), (.36, .20, .03)):
            d = np.hypot(xx - cx, yy - cy) / s
            v += 13 * np.exp(-((d - 1) / .40) ** 2) - 9 * np.exp(-(d / .7) ** 2) + 9 * np.exp(-(d / 3.4) ** 2)
        v *= .74 + .26 * np.sqrt(np.clip(1 - q ** 2, 0, 1))
        rgb = np.dstack([v * 1.0, v * .985, v * .93])
        _MOON = _rgba(rgb, np.clip((1 - q) * n / 2 / 1.5, 0, 1))
    k = max(4, int(round(2 * r)))
    return _MOON.resize((k, k), Image.LANCZOS)


def moon_at(h, t):
    """(centre y, radius) of the moon at Size t, in px of a picture h high."""
    r = h * (.075 + .185 * t ** 1.15)
    return h * (.13 + .37 * t), r


def _glow(w, h, cx, cy, r, power=1.0):
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.hypot(xx - cx, yy - cy)
    a = (.42 * np.exp(-(np.maximum(d - r, 0) / (r * .55)) ** 1.1) + .12 * np.exp(-(np.maximum(d - r, 0) / (r * 1.6)) ** 1.2)) * power
    edge = np.clip(np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy)) / (w * .16), 0, 1)      # nothing ends in a line
    return _rgba(np.ones((h, w, 3)) * np.array([176, 202, 255]), a * edge)


def moon(w, h, t, sea=SEA):
    cy, r = moon_at(h, t)
    im = _glow(w, h, w / 2, cy, r)
    d = _disc(r)
    im.alpha_composite(d, (int(round(w / 2 - d.width / 2)), int(round(cy - d.height / 2))))
    cut = Image.new("L", (w, h), 255)
    ImageDraw.Draw(cut).rectangle([0, int(h * sea) - 4, w, h], fill=0)         # it sets behind the water
    im.putalpha(ImageChops.multiply(im.getchannel("A"), cut.filter(ImageFilter.GaussianBlur(1.2))))
    return im


def path(w, h, t):
    """The light on the water, w x h px of sea; nearer = wider and farther apart."""
    im = Image.new("RGBA", (w * SS, h * SS), (226, 236, 255, 0))
    d = ImageDraw.Draw(im)
    r = np.random.default_rng(17)
    rows = 15
    for k in range(rows):
        u = (k + .5) / rows
        on = np.clip((.06 + 1.02 * t - u) * 9, 0, 1)
        y = h * SS * (.03 + .94 * u ** 1.35)
        for _ in range(3 + k // 3):
            cx = w * SS / 2 + r.normal(0, .035 + .13 * u) * w * SS
            half = (6 + 34 * u * r.random()) * SS
            thick = (1.1 + 2.0 * u) * SS / 2
            if on > 0:
                d.ellipse([cx - half, y - thick, cx + half, y + thick], fill=(232, 240, 255, int(225 * on * (.55 + .45 * r.random()))))
            else:
                r.random()
    return im.resize((w, h), Image.LANCZOS)


def stars(w, h, t, sea=SEA):
    im = np.zeros((h * SS, w * SS))
    r = np.random.default_rng(7)
    n = int(w * h / 950)
    yy, xx = np.mgrid[-12:13, -12:13]
    for k in range(n):
        px, py, big = r.random(), r.random() ** 1.25 * (sea - .08), r.random()
        on = np.clip((.12 + t * 1.15 - k / n) * 5, 0, 1)
        if on <= 0:
            continue
        cx, cy = int(13 + px * (w * SS - 27)), int(13 + py * (h * SS - 27))
        s = 1.1 + 1.9 * big ** 3
        g = np.exp(-(xx ** 2 + yy ** 2) / (2 * s * s)) + .40 * big ** 5 * np.exp(-(xx ** 2 + yy ** 2) / 40)
        im[cy - 12:cy + 13, cx - 12:cx + 13] = np.maximum(im[cy - 12:cy + 13, cx - 12:cx + 13], g * on * (.45 + .55 * big))
    a = Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS)
    out = Image.new("RGBA", (w, h), (240, 246, 255, 0))
    out.putalpha(a)
    return out


def grain(w, h, k):
    """A strip of air just over the water."""
    y = np.repeat(np.linspace(0, 1, h)[:, None], w, 1)
    if k == 0:                                                        # single lights, each with its own small glow
        im = Image.new("RGBA", (w * SS, h * SS), (255, 222, 150, 0))
        d = ImageDraw.Draw(im)
        r = np.random.default_rng(23)
        pts = [((i + .2 + .6 * r.random()) / 13 * w * SS, (.18 + .66 * r.random()) * h * SS, 1.6 + 1.8 * r.random()) for i in range(13)]
        for cx, cy, s in pts:
            d.ellipse([cx - s * 7, cy - s * 7, cx + s * 7, cy + s * 7], fill=(255, 214, 140, 90))
        im = im.filter(ImageFilter.GaussianBlur(9))
        d = ImageDraw.Draw(im)
        for cx, cy, s in pts:
            d.ellipse([cx - s * SS / 2, cy - s * SS / 2, cx + s * SS / 2, cy + s * SS / 2], fill=(255, 240, 204, 255))
        return im.resize((w, h), Image.LANCZOS)
    if k == 1:                                                        # a fine, even, close-woven veil
        x = np.repeat(np.arange(w)[None, :], h, 0)
        n = _noise(w, h, w / 3, h / 1.5, 6, 3)
        lines = .5 + .5 * np.sin(2 * np.pi * (y * 11 + .55 * np.sin(2 * np.pi * x / w * 1.5) + .8 * n))
        a = lines ** 2 * np.exp(-((y - .56) / .30) ** 2) * .55
        return _rgba(np.ones((h, w, 3)) * np.array([170, 200, 250]), a)
    n = _noise(w, h, w / 3.4, h / 1.6, 41, 5)                         # fog
    a = np.clip((n - .22) * 1.5, 0, 1) * np.clip((y - .02) * 1.5, 0, 1) * np.clip((1 - y) * 9, 0, 1) * .80
    return _rgba(np.ones((h, w, 3)) * np.array([186, 200, 232]), a)


def _star(d, cx, cy, r, fill, inner=.40, points=4, turn=0.0):
    p = []
    for i in range(points * 2):
        a, q = math.pi * i / points + turn, r if i % 2 == 0 else r * inner
        p.append((cx + q * math.sin(a), cy - q * math.cos(a)))
    d.polygon(p, fill=fill)


STEP_PAD = 24                   # px from the picture's top / bottom to the highest / lowest star


def step(w, h, t, how):
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx, cy = w * SS / 2, (STEP_PAD + (h - 2 * STEP_PAD) * t) * SS
    col = {"off": (124, 146, 196), "on": (244, 248, 255), "now": (255, 112, 84)}[how]
    foot = (h - 5) * SS
    if how != "now":
        d.line([(cx, cy + 14 * SS), (cx, foot)], fill=col + (50 if how == "off" else 110,), width=int(1.5 * SS))
    if how == "off":
        d.ellipse([cx - 5 * SS, cy - 5 * SS, cx + 5 * SS, cy + 5 * SS], outline=col + (220,), width=int(1.8 * SS))
    else:
        big = 15 if how == "on" else 20
        g = Image.new("RGBA", im.size, col + (0,))
        ImageDraw.Draw(g).ellipse([cx - big * .75 * SS, cy - big * .75 * SS, cx + big * .75 * SS, cy + big * .75 * SS], fill=col + (170,))
        im = Image.alpha_composite(g.filter(ImageFilter.GaussianBlur(6.5 * SS)), im)
        d = ImageDraw.Draw(im)
        _star(d, cx, cy, big * SS, col + (255,), .30)
        _star(d, cx, cy, big * .56 * SS, col + (255,), .42, turn=math.pi / 4)
        if how == "now":
            d.ellipse([cx - 5 * SS, cy - 5 * SS, cx + 5 * SS, cy + 5 * SS], fill=(255, 244, 232, 255))
    return im.resize((w, h), Image.LANCZOS)


def trails(w, h, t, hold):
    """Stars turning round the pole, as a camera left open sees them: short strokes, or almost whole rings while the sound is held."""
    im = Image.new("RGBA", (w * SS, h * SS), (214, 226, 255, 0))
    d = ImageDraw.Draw(im)
    r = np.random.default_rng(77)
    cx, cy = w * .5, h * .60
    for k in range(96):
        q = 9 + 5.2 * k + r.random() * 3.2
        at, length = r.random() * 360, (150 + 150 * r.random()) if hold else (9 + 9 * r.random())
        tint = [(214, 226, 255), (255, 232, 200), (178, 200, 255), (236, 240, 255)][int(r.random() * 4)]
        power = (.30 + .70 * r.random() ** 1.5) * (.45 + .55 * t)
        box = [(cx - q) * SS, (cy - q) * SS, (cx + q) * SS, (cy + q) * SS]
        n = 14
        for i in range(n):                                             # it fades in along its way and ends at the star itself
            d.arc(box, at + length * i / n, at + length * (i + 1) / n + .3, fill=tint + (int(255 * power * ((i + 1) / n) ** 1.2),), width=int(round((1.3 + .9 * power) * SS)))
    im = im.resize((w, h), Image.LANCZOS)
    y = np.linspace(0, 1, h)[:, None] * np.ones((1, w))
    x = np.linspace(0, 1, w)[None, :]
    ridge = .87 - .07 * _noise(w, 8, w / 6, 8, 5, 4)[3][None, :] * (.5 + np.abs(x - .5))
    a = np.asarray(im.getchannel("A"), float) * (y < ridge)
    im.putalpha(Image.fromarray(a.astype(np.uint8)))
    im.alpha_composite(_rgba(np.ones((h, w, 3)) * np.array([6, 10, 28]), (y >= ridge) * 1.0))
    return im


def arc(w, h, t):
    """The moon's way across, dotted, and the moon on it."""
    at = lambda q: (w * (.13 + .74 * q), h * (.78 - .56 * math.sin(math.pi * (.12 + .76 * q))))  # noqa: E731
    im = Image.new("RGBA", (w * SS, h * SS), (200, 216, 250, 0))
    d = ImageDraw.Draw(im)
    for k in range(25):
        x, y = at(k / 24)
        s = (2.6 if k % 24 == 0 else 1.5) * SS
        d.ellipse([x * SS - s, y * SS - s, x * SS + s, y * SS + s], fill=(206, 220, 252, 235 if k / 24 <= t else 110))
    im = im.resize((w, h), Image.LANCZOS)
    x, y = at(t)
    r = h * (.10 + .07 * t)
    im.alpha_composite(_glow(w, h, x, y, r, .9))
    m = _disc(r)
    im.alpha_composite(m, (int(x - m.width / 2), int(y - m.height / 2)))
    return im
