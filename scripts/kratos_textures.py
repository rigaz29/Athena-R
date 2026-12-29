"""kratos_textures.py - Kratos and his blades for `textures.py kratos` (docs/MODS.md).

An upscaler has too little to go by in God of War II's blades of 128x64, and leaves skin smooth. So the blades are made four
times as large and get the grain, pits and scratches of metal, and Kratos gets the face the disc has larger, on God of War
II's title screen, and the pores of its skin. The drawing itself stays the game's. No picture is in here, only which they are.
"""
import os
import tempfile

import numpy as np
from PIL import Image

import textures as T

BLADES = (0x80c07ea4567db7fd, 0x6d0e116bf1f44496, 0x7ef75eceb7005505, 0x8213879f471802db, 0x64b0646be719bef9, 0x4f0bf1fba0d25b84,
          0xf2339be6804144a2, 0xec3a1a72a3ad8007, 0xabe3be2c5a052aed, 0xda8da97dc4878cb6, 0xc07d1c4e3e261fe2, 0xae4df42d0b46217e)
TITLE = 0xc9aff096fa1ed949                  # his face, armour and skirt on God of War II's title screen, 512x512
SKIN = (16, 80, 80, 144)                    # a piece of plain skin there: top, bottom, left, right
# His own clothes in both games, and as he is after the Colossus in God of War II; those with TITLE's face where it is.
BODIES = {0x18d48a2d94057488: 0, 0xeb678140315762f3: 0, 0x8b3740379533e7f4: 0,
          0xf0282104ca1fc199: TITLE, 0xb822d1432e2ef911: 0, 0x7160a4d1f570620b: 0,
          0xd8eeb1fca0f5f591: TITLE, 0xfbc9f1d6db65c8aa: 0, 0x48c110f586ab8530: 0}
# The armour he starts God of War II in is on the disc twice as large.
ARMOUR = {0x9a6d5f74972fafd4: TITLE, 0x27480d3b29bd5f44: 0x57a282699620d881, 0xcf1244b97e2cfa6b: 0x6b5d010f8ead6408}
PORES = 2.6                                 # of 255
BLADE_TIMES = 4


def soft(a, sy, sx=None):
    """A blur that goes on at the other side; how far down and across."""
    y, x = np.fft.fftfreq(a.shape[0])[:, None], np.fft.fftfreq(a.shape[1])[None]
    sx = sy if sx is None else sx
    return np.fft.ifft2(np.fft.fft2(a) * np.exp(-2 * np.pi ** 2 * ((y * sy) ** 2 + (x * sx) ** 2))).real.astype(np.float32)


def step(x, lo, hi):
    x = np.clip((x - lo) / (hi - lo), 0, 1)
    return x * x * (3 - 2 * x)


def grain(rng, shape, sy, sx):
    n = soft(rng.normal(size=shape), sy, sx)
    return n / n.std()


def metal(a, rng):
    """Brushed along the blade, pitted and scratched, its edges a little worn. Not on what glows and what is empty."""
    y = a.mean(2)
    h, w = y.shape
    # The small picture's noise comes back as spots, which a bright light shows: smooth where nothing is drawn.
    calm = 1 - step(soft(np.abs(soft(y, 1.5) - soft(y, 8)), 5), 7, 16)
    a = a + (np.stack([soft(a[..., n], 2.5) for n in range(3)], -1) - a) * calm[..., None] * 0.85
    y = a.mean(2)
    scratches = np.zeros((h, w), np.float32)
    for _ in range(h * w // 1200):
        n, at = int(rng.integers(8, 46)), rng.normal(0.35, 0.5)
        k = np.arange(n)
        py, px = (rng.integers(0, h) + k * np.sin(at)).astype(int) % h, (rng.integers(0, w) + k * np.cos(at)).astype(int) % w
        scratches[py, px] = rng.uniform(4, 13) * np.sin(np.pi * (k + 0.5) / n)
    add = grain(rng, (h, w), 0.7, 7) * 2 + grain(rng, (h, w), 1, 1) * 1.5 + soft(scratches, 0.5)
    add -= np.clip(grain(rng, (h, w), 1.6, 1.6) - 2.2, 0, 1) * 45
    add += np.clip((y - soft(y, 4)) / 40, -1, 1) * 9
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    glows = ((r > 2.2 * g + 20) & (g < 70)) | (b > 1.4 * r + 12)
    where = step(soft(y, 2), 25, 80) * (1 - 0.6 * step(soft(y, 2), 150, 220)) * (1 - np.clip(soft(glows.astype(np.float32), 2) * 3, 0, 1))
    return a + (add * where)[..., None] * np.array([1, 0.97, 0.9], np.float32)


def pores(title, shape, rng):
    """Noise as fine and as coarse as the skin of TITLE is, of a strength of 1, for any size."""
    y = np.asarray(title.convert("L"), np.float32)
    y = (y - soft(y, 3))[SKIN[0]:SKIN[1], SKIN[2]:SKIN[3]]
    n = len(y)
    how = np.abs(np.fft.fft2((y - y.mean()) * np.hanning(n)[:, None] * np.hanning(n)[None]))
    how = np.asarray(Image.fromarray(np.fft.fftshift(how).astype(np.float32)).resize(shape[::-1], Image.BICUBIC))
    out = np.fft.ifft2(np.fft.fft2(rng.normal(size=shape)) * np.fft.ifftshift(np.maximum(how, 0))).real
    return (out / out.std()).astype(np.float32)


def skin(a):
    """Where he is bare: pale, or his red paint, and neither dark nor gold."""
    top, low = a.max(2), a.min(2)
    return soft(step(a.mean(2), 80, 140) * (1 - step(top - low, 45, 75)), 2)


def graft(a, small, large):
    """The larger picture where it shows what the small one does."""
    down = large.resize(small.size, Image.BOX)
    off = np.abs(np.asarray(small, np.float32) - np.asarray(down, np.float32))
    off = soft(np.abs(off - np.median(off, (0, 1))).mean(2), 3)
    part = np.asarray(Image.fromarray(1 - step(off, 5, 10)).resize(large.size, Image.BICUBIC))[..., None]
    b = np.asarray(T.coloured(large.convert("RGBA"), small).convert("RGB"), np.float32)
    return a * (1 - part) + b * part, part


def body(job):
    i, t, how, made, donor, title, path = job
    base = t.picture()
    rgb = base.convert("RGB")
    a = T.twice(i, rgb, how, made)
    bare, rng = skin(a), np.random.default_rng(i)
    if donor:
        a, part = graft(a, rgb, donor.picture().convert("RGB"))
        bare = bare * (1 - part[..., 0])                # that has its own
    a = a + (pores(title.picture(), bare.shape, rng) * bare)[..., None] * PORES
    return T.store(a, base, path)


def blade(job):
    i, t, made, path = job
    base = t.picture()
    a = T.enlarged(base.convert("RGB"), 1, os.path.join(made, "%016x_1.png" % i), BLADE_TIMES)
    return T.store(metal(a, np.random.default_rng(i)), base, path)


def hand_over(job):
    """A blade's picture for the upscaler."""
    i, t, src = job
    a = np.pad(np.asarray(t.picture().convert("RGB")), ((T.PAD, T.PAD), (T.PAD, T.PAD), (0, 0)), "symmetric")
    Image.fromarray(a).save(os.path.join(src, "%016x_1.png" % i))


def make(args, all_, ex):
    if not os.path.isfile(os.path.join(args.upscaler, T.EXE)):
        T.die("no upscaler in %s: python scripts/textures.py upscaler fetches it" % args.upscaler)

    def path(i):
        d = T.folder(args.out, all_[i].games)
        os.makedirs(d, exist_ok=True)
        return os.path.join(d, "%016x.dds" % i)

    with tempfile.TemporaryDirectory(prefix="athena-kratos-") as tmp:
        src, made = os.path.join(tmp, "in"), os.path.join(tmp, "out")
        os.mkdir(src)
        os.mkdir(made)
        how = dict(ex.map(T.prepare, [(i, all_[i], src) for i in BODIES]))
        list(ex.map(hand_over, [(i, all_[i], src) for i in BLADES]))
        T.upscale(args, src, made)
        size = sum(ex.map(blade, [(i, all_[i], made, path(i)) for i in BLADES]))
        size += sum(ex.map(body, [(i, all_[i], how[i], made, all_.get(d), all_[TITLE], path(i)) for i, d in BODIES.items()]))
        size += sum(ex.map(T.original, [(all_[i], all_[d], path(i)) for i, d in ARMOUR.items()]))
    print("%d blades, %d textures of Kratos, %d MB, in %s" % (len(BLADES), len(BODIES) + len(ARMOUR), size >> 20, args.out))
