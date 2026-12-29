#!/usr/bin/env python3
"""textures.py - both games' textures from your disc as pictures, and an HD pack made from them (docs/MODS.md).

  python scripts/textures.py extract textures      every texture as a PNG, named by its id
  python scripts/textures.py originals             a mod of the larger ones the disc has itself, for its smaller copies
  python scripts/textures.py upscaler              fetches the upscaler
  python scripts/textures.py hd                    makes mods/HD textures with it
  python scripts/textures.py kratos                makes mods/Kratos and blades with it (kratos_textures.py)

The ids are the runtime's (ps3recomp/libs/video/rsx_tex_replace.h). What this makes comes from the game: it is yours, and
not to be passed on.
"""
import argparse
import concurrent.futures
import functools
import hashlib
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import urllib.request
import zipfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
UPSCALER = os.path.join(ROOT, "upscaler")
EXE = "realesrgan-ncnn-vulkan.exe"
MODEL = "ultrasharp-4x"
ZIP = ("https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip",
       "abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d")
MODELS = "https://raw.githubusercontent.com/upscayl/upscayl/main/resources/models/"
MODEL_SHA = {"ultrasharp-4x.bin": "fb3e279d40d4cddb44db4e684d59e68d0aa39852c8cc14dc3f23ccc7e6eee9c1",
             "ultrasharp-4x.param": "0136ca83686809a8f17f7111f11b951e8db93610e24b7f4137c9ffe4dbc4a806"}
GAMES = {"gow1": "GOW1/exec/gow1.psarc", "gow2": "GOW2/exec/gow2.psarc"}
ARGB, XRGB, DXT1, DXT3, DXT5 = 0x85, 0x9E, 0x86, 0x87, 0x88      # the formats there are; the first two swizzled
GTF = b"\0\0\0\x01\0\0\0\0\0\0\0\x80"                          # in a GTF's header: one texture, the first, its texels at 0x80
TINT = 8              # of 255: how far a colour may be off before it is another one
PAD = 16              # texels of the picture's other side, or its own edge mirrored, around what the upscaler gets
BATCH = 40


def die(msg):
    sys.exit("textures.py: " + msg)


class Psarc:
    """A PSARC archive: its files in blocks of zlib, so any part of one can be read by itself."""

    def __init__(self, path):
        self.f = open(path, "rb")
        magic, _, how, end, size, n, self.block, _ = struct.unpack(">4sI4s5I", self.f.read(32))
        if magic != b"PSAR" or how != b"zlib":
            die("%s is not the archive it should be" % path)
        toc = self.f.read(end - 32)
        self.files = [(struct.unpack_from(">I", toc, i * size + 16)[0], int.from_bytes(toc[i * size + 20:i * size + 25], "big"),
                       int.from_bytes(toc[i * size + 25:i * size + 30], "big")) for i in range(n)]
        wide = 2 if self.block <= 1 << 16 else 3 if self.block <= 1 << 24 else 4
        self.sizes = [int.from_bytes(toc[i:i + wide], "big") for i in range(n * size, len(toc) - wide + 1, wide)]
        self.at = {}                                        # where each block of a file is
        self.names = [""] + self.read(0).decode("latin1").split("\n")

    def read(self, i, start=0, n=None):
        first, size, at = self.files[i]
        n = size - start if n is None else n
        if i not in self.at:
            where = self.at[i] = []
            for k in range((size + self.block - 1) // self.block):
                where.append(at)
                at += self.sizes[first + k] or self.block
        where, out = self.at[i], []
        for k in range(start // self.block, (start + n + self.block - 1) // self.block):
            self.f.seek(where[k])
            whole = min(self.block, size - k * self.block)
            d = self.f.read(self.sizes[first + k] or self.block)
            out.append(d if len(d) == whole else zlib.decompress(d))    # what did not get smaller is as it was
        skip = start % self.block
        return b"".join(out)[skip:skip + n]


OPEN = {}


def archive(path):
    if path not in OPEN:
        OPEN[path] = Psarc(path)
    return OPEN[path]


def level_bytes(fmt, w, h):
    return w * h * 4 if fmt in (ARGB, XRGB) else (w + 3) // 4 * ((h + 3) // 4) * (8 if fmt == DXT1 else 16)


def scan(job):
    """The textures in one file of an archive: [(id, width, height, format, where its texels are)]."""
    game, path, i = job
    d, out, o = archive(path).read(i), [], 0
    while True:
        o = d.find(GTF, o + 1)
        if o < 0:
            return game, path, i, out
        g = o - 8
        if g < 0 or d[g] != 2 or g + 0x80 > len(d):
            continue
        fmt, _, _, _, _, w, h = struct.unpack_from(">4BI2H", d, g + 24)
        fmt &= 0x9F
        if fmt not in (ARGB, XRGB, DXT1, DXT3, DXT5) or not 0 < w <= 4096 or not 0 < h <= 4096:
            continue
        n = level_bytes(fmt, w, h)
        if g + 0x80 + n <= len(d):
            out.append((xxhash.xxh64_intdigest(d[g + 0x80:g + 0x80 + n], fmt << 48 | w << 24 | h), w, h, fmt, g + 0x80))


class Texture:
    """Where one is on the disc, and the games it is in."""

    def __init__(self, w, h, fmt, path, file, at, games):
        self.w, self.h, self.fmt, self.path, self.file, self.at, self.games = w, h, fmt, path, file, at, games

    def picture(self):
        d = archive(self.path).read(self.file, self.at, level_bytes(self.fmt, self.w, self.h))
        if self.fmt in (ARGB, XRGB):
            a = np.frombuffer(d, np.uint8).reshape(-1, 4)[swizzle(self.w, self.h)][..., [1, 2, 3, 0]].copy()
            if self.fmt == XRGB:
                a[..., 3] = 255
            return Image.fromarray(a, "RGBA")
        head = struct.pack("<7I44x", 124, 0x81007, self.h, self.w, len(d), 0, 1) + struct.pack(
            "<2I4s5I", 32, 4, {DXT1: b"DXT1", DXT3: b"DXT3", DXT5: b"DXT5"}[self.fmt], 0, 0, 0, 0, 0)
        return Image.open(io.BytesIO(b"DDS " + head + struct.pack("<5I", 0x1000, 0, 0, 0, 0) + d)).convert("RGBA")


@functools.lru_cache(16)
def swizzle(w, h):
    """Where each texel of a swizzled picture is: the bits of x and y take turns, until the shorter side has no more."""
    x, y = np.zeros(w, np.uint32), np.zeros(h, np.uint32)
    to = 0
    for b in range(12):
        for side, out in ((w, x), (h, y)):
            if 1 << b < side:
                out |= (np.arange(side, dtype=np.uint32) >> b & 1) << to
                to += 1
    return y[:, None] + x[None]


def textures(args, ex):
    """{id: Texture} of all there are."""
    jobs = []
    for game, name in GAMES.items():
        path = os.path.join(args.disc, "USRDIR", name)
        if not os.path.isfile(path):
            die("no %s: is the disc image mounted? Start Athena-R once, or give --disc" % path)
        a = archive(path)
        jobs += [(a.files[i][1], (game, path, i)) for i, n in enumerate(a.names) if n.lower().endswith(".wad_ps3")]
    jobs.sort(reverse=True)         # the largest first, so that none is left alone at the end
    print("reading the disc's %d level files" % len(jobs), flush=True)
    out, t = {}, time.time()
    for n, (game, path, i, found) in enumerate(ex.map(scan, [j for _, j in jobs])):
        for k, w, h, fmt, at in found:
            if k in out:
                out[k].games.add(game)
            else:
                out[k] = Texture(w, h, fmt, path, i, at, {game})
        if time.time() - t > 15:
            t = time.time()
            print("%d of %d" % (n + 1, len(jobs)), flush=True)
    return out


def folder(root, games):
    return os.path.join(root, *([] if len(games) > 1 else games))


def extract_one(job):
    path, t = job
    t.picture().save(path, compress_level=3)


def extract(args):
    with concurrent.futures.ProcessPoolExecutor(args.jobs) as ex:
        jobs = []
        for i, t in textures(args, ex).items():
            if args.only and "%016x" % i not in args.only:
                continue
            d = folder(args.folder, t.games)
            os.makedirs(d, exist_ok=True)
            jobs.append((os.path.join(d, "%016x_%dx%d.png" % (i, t.w, t.h)), t))
        list(ex.map(extract_one, jobs, chunksize=8))
    print("%d textures in %s" % (len(jobs), args.folder))


# ---- the disc's own larger copies ----

def thumb(job):
    """32x32 of its brightness, less the mean, as a vector of length 1; and the length it had."""
    i, t = job
    a = np.asarray(t.picture().convert("L").resize((32, 32), Image.BOX), np.float32)
    a = (a - a.mean()).ravel()
    n = float(np.linalg.norm(a))
    return i, a / (n + 1e-3), n


def same(job):
    """Whether b is a, only larger, with something to see that a has not."""
    a, b = (t.picture() for t in job)
    d = np.asarray(a, np.float32) - np.asarray(b.resize(a.size, Image.BOX), np.float32)
    if np.abs(d[..., :3]).mean() >= 8 or np.abs(d[..., 3]).mean() >= 5:
        return False

    k = max(min(a.size) // 8, 1)                        # one place that is another picture is enough to leave it
    h, w = d.shape[0] // k, d.shape[1] // k

    def place(x):
        return x[:h * k, :w * k].reshape(h, k, w, k, -1).mean((1, 3))

    tint = place(d[..., :3])                            # the same wall with a band of another colour
    tint = np.abs(tint - tint.mean(2, keepdims=True)).max()
    y = b.convert("L")
    return place(np.abs(d)).max() < 20 and tint < TINT and lost(y, b.width // a.width, Image.BICUBIC).mean() > 1


def twins(all_, ex):
    """{id: the id of the same picture, twice as large or more}. God of War II has many of God of War's at half their size,
    and Kratos in his armour twice as large on its title screen."""
    v = [x for x in ex.map(thumb, all_.items(), chunksize=32) if x[2] > 100]
    ids, m = [x[0] for x in v], np.stack([x[1] for x in v])
    w, h = (np.array([getattr(all_[i], k) for i in ids]) for k in "wh")
    pairs = []
    for n, like in enumerate(m @ m.T):
        # the most alike first; of those as good as it, the largest
        k = np.where((like > 0.96) & (w >= 2 * w[n]) & (w * h[n] == h * w[n]) & (((w | h) & 3) == 0))[0]
        pairs += [(ids[n], ids[j]) for j in sorted(k, key=lambda j: (-round(float(like[j]), 2), -w[j]))[:3]]
    out = {}
    for (a, b), yes in zip(pairs, ex.map(same, [(all_[a], all_[b]) for a, b in pairs], chunksize=16)):
        if yes:
            out.setdefault(a, b)
    return out


def coloured(big, small):
    """The large picture in the colours of the small one, which can be a little lighter: all but its detail is the small one's."""
    d = np.asarray(small.convert("RGB"), np.float32) - np.asarray(big.convert("RGB").resize(small.size, Image.BOX), np.float32)
    d = Image.fromarray(np.clip(d * 2 + 128.5, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(min(small.size) / 64))
    d = (np.asarray(d.resize(big.size, Image.BICUBIC), np.float32) - 128) / 2
    im = Image.fromarray(np.clip(np.asarray(big.convert("RGB"), np.float32) + d + 0.5, 0, 255).astype(np.uint8)).convert("RGBA")
    im.putalpha(big.getchannel("A"))
    return im


def original(job):
    small, big, path = job
    return save(coloured(big.picture(), small.picture()), path)


def originals(args):
    with concurrent.futures.ProcessPoolExecutor(args.jobs) as ex:
        all_ = textures(args, ex)
        jobs = []
        for a, b in twins(all_, ex).items():
            d = folder(args.out, all_[a].games)
            os.makedirs(d, exist_ok=True)
            jobs.append((all_[a], all_[b], os.path.join(d, "%016x.dds" % a)))
        size = sum(ex.map(original, jobs, chunksize=4))
    print("%d textures the disc has larger itself, %d MB, in %s" % (len(jobs), size >> 20, args.out))


# ---- the HD pack ----

def lost(y, f, how):
    """What is gone, texel by texel, once the picture was made f times smaller and brought back."""
    q = y.resize((y.width // f, y.height // f), Image.BOX).resize(y.size, how)
    return np.abs(np.asarray(q, np.float32) - np.asarray(y, np.float32))


def fine(rgb, ways):
    """Where the picture has detail of the size of a texel, 0 to 1, at twice its size. An upscaler makes a soft wall
    sharp only from half its size, and there a pattern, an ornament or hair comes back as another one: so by place."""
    y = np.pad(np.asarray(rgb.convert("L")), ((PAD, PAD), (0, 0)), ways[0])
    y = Image.fromarray(np.pad(y, ((0, 0), (PAD, PAD)), ways[1]))
    e = Image.fromarray(np.clip(lost(y, 2, Image.BICUBIC) * 4, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(4))
    e = np.asarray(e.resize((y.width * 2, y.height * 2), Image.BICUBIC), np.float32)[2 * PAD:-2 * PAD, 2 * PAD:-2 * PAD]
    w = np.clip((e / 4 - 2.5) / 3.5, 0, 1)             # of 255: a soft wall is below 2.5, a pattern above 6
    return w * w * (3 - 2 * w)


def detail(rgb, ways):
    """How much smaller the upscaler gets the picture: (1,), (2,), (4,), or (1, 2) for both, put together by fine();
    none for a picture with nothing on it. 4 is only for one made big texel by texel: a soft one brought down to a
    quarter comes back with faces and beams that were never there."""
    y = rgb.convert("L")
    s = float(np.asarray(y, np.float32).std())
    if s < 3:
        return ()
    if min(y.size) >= 128 and lost(y, 4, Image.NEAREST).mean() < 0.02 * s:
        return 4,
    if min(y.size) < 64:
        return 1,
    if lost(y, 2, Image.NEAREST).mean() < 0.02 * s:
        return 2,
    w = fine(rgb, ways).mean()
    return (2,) if w < 0.005 else (1,) if w > 0.97 else (1, 2)


def _to565(c):
    return np.rint(np.clip(c, 0, 255) * (31 / 255, 63 / 255, 31 / 255)).astype(np.int32)


def _from565(q):
    return np.stack([q[..., 0] << 3 | q[..., 0] >> 2, q[..., 1] << 2 | q[..., 1] >> 4, q[..., 2] << 3 | q[..., 2] >> 2], -1)


def _flat_ends(bits):
    """For each value of a channel, the two ends whose colour a third of the way along is nearest to it."""
    v = np.arange(1 << bits)
    v = v << 8 - bits | v >> 2 * bits - 8
    mix = (2 * v[:, None] + v[None]) / 3 + np.abs(v[:, None] - v[None]) * 0.003      # ends far apart only when it pays
    best = np.array([np.abs(mix - c).argmin() for c in range(256)])
    return np.stack([best >> bits, best & (1 << bits) - 1], -1)


def bc1(rgb):
    """The colour blocks of DXT1 and DXT5, with four colours each. Pillow's own are off by up to 6 of 255 where a picture is
    one colour, which shows as a tint."""
    h, w = rgb.shape[:2]
    a = np.pad(rgb, ((0, -h % 4), (0, -w % 4), (0, 0)), "edge").astype(np.float32)
    b = a.reshape(a.shape[0] // 4, 4, a.shape[1] // 4, 4, 3).swapaxes(1, 2).reshape(-1, 16, 3)
    mean = b.mean(1)
    d = b - mean[:, None]
    axis = d[np.arange(len(b)), (d ** 2).sum(2).argmax(1)]              # the line through the block's colours
    cov = np.einsum("nki,nkj->nij", d, d)
    for _ in range(6):
        axis = np.einsum("nij,nj->ni", cov, axis)
        axis /= np.linalg.norm(axis, axis=1, keepdims=True) + 1e-9
    along = np.einsum("nki,ni->nk", d, axis)
    ends = [mean + axis * along.max(1)[:, None], mean + axis * along.min(1)[:, None]]
    best_err = np.full(len(b), np.inf, np.float32)
    best = np.zeros((len(b), 2, 3), np.int32)
    best_i = np.zeros((len(b), 16), np.uint8)
    part = np.array([1, 0, 2 / 3, 1 / 3], np.float32)                   # of the first end, by index

    def trial(q0, q1):
        c0, c1 = _from565(q0).astype(np.float32), _from565(q1).astype(np.float32)
        colours = c0[:, None] * part[None, :, None] + c1[:, None] * (1 - part)[None, :, None]
        far = ((b[:, :, None] - colours[:, None]) ** 2).sum(3)
        i = far.argmin(2).astype(np.uint8)
        err = far.min(2).sum(1)
        better = err < best_err
        best_err[better], best_i[better] = err[better], i[better]
        best[better] = np.stack([q0, q1], 1)[better]
        return i

    r, g = _flat_ends(5), _flat_ends(6)
    c = np.rint(mean).astype(np.int32)
    trial(*(np.stack([r[c[:, 0], k], g[c[:, 1], k], r[c[:, 2], k]], -1) for k in (0, 1)))
    for _ in range(3):
        i = trial(_to565(ends[0]), _to565(ends[1]))
        t = part[i]                                                     # the ends that fit these indices best
        aa, bb, ab = (t * t).sum(1), ((1 - t) ** 2).sum(1), (t * (1 - t)).sum(1)
        det = aa * bb - ab * ab
        x, y = np.einsum("nk,nki->ni", t, b), np.einsum("nk,nki->ni", 1 - t, b)
        ok = det > 1e-3
        det = np.where(ok, det, 1)[:, None]
        ends = [np.where(ok[:, None], (x * bb[:, None] - y * ab[:, None]) / det, ends[0]),
                np.where(ok[:, None], (y * aa[:, None] - x * ab[:, None]) / det, ends[1])]
    v = best[:, :, 0] << 11 | best[:, :, 1] << 5 | best[:, :, 2]
    swap, same = v[:, 0] < v[:, 1], v[:, 0] == v[:, 1]                  # the first is the larger one: four colours, no hole
    v[swap] = v[swap][:, ::-1]
    best_i[swap] ^= 1
    best_i[same] = 0
    out = np.zeros(len(b), np.dtype([("ends", "<u2", 2), ("i", "<u4")]))
    out["ends"] = v
    out["i"] = (best_i.astype(np.uint32) << np.arange(0, 32, 2, dtype=np.uint32)).sum(1)
    return out.tobytes()


def save(im, path):
    """A picture with transparency to a DDS with all its levels: DXT1 if it has none, else DXT5."""
    solid = im.getchannel("A").getextrema()[0] >= 250
    if solid:
        im = im.convert("RGB")
    w, h = im.size
    levels, bw, bh, data = 0, w, h, b""
    while True:
        b = io.BytesIO()
        level = im if not levels else Image.merge(im.mode, [ch.resize((bw, bh), Image.BOX) for ch in im.split()])
        blocks = bc1(np.asarray(level.convert("RGB")))
        if not solid:                               # Pillow's transparency, and these colours after it, block by block
            level.save(b, "DDS", pixel_format="DXT5")
            both = np.frombuffer(b.getvalue(), np.uint8, len(blocks) * 2, 128).reshape(-1, 16).copy()
            both[:, 8:] = np.frombuffer(blocks, np.uint8).reshape(-1, 8)
            blocks = both.tobytes()
        data += blocks
        levels += 1
        if bw == bh == 1:
            break
        bw, bh = max(bw // 2, 1), max(bh // 2, 1)
    head = struct.pack("<7I44x", 124, 0xA1007, h, w, w * h // (2 if solid else 1), 0, levels) + struct.pack(
        "<2I4s5I", 32, 4, b"DXT1" if solid else b"DXT5", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x401008, 0, 0, 0, 0)
    with open(path + ".part", "wb") as o:
        o.write(b"DDS " + head + data)
    os.replace(path + ".part", path)
    return len(data) + 128


def repeats(a, axis):
    """Whether the picture goes on at its other side: the step across the seam is like the steps inside."""
    a = np.moveaxis(a.astype(np.float32), axis, 0)
    return float(np.abs(a[0] - a[-1]).mean()) <= 1.5 * float(np.abs(np.diff(a, axis=0)).mean()) + 1


def sides(a):
    return ["wrap" if repeats(a, k) else "symmetric" for k in (0, 1)]


def prepare(job):
    """The pictures the upscaler gets, brought back to the size of their detail and padded; and which those are."""
    i, t, src = job
    rgb = t.picture().convert("RGB")
    ways = sides(np.asarray(rgb))
    how = detail(rgb, ways)
    for f in how:
        small = np.asarray(rgb.resize((t.w // f, t.h // f), Image.BOX) if f > 1 else rgb)
        small = np.pad(small, ((PAD, PAD), (0, 0), (0, 0)), ways[0])
        small = np.pad(small, ((0, 0), (PAD, PAD), (0, 0)), ways[1])
        Image.fromarray(small).save(os.path.join(src, "%016x_%d.png" % (i, f)))
    return i, how


def again(job):
    """A second pass for a picture of a quarter's detail: the first gave it the size it had, this is for twice that."""
    i, made, src = job
    im = Image.open(os.path.join(made, "%016x_4.png" % i)).convert("RGB")
    im.resize((im.width // 2, im.height // 2), Image.BOX).save(os.path.join(src, "%016x_4.png" % i))


def enlarged(rgb, f, path, times=2):
    """The upscaler's picture at so many times the texture's size, in the game's colours."""
    w, h = rgb.size
    size = w * times, h * times
    im = Image.open(path).convert("RGB")
    # what is around it goes: PAD texels of the picture handed over, w // f of which are the texture
    k = im.width / (w // f + 2 * PAD)
    c = round(PAD * k)
    im = im.crop((c, c, im.width - c, im.height - c)).resize(size, Image.BOX if im.width - 2 * c > size[0] else Image.BICUBIC)
    # Its colours are the game's: what differs once both are as small as what was handed over is taken back out.
    small = (w // f, h // f)
    d = np.asarray(rgb.resize(small, Image.BOX), np.float32) - np.asarray(im.resize(small, Image.BOX), np.float32)
    d = np.stack([np.asarray(Image.fromarray(d[..., n]).resize(size, Image.BICUBIC)) for n in range(3)], -1)
    return np.asarray(im, np.float32) + d


def twice(i, rgb, how, made):
    """The upscaler's pictures of one texture made into one."""
    a = [enlarged(rgb, f, os.path.join(made, "%016x_%d.png" % (i, f))) for f in how]
    if len(a) > 1:
        part = fine(rgb, sides(np.asarray(rgb)))[..., None]
        a[0] = a[0] * part + a[1] * (1 - part)
    return a[0]


def store(a, base, path):
    """Colours, and the transparency of the game's own texture made as large, to a DDS."""
    im = Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8)).convert("RGBA")
    im.putalpha(base.getchannel("A").resize(im.size, Image.BICUBIC))
    return save(im, path)


def finish(job):
    """The upscaler's pictures to a DDS of twice the texture's size, with all its levels."""
    i, t, how, made, path = job
    base = t.picture()
    return store(twice(i, base.convert("RGB"), how, made), base, path)


def upscale(args, src, made):
    r = subprocess.run([os.path.join(args.upscaler, EXE), "-i", src, "-o", made, "-s", "4", "-n", args.model,
                        "-m", os.path.join(args.upscaler, "models"), "-f", "png"], capture_output=True, text=True,
                       creationflags=getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0))
    left = [n for n in os.listdir(src) if not os.path.isfile(os.path.join(made, n))]
    if left:
        die("the upscaler made nothing of %d pictures:\n%s" % (len(left), r.stderr[-800:]))


def hd(args):
    if not os.path.isfile(os.path.join(args.upscaler, EXE)):
        die("no upscaler in %s: python scripts/textures.py upscaler fetches it" % args.upscaler)
    with concurrent.futures.ProcessPoolExecutor(args.jobs) as ex:
        make(args, ex)


def make(args, ex):
    jobs, had, left, larger = [], 0, 0, []
    all_ = textures(args, ex)
    twin = twins(all_, ex)
    for i, t in all_.items():
        d = folder(args.out, t.games)
        path = os.path.join(d, "%016x.dds" % i)
        if args.only and "%016x" % i not in args.only:
            continue
        if max(t.w, t.h) > args.most or min(t.w, t.h) < 32 or (t.w | t.h) & 3:
            left += 1
        elif os.path.isfile(path):
            had += 1
        elif i in twin and not args.limit:
            larger.append((t, all_[twin[i]], path))
            os.makedirs(d, exist_ok=True)
        else:
            jobs.append((t.w * t.h, i, t, path))
            os.makedirs(d, exist_ok=True)
    jobs.sort(key=lambda j: j[1])        # sizes mixed, so that each batch takes as long as the next
    if args.limit:
        jobs = jobs[::max(len(jobs) // args.limit, 1)][:args.limit]
    print("%d textures to make, %d there already, %d left as they are" % (len(jobs), had, left), flush=True)
    if larger:
        list(ex.map(original, larger, chunksize=4))
        print("%d the disc has larger itself: those" % len(larger), flush=True)
    t0, done, total, size, by = time.time(), 0, sum(j[0] for j in jobs), 0, {(): 0, (1,): 0, (2,): 0, (4,): 0, (1, 2): 0}
    for at in range(0, len(jobs), BATCH):
        part = jobs[at:at + BATCH]
        with tempfile.TemporaryDirectory(prefix="athena-hd-") as tmp:
            src, made, src2, made2 = (os.path.join(tmp, n) for n in ("in", "out", "in2", "out2"))
            for d in (src, made, src2, made2):
                os.mkdir(d)
            how = dict(ex.map(prepare, [(j[1], j[2], src) for j in part]))
            if os.listdir(src):
                upscale(args, src, made)
            quarter = [j for j in part if how[j[1]] == (4,)]
            if quarter:
                list(ex.map(again, [(j[1], made, src2) for j in quarter]))
                upscale(args, src2, made2)
            size += sum(ex.map(finish, [(j[1], j[2], how[j[1]], made2 if how[j[1]] == (4,) else made, j[3])
                                        for j in part if how[j[1]]]))
        for k in how.values():
            by[k] += 1
        done += sum(j[0] for j in part)
        t = time.time() - t0
        print("%d of %d, %d MB, %d:%02d, about %d min left" % (min(at + BATCH, len(jobs)), len(jobs), size >> 20, t // 60,
              t % 60, round(t / done * (total - done) / 60)), flush=True)
    print("in %s: from the size they have %d, from half %d, from both by place %d, from a quarter %d; "
          "%d of one colour left as they are" % (
        args.out, by[1,], by[2,], by[1, 2], by[4,], by[()]))


def kratos(args):
    import kratos_textures
    with concurrent.futures.ProcessPoolExecutor(args.jobs) as ex:
        kratos_textures.make(args, textures(args, ex), ex)


def fetch(url, sha):
    print("fetching " + url, flush=True)
    data = urllib.request.urlopen(url).read()
    if hashlib.sha256(data).hexdigest() != sha:
        die("not the file it was: " + url)
    return data


def upscaler(args):
    os.makedirs(os.path.join(args.upscaler, "models"), exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(fetch(*ZIP))) as z:
        for n in (EXE, "vcomp140.dll"):
            with z.open(n) as i, open(os.path.join(args.upscaler, n), "wb") as o:
                shutil.copyfileobj(i, o)
    for n, sha in MODEL_SHA.items():
        with open(os.path.join(args.upscaler, "models", n), "wb") as o:
            o.write(fetch(MODELS + n, sha))
    print("in %s. Real-ESRGAN is BSD-3-Clause; 4x-UltraSharp, by Kim2091, is CC BY-NC-SA 4.0." % args.upscaler)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--disc", default=os.path.join(ROOT, "vfs", "PS3_GAME"), help="the disc's PS3_GAME folder (vfs/PS3_GAME)")
    p.add_argument("--jobs", type=int, default=max((os.cpu_count() or 4) // 2, 1), help="programs at once for the pictures")
    s = p.add_subparsers(dest="cmd", required=True)
    e = s.add_parser("extract", help="every texture as a PNG")
    e.add_argument("folder")
    e.add_argument("--only", nargs="*", help="only these ids")
    e.set_defaults(run=extract)
    e = s.add_parser("originals", help="a mod of the larger copies the disc has itself")
    e.add_argument("--out", default=os.path.join(ROOT, "mods", "Larger originals"))
    e.set_defaults(run=originals)
    e = s.add_parser("hd", help="an HD pack; goes on where it was stopped")
    e.add_argument("--out", default=os.path.join(ROOT, "mods", "HD textures"))
    e.add_argument("--upscaler", default=UPSCALER, help="the folder with %s and models" % EXE)
    e.add_argument("--model", default=MODEL)
    e.add_argument("--most", type=int, default=1024, help="textures with a longer side stay as they are")
    e.add_argument("--limit", type=int, default=0, help="only so many, taken from all sizes: a try")
    e.add_argument("--only", nargs="*", help="only these ids")
    e.set_defaults(run=hd)
    e = s.add_parser("kratos", help="Kratos and his blades, by themselves")
    e.add_argument("--out", default=os.path.join(ROOT, "mods", "Kratos and blades"))
    e.add_argument("--upscaler", default=UPSCALER, help="the folder with %s and models" % EXE)
    e.add_argument("--model", default=MODEL)
    e.set_defaults(run=kratos)
    e = s.add_parser("upscaler", help="fetches the upscaler and its model")
    e.add_argument("--upscaler", default=UPSCALER)
    e.set_defaults(run=upscaler)
    args = p.parse_args()
    if args.cmd != "upscaler":
        load()
    args.run(args)


def load():
    global Image, ImageFilter, np, xxhash
    try:
        import numpy as np
        import xxhash
        from PIL import Image, ImageFilter
    except ImportError as e:
        die("%s is missing: pip install pillow numpy xxhash" % e.name)


if __name__ == "__main__":
    main()
else:
    load()      # a worker
