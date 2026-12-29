"""wordmark.py - "NOCTURNEZ" in our own one-stroke letters: tall, square, one thin line each, cut open where a sign maker's
stencil would hold together. No font file.
MIT, (c) 2026 GreasyCratez."""
from PIL import Image, ImageDraw

H, W, GAP = 22.0, 10.0, 6.2                  # letter height, width, space between, in stroke units x 2
# polylines per letter: (x 0..1, y 0..1), y down. The breaks are the point.
LETTERS = {
    "N": [[(0, 1), (0, 0), (.62, 0)], [(1, 0), (1, 1)]],
    "O": [[(.38, 0), (1, 0), (1, 1), (0, 1), (0, 0)]],
    "C": [[(1, .20), (1, 0), (0, 0), (0, 1), (1, 1), (1, .80)]],
    "T": [[(0, 0), (1, 0)], [(.5, .16), (.5, 1)]],
    "U": [[(0, 0), (0, 1), (1, 1), (1, 0)]],
    "R": [[(0, 1), (0, 0), (1, 0), (1, .52), (.30, .52)], [(.62, .66), (1, 1)]],
    "E": [[(1, 0), (0, 0), (0, 1), (1, 1)], [(.26, .5), (.86, .5)]],
    "Z": [[(0, 0), (1, 0), (1, .24), (0, .76), (0, 1), (1, 1)]],
}
WORD = "NOCTURNEZ"
ASPECT = (len(WORD) * W + (len(WORD) - 1) * GAP + 2) / (H + 2)


def mask(width, stroke=2.0):
    """The word as an "L" mask `width` px wide."""
    s = 4
    u = width * s / (len(WORD) * W + (len(WORD) - 1) * GAP + stroke)
    im = Image.new("L", (int(width * s), int((H + stroke) * u)), 0)
    d = ImageDraw.Draw(im)
    r = stroke * u / 2
    for i, c in enumerate(WORD):
        x0 = i * (W + GAP) * u + r
        for line in LETTERS[c]:
            p = [(x0 + x * W * u, r + y * H * u) for x, y in line]
            d.line(p, fill=255, width=int(2 * r))
            for x, y in p:                                     # square corners and ends, like the letters themselves
                d.rectangle([x - r, y - r, x + r - 1, y + r - 1], fill=255)
    return im.resize((int(width), int(round(im.height / s))), Image.LANCZOS)


def art(width, fill=(246, 249, 253)):
    m = mask(width)
    im = Image.new("RGBA", m.size, tuple(fill) + (255,))
    im.putalpha(m)
    return im


if __name__ == "__main__":
    p = Image.new("RGB", (1000, 240), (45, 90, 165))
    w = art(900)
    p.paste(w, (50, 50), w)
    p.save("build/tmp/word.png")
