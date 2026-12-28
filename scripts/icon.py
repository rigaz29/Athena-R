"""Draws port/athena.ico: the launcher's owl (port/launcher_art.cpp, art_owl) on a violet coin.

    python scripts/icon.py        (needs Pillow; only for a change of the icon)
"""
from pathlib import Path

from PIL import Image, ImageDraw

S = 1024                                   # drawn at this, then made smaller
GOLD, DARK, RIM = (255, 204, 106, 255), (26, 15, 40, 255), (214, 158, 70, 255)
TOP, BOTTOM = (92, 58, 132), (30, 17, 48)


def curve(a, b, c, d, n=24):
    """The points of a cubic Bezier curve."""
    out = []
    for i in range(1, n + 1):
        t = i / n
        k = ((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3)
        out.append(tuple(sum(w * p[j] for w, p in zip(k, (a, b, c, d))) for j in (0, 1)))
    return out


def draw(small):
    im = Image.new("RGBA", (1, S))
    for y in range(S):
        im.putpixel((0, y), tuple(round(p + (q - p) * y / S) for p, q in zip(TOP, BOTTOM)) + (255,))
    im = im.resize((S, S))
    d = ImageDraw.Draw(im)
    k = 33.5 if small else 29              # the owl is drawn in a box of 26 x 28

    def at(p):
        return S / 2 + (p[0] - 13) * k, S / 2 + (p[1] - 13.6) * k

    head = [(3, 3), (9, 6), (17, 6), (23, 3), (23, 14)] + curve((23, 14), (23, 20), (18, 24), (13, 25)) + \
        curve((13, 25), (8, 24), (3, 20), (3, 14))
    d.polygon([at(p) for p in head], fill=GOLD)
    for x in (8.6, 17.4):
        for r, ink in ((3.9 if small else 3.6, DARK), (1.5 if small else 1.4, GOLD)):
            d.ellipse(at((x - r, 12 - r)) + at((x + r, 12 + r)), fill=ink)
    d.polygon([at(p) for p in ((13, 14), (15, 18), (13, 20.5), (11, 18))], fill=DARK)
    round_ = Image.new("L", (S, S), 0)
    ImageDraw.Draw(round_).ellipse((8, 8, S - 8, S - 8), fill=255)
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(im, (0, 0), round_)
    ImageDraw.Draw(out).ellipse((8, 8, S - 8, S - 8), outline=RIM, width=56 if small else 34)
    return out


def main():
    sizes = [256, 128, 64, 48, 32, 24, 20, 16]
    pictures = [draw(n <= 32).resize((n, n), Image.LANCZOS) for n in sizes]
    pictures[0].save(Path(__file__).resolve().parent.parent / "port" / "athena.ico", append_images=pictures[1:],
                     sizes=[(n, n) for n in sizes])


if __name__ == "__main__":
    main()
