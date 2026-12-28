#!/usr/bin/env python3
"""update_pkg.py - the files of a PS3 update's .pkg, for the Kit (scripts/kit.py) and `athena.py setup`.

The key that opens every retail .pkg is not here, nor in a release: it is read from the player's own RPCS3, which installs
such files with it, and known by its SHA-256. It is never stored or shown. The AES is Windows' own.
"""
import ctypes
import hashlib
import mmap
import os
import struct

KEY_SHA256 = "9f59799419060804ae46982ba023f56c897206b951daeb507b8dcb384e597b5f"


def find_key(rpcs3):
    """The key's 16 bytes in rpcs3.exe, or None. A compiler puts such a table at a multiple of 16 or, less often, of 4."""
    sha, want = hashlib.sha256, bytes.fromhex(KEY_SHA256)
    with open(rpcs3, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        for start, step in ((0, 16), (8, 16), (4, 8)):
            for i in range(start, len(m) - 15, step):
                if sha(m[i:i + 16]).digest() == want:
                    return m[i:i + 16]
    return None


class Aes:
    """AES-128, one block at a time (ECB), by bcrypt.dll."""
    def __init__(self, key):
        self.b = b = ctypes.WinDLL("bcrypt")
        self.alg, self.key = ctypes.c_void_p(), ctypes.c_void_p()
        mode = ctypes.create_unicode_buffer("ChainingModeECB")
        if b.BCryptOpenAlgorithmProvider(ctypes.byref(self.alg), ctypes.c_wchar_p("AES"), None, 0) \
                or b.BCryptSetProperty(self.alg, ctypes.c_wchar_p("ChainingMode"), mode, ctypes.sizeof(mode), 0) \
                or b.BCryptGenerateSymmetricKey(self.alg, ctypes.byref(self.key), None, 0, key, len(key), 0):
            raise OSError("Windows' AES could not be set up")

    def encrypt(self, data):
        out, n = ctypes.create_string_buffer(len(data)), ctypes.c_ulong()
        if self.b.BCryptEncrypt(self.key, data, len(data), None, None, 0, out, len(data), ctypes.byref(n), 0) or n.value != len(data):
            raise OSError("Windows' AES failed")
        return out.raw


def unpack(path, out, key):
    """Every file of the .pkg into the folder out. ValueError if it is not whole, or not opened by this key."""
    aes, size = Aes(key), os.path.getsize(path)
    with open(path, "rb") as f:
        h = f.read(0x80)
        count, = struct.unpack_from(">I", h, 0x14)
        at, length = struct.unpack_from(">QQ", h, 0x20)
        first = int.from_bytes(h[0x70:0x80], "big")
        if at + length > size or count > 100000:
            raise ValueError("the .pkg is not whole")

        def read(off, n):
            """n bytes of its contents, which are under a keystream: the encrypted number of each 16 bytes."""
            b = off // 16
            blocks = (off + n + 15) // 16 - b
            f.seek(at + b * 16)
            data = f.read(blocks * 16).ljust(blocks * 16, b"\0")
            stream = aes.encrypt(b"".join(((first + i) & ((1 << 128) - 1)).to_bytes(16, "big") for i in range(b, b + blocks)))
            plain = (int.from_bytes(data, "big") ^ int.from_bytes(stream, "big")).to_bytes(len(data), "big")
            return plain[off - b * 16:off - b * 16 + n]

        table = read(0, count * 32)
        for i in range(count):
            name_at, name_len, off, n, flags = struct.unpack_from(">IIQQI", table, i * 32)
            if name_len > 1024 or off + n > length or name_at + name_len > length:
                raise ValueError("the .pkg is not one of a PS3 game, or not whole")
            try:
                parts = read(name_at, name_len).decode("ascii").split("/")
            except UnicodeDecodeError:
                raise ValueError("the .pkg is not one of a PS3 game, or not whole")
            if any(p in ("", ".", "..") or any(c in p for c in '\\:*?"<>|\0') for p in parts):
                raise ValueError("a file in the .pkg has a name that Windows cannot take")
            to = os.path.join(out, *parts)
            if flags & 0xFF in (4, 18):   # a folder
                os.makedirs(to, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(to), exist_ok=True)
            with open(to, "wb") as o:
                for a in range(0, n, 1 << 22):
                    o.write(read(off + a, min(1 << 22, n - a)))
