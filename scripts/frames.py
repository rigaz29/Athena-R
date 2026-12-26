#!/usr/bin/env python3
"""frames.py - numbers and a contact sheet from the frames a run dumped (CELLMARK_DUMP), for `collection.py check`.

    python scripts/frames.py <sheet.bmp> <frame.bmp>...    make a contact sheet
"""
import re
import struct
import sys


def bmp_read(path):
    """(width, height, bytes per pixel, top-down rows of B,G,R[,A] bytes) of a
    24- or 32-bit BMP."""
    with open(path, "rb") as f:
        d = f.read()
    off = struct.unpack_from("<I", d, 10)[0]
    w, h = struct.unpack_from("<ii", d, 18)
    bypp = struct.unpack_from("<H", d, 28)[0] // 8
    stride = (w * bypp + 3) & ~3
    rows = []
    for y in range(abs(h)):
        fy = abs(h) - 1 - y if h > 0 else y          # positive height: stored bottom-up
        rows.append(d[off + fy * stride: off + fy * stride + w * bypp])
    return w, abs(h), bypp, rows


def frame_stats(path, step=4):
    """Mean luminance, share of near-black pixels (< 8) and median luminance,
    over every step-th pixel of every step-th row."""
    w, h, bypp, rows = bmp_read(path)
    lum = []
    for y in range(0, h, step):
        r = rows[y]
        for x in range(0, w * bypp, step * bypp):
            lum.append((114 * r[x] + 587 * r[x + 1] + 299 * r[x + 2]) // 1000)
    lum.sort()
    n = len(lum)
    return {"mean": sum(lum) / n, "black": sum(1 for v in lum if v < 8) / n, "p50": lum[n // 2]}


def contact_sheet(paths, out, cols=4, scale=4):
    """Nearest-neighbour thumbnails of the frames, in reading order, as one BMP."""
    w, h, _, _ = bmp_read(paths[0])
    tw, th = w // scale, h // scale
    nrows = (len(paths) + cols - 1) // cols
    sw, sh = tw * cols, th * nrows
    sheet = [bytearray(sw * 3) for _ in range(sh)]
    for i, p in enumerate(paths):
        fw, fh, bypp, rows = bmp_read(p)
        ox, oy = (i % cols) * tw, (i // cols) * th
        for y in range(th):
            src = rows[min(fh - 1, y * scale)]
            dst = sheet[oy + y]
            for x in range(tw):
                s = min(fw - 1, x * scale) * bypp
                dst[(ox + x) * 3:(ox + x) * 3 + 3] = src[s:s + 3]
    stride = (sw * 3 + 3) & ~3
    with open(out, "wb") as f:
        f.write(b"BM" + struct.pack("<IHHI", 54 + stride * sh, 0, 0, 54))
        f.write(struct.pack("<IiiHHIIiiII", 40, sw, sh, 1, 24, 0, stride * sh, 2835, 2835, 0, 0))
        pad = bytes(stride - sw * 3)
        for y in range(sh - 1, -1, -1):
            f.write(sheet[y] + pad)


def flip_rates(log, start_s, end_s):
    """Flips per second in each 10 s window of [start_s, end_s), from the
    GCM_FLIPCOUNT=1 lines ("[flip] <n> at <ms> ms")."""
    pts = [(int(n), int(t)) for n, t in re.findall(r"\[flip\] (\d+) at (\d+) ms",
                                                   open(log, encoding="utf-8", errors="replace").read())]
    rates = []
    for w0 in range(start_s, end_s, 10):
        sel = [p for p in pts if w0 * 1000 <= p[1] < (w0 + 10) * 1000]
        if len(sel) >= 2 and sel[-1][1] > sel[0][1]:
            rates.append(1000.0 * (sel[-1][0] - sel[0][0]) / (sel[-1][1] - sel[0][1]))
    return rates


def median(v):
    v = sorted(v)
    return v[len(v) // 2] if v else 0.0


if __name__ == "__main__":
    contact_sheet(sys.argv[2:], sys.argv[1])
