#!/usr/bin/env python3
"""athena.py - one entry point for the God of War Collection port pipeline (BCUS98229 with its update 1.01).

    python scripts/athena.py doctor               check tools, submodule and game files
    python scripts/athena.py setup [--iso FILE] [--pkg FILE]
                                                      mount the disc image, install the update into gamedata/
    python scripts/athena.py decrypt              the update's three SELFs -> gamedata/elf/ (with RPCS3)
    python scripts/athena.py analyze              loader, SPU images, HLE coverage -> analysis/<program>/
    python scripts/athena.py lift                 PPU -> C++ in recompiled/<program>/, SPU in spu/
    python scripts/athena.py build                configure + build with clang-cl -> build/
    python scripts/athena.py run menu|gow1|gow2   start the port, log to logs/
    python scripts/athena.py check gow1|gow2      boot to the first fight, compare with a baseline

The programs come from the update 1.01, the data from the disc: EBOOT.BIN is the menu that picks a game, GOW1.self is God
of War and GOW2.self is God of War II, all linked at 0x10000. Each becomes a DLL of its own, and the one exe loads the DLL
of the program it is to run.

The disc image and the update are only read. Everything made from the game (vfs/, gamedata/, analysis/, recompiled/, spu/,
build/, logs/) is git-ignored and must stay on your machine.

Needs Python 3.10+ with ps3recomp/requirements.txt installed.
"""
import argparse
import ctypes
import datetime
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PS3RECOMP = os.path.join(ROOT, "ps3recomp")
TOOLS = os.path.join(PS3RECOMP, "tools")
LOCAL = os.path.join(ROOT, "local.json")
# Where what is made from the game goes, and the decrypted programs: this tree's folders, unless a variable says another.
WORK = os.path.abspath(os.environ.get("ATHENA_WORK") or ROOT)
ANALYSIS = os.path.join(WORK, "analysis")
RECOMPILED = os.path.join(WORK, "recompiled")
SPU = os.path.join(WORK, "spu")
BUILD = os.path.join(ROOT, os.environ.get("ATHENA_BUILD_DIR") or "build")
VFS_GAME = os.path.join(ROOT, "vfs", "PS3_GAME")
ELFS = os.path.abspath(os.environ.get("ATHENA_ELF_DIR") or os.path.join(ROOT, "gamedata", "elf"))
DISC_TXT = os.path.join(ROOT, "gamedata", "disc.txt")
HDD0 = os.path.join(ROOT, "gamedata", "dev_hdd0")
LOGS = os.path.join(ROOT, "logs")
EXE = "Athena-R.exe"

TITLE_ID = "BCUS98229"
APP_VER = "01.01"            # the update's; the disc's own is 01.00
UPDATE_PKG = (40854544, "ccbe868635fc3f53c5f54e36ef6edd4d1b8a6f915a7a065ac268cb309591ea31")   # its .pkg
UPDATE = os.path.join(HDD0, "game", TITLE_ID)   # where a PS3 installs it, and where the programs look for themselves
# The disc's archives: their size, and the SHA-256 of their first and last 64 KB. Whole, they are 13 GB to read.
DATA = {
    "GOW1/exec/gow1.psarc": (5993028950, "6a477ec8eb47f3b80cdc0a9cc44db3e2957dcd984aa3c999aba0c2f4846ab814"),
    "GOW2/exec/gow2.psarc": (6671429092, "ce0cd6fa7f82904ae658b35de05d4854c52ec32cce6a61d6b6d19e1af3e5a806"),
}
# The update's programs. A SELF that is not the one named here lifts to other addresses, so every hook and patch would be
# wrong for it: `self` and `elf` are the SHA-256 of the file in the update and of what RPCS3 decrypts it to.
# pm: where the raw Wws_Job policy module is (see lift_policy_module).
PROGRAMS = {
    "menu": {"file": "EBOOT.BIN", "name": "the game picker", "pm": 0x19EA80,
             "self": "a9776af547e7075a2a730cbb72c466187bade75608759380214dd1d439f70c45",
             "elf": "30807e96a47982d4a8af149ebe81ffca5e252abffac6e6c866a9208bdd0ed264"},
    "gow1": {"file": "GOW1.self", "name": "God of War", "pm": 0x4BC700,
             "self": "ae7b8bf42f8c17571f73203772b308ce3fba42d2f5f279e67251e9e7e2e0de4a",
             "elf": "9c3a4171181122bfd551b6d6d92912d24a63177169c66bf8ef50ad902b239533"},
    "gow2": {"file": "GOW2.self", "name": "God of War II", "pm": 0x4FEE00,
             "self": "264ba017444d1b60ec9d780ffd41a9291287a97f235d9cdd015aa497ce94a38e",
             "elf": "7d34cfbd92f35f8818e8e728cc74a9b663ba3b391911ff8666e7f9f24644e91e"},
}
# GOW1.self and GOW2.self have a free license: the key that opens them is the one the menu hands to
# sceNpDrmProcessExitSpawn2 when it starts them. This is where it keeps it. The key itself is read from the player's own
# copy each time, given to RPCS3 on its standard input, and never stored or shown.
MENU_KEY_AT = 0x1833E0
EXIT_SPAWN = 0x4F520000     # port/stubs.cpp
DXC_DLLS = ("dxcompiler.dll", "dxil.dll")
FSR_DLLS = ("amd_fidelityfx_loader_dx12.dll", "amd_fidelityfx_upscaler_dx12.dll")   # libs/video/rsx_fsr3.cpp
# This Python, for the tools: in UTF-8 mode if this one is. They write files that hold paths, read back here.
PY = [sys.executable] + (["-X", "utf8"] if sys.flags.utf8_mode else [])


def say(msg):
    print(msg, flush=True)


LAST_ERROR = []   # what kit.py tells the launcher


def die(msg):
    LAST_ERROR[:] = [msg]
    say("error: " + msg)
    sys.exit(1)


def shown(path):
    """For a message: relative to this tree, or as it is outside it (it can be on another drive)."""
    return os.path.relpath(path, ROOT) if os.path.isabs(path) and path.startswith(ROOT + os.sep) else path


def run(cmd, **kw):
    say("> " + " ".join(map(shown, cmd[:6])) + (" ..." if len(cmd) > 6 else ""))
    return subprocess.run(cmd, **kw).returncode


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def load_local():
    if os.path.exists(LOCAL):
        with open(LOCAL, encoding="utf-8") as f:
            return json.load(f)
    return {}


def save_local(**kw):
    d = load_local()
    d.update(kw)
    with open(LOCAL, "w", encoding="utf-8", newline="\n") as f:
        json.dump(d, f, indent=1)


def parse_sfo(path):
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != b"\0PSF":
        return {}
    keys, data, n = struct.unpack_from("<III", b, 8)
    out = {}
    for i in range(n):
        ko, fmt, ln, _, off = struct.unpack_from("<HHIII", b, 20 + 16 * i)
        k = b[keys + ko:b.index(b"\0", keys + ko)].decode()
        v = b[data + off:data + off + ln]
        out[k] = struct.unpack("<I", v)[0] if fmt == 0x404 else v.rstrip(b"\0").decode("utf-8", "replace")
    return out


def programs(names):
    return list(names) if names else list(PROGRAMS)


def elf_path(prog):
    return os.path.join(ELFS, prog + ".elf")


def need_elf(prog):
    p = elf_path(prog)
    if not os.path.isfile(p):
        die("no %s: run `setup` and `decrypt` first" % shown(p))
    return p


def code_end(elf):
    """Where the last executable section ends: the rest of the R-X segment is read-only data and SPU images."""
    with open(elf, "rb") as f:
        b = f.read()
    shoff, = struct.unpack_from(">Q", b, 40)
    shnum, = struct.unpack_from(">H", b, 60)
    end = 0
    for i in range(shnum):
        _, _, flags, addr, _, size = struct.unpack_from(">IIQQQQ", b, shoff + 64 * i)
        if flags & 4:
            end = max(end, addr + size)
    return end


# ---------------------------------------------------------------------------
# the toolchain
# ---------------------------------------------------------------------------

def beside(*parts):
    return os.path.join(os.path.dirname(ROOT), *parts)


def toolchain_env():
    """MSVC's environment (vcvars), plus a clang-cl that may live outside it: local.json's "llvm_bin" or ../llvm/bin."""
    sys.path.insert(0, TOOLS)
    from msvc_env import environ
    env = {k.upper(): v for k, v in environ().items()}
    for cand in (load_local().get("llvm_bin"), beside("llvm", "bin")):
        if cand and os.path.isfile(os.path.join(cand, "clang-cl.exe")):
            env["PATH"] = cand + os.pathsep + env.get("PATH", "")
            break
    return env


def find_ffmpeg():
    """A shared FFmpeg build (headers and DLLs): local.json's "ffmpeg_dir", or the one folder under ../ffmpeg."""
    cands = [load_local().get("ffmpeg_dir")]
    if os.path.isdir(beside("ffmpeg")):
        cands += [beside("ffmpeg", d) for d in sorted(os.listdir(beside("ffmpeg")))]
    return next((c for c in cands if c and os.path.isfile(os.path.join(c, "include", "libavcodec", "avcodec.h"))), None)


def find_dxc():
    cands = [load_local().get("dxc_dir")]
    kits = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Windows Kits", "10", "bin")
    if os.path.isdir(kits):
        cands += [os.path.join(kits, d, "x64") for d in sorted(os.listdir(kits), reverse=True)]
    return next((c for c in cands if c and all(os.path.isfile(os.path.join(c, f)) for f in DXC_DLLS)), None)


def find_fsr():
    """AMD's signed FSR DLLs: local.json's "fsr_dir", or an FSR SDK unpacked under ../fsr-sdk."""
    cands = [load_local().get("fsr_dir")]
    if os.path.isdir(beside("fsr-sdk")):
        cands += [beside("fsr-sdk", d, "Kits", "FidelityFX", "signedbin") for d in sorted(os.listdir(beside("fsr-sdk")), reverse=True)]
    return next((c for c in cands if c and all(os.path.isfile(os.path.join(c, f)) for f in FSR_DLLS)), None)


def find_sdl3():
    base = load_local().get("sdl3_dir")
    cands = [base] if base else []
    if os.path.isdir(beside("sdl3")):
        for v in sorted(os.listdir(beside("sdl3")), reverse=True):
            cands.append(beside("sdl3", v, "SDL3-" + v))
    return next((c for c in cands if os.path.isfile(os.path.join(c, "include", "SDL3", "SDL_gamepad.h"))), None)


def find_rpcs3():
    cands = [load_local().get("rpcs3"), os.environ.get("RPCS3"), r"C:\Data\PS3\rpcs3\rpcs3.exe", shutil.which("rpcs3")]
    return next((c for c in cands if c and os.path.isfile(c)), None)


class MemoryStatus(ctypes.Structure):
    _fields_ = [("n", ctypes.c_uint32), ("load", ctypes.c_uint32)] + [
        (k, ctypes.c_uint64) for k in ("total", "free", "tp", "fp", "tv", "fv", "ev")]


def free_mb():
    """The memory a new process can have: the free, or what Windows can still promise (fp, the page file with it), which
    runs out first on some PCs."""
    m = MemoryStatus()
    m.n = ctypes.sizeof(m)
    return min(m.free, m.fp) >> 20 if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)) else 2048


def free_jobs(mb_each, want=None):
    """Parallel jobs the free memory has room for, at most the CPUs."""
    n = int(want) if want else (os.cpu_count() or 4)
    return min(n, max(1, int(free_mb() * 0.85 / mb_each)))


# ---------------------------------------------------------------------------
# the disc
# ---------------------------------------------------------------------------

def powershell(script):
    p = subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", script], capture_output=True, text=True)
    return p.returncode, p.stdout.strip(), p.stderr.strip()


def find_beside(what, ending):
    c = load_local().get(what)
    if c and os.path.isfile(c):
        return c
    d = beside("iso")
    if os.path.isdir(d):
        for f in sorted(os.listdir(d)):
            if f.lower().endswith(ending) and (what == "iso" or TITLE_ID in f):
                return os.path.join(d, f)
    return None


def mount(iso):
    """The image's drive, mounted read-only if it is not yet (Windows forgets it at a restart)."""
    q = iso.replace("'", "''")
    rc, out, err = powershell(
        "$ErrorActionPreference='Stop'; $p='%s'; if (-not (Get-DiskImage -ImagePath $p).Attached) "
        "{ Mount-DiskImage -ImagePath $p -Access ReadOnly | Out-Null }; "
        "for ($i = 0; $i -lt 20; $i++) { $l = (Get-DiskImage -ImagePath $p | Get-Volume).DriveLetter; if ($l) { break }; "
        "Start-Sleep -Milliseconds 250 }; $l" % q)   # the letter is not always told at the first asking
    if rc or not re.fullmatch(r"[A-Z]", out):
        die("could not mount %s: %s" % (iso, err or out))
    return out + ":\\"


def link_disc(drive):
    """vfs/PS3_GAME, a junction to the disc's. The drive's letter may be another one after a restart."""
    target = os.path.join(drive, "PS3_GAME")
    if not os.path.isfile(os.path.join(target, "PARAM.SFO")):
        die("%s has no PS3_GAME" % drive)
    if os.path.lexists(VFS_GAME):
        try:
            if os.path.normcase(os.readlink(VFS_GAME).replace("\\\\?\\", "")) == os.path.normcase(target):
                return
        except OSError:
            die("%s is not a link; move it away" % VFS_GAME)
        os.rmdir(VFS_GAME)   # the junction alone
    os.makedirs(os.path.dirname(VFS_GAME), exist_ok=True)
    p = subprocess.run(["cmd", "/c", "mklink", "/J", VFS_GAME, target], capture_output=True, text=True)
    if p.returncode:
        die("mklink /J: " + (p.stderr or p.stdout).strip())
    say("linked vfs/PS3_GAME -> " + target)


def disc():
    """The game's folder, with the image mounted and linked."""
    folder = load_local().get("game_dir")
    if folder:
        link_disc(folder)
    else:
        iso = find_beside("iso", ".iso")
        if not iso:
            die("no disc image: run `setup --iso FILE`")
        link_disc(mount(iso))
    # for the launcher (port/session.cpp), which mounts the image again after a restart
    os.makedirs(os.path.dirname(DISC_TXT), exist_ok=True)
    with open(DISC_TXT, "w", encoding="utf-8", newline="\n") as f:
        f.write((folder or os.path.abspath(iso)) + "\n")
    return VFS_GAME


def update_ready(folder=None):
    """The update is in this folder (default: where the port has it) with the three programs named above."""
    folder = folder or UPDATE
    try:
        return parse_sfo(os.path.join(folder, "PARAM.SFO")).get("APP_VER") == APP_VER and \
            all(sha256(os.path.join(folder, "USRDIR", p["file"])) == p["self"] for p in PROGRAMS.values())
    except OSError:
        return False


def update_in(path):
    """path, if it is the update's .pkg or a folder it is installed in; None if not."""
    if os.path.isdir(path):
        return path if update_ready(path) else None
    try:
        return path if os.path.getsize(path) == UPDATE_PKG[0] and sha256(path) == UPDATE_PKG[1] else None
    except OSError:
        return None


def install_update(pkg, rpcs3):
    """The update's files into gamedata/dev_hdd0/game/BCUS98229, as a PS3 installs them. From a folder where it is installed
    already (RPCS3's dev_hdd0/game/BCUS98229), or from its .pkg, which this opens with what it finds in rpcs3.exe."""
    import update_pkg
    if not update_in(pkg):
        die("%s is not the update %s of %s" % (pkg, APP_VER, TITLE_ID))
    stage = UPDATE + ".new"
    shutil.rmtree(stage, ignore_errors=True)
    if os.path.isdir(pkg):
        shutil.copytree(pkg, stage)
    else:
        key = update_pkg.find_key(rpcs3) if rpcs3 else None
        if not key:
            die("This RPCS3 does not open the .pkg here. Install the .pkg in RPCS3 (File, Install Packages) and try again" if rpcs3 else
                "RPCS3 is needed to open the update's .pkg: `setup --rpcs3 <rpcs3.exe>`")
        try:
            update_pkg.unpack(pkg, stage, key)
        except (OSError, ValueError) as e:
            die("The update could not be unpacked: %s" % e)
    if not update_ready(stage):
        shutil.rmtree(stage, ignore_errors=True)
        die("The update did not unpack to the files expected")
    shutil.rmtree(UPDATE, ignore_errors=True)
    os.replace(stage, UPDATE)
    say("update %s -> %s" % (APP_VER, shown(UPDATE)))


def cmd_setup(args):
    for path in (args.iso, args.pkg):
        if path and not os.path.exists(path):
            die("no such file: " + path)
    if args.iso:
        save_local(iso=os.path.abspath(args.iso), game_dir=None)
    elif args.game_dir:   # a folder that holds PS3_GAME, the image copied out
        save_local(game_dir=os.path.abspath(args.game_dir), iso=None)
    if args.pkg:
        save_local(pkg=os.path.abspath(args.pkg))
    if args.rpcs3:
        save_local(rpcs3=os.path.abspath(args.rpcs3))
    disc()
    s = parse_sfo(os.path.join(VFS_GAME, "PARAM.SFO"))
    say("%s %s, disc version %s" % (s.get("TITLE_ID"), s.get("TITLE"), s.get("VERSION")))
    if s.get("TITLE_ID") != TITLE_ID:
        die("this port is written against " + TITLE_ID)
    os.makedirs(os.path.join(HDD0, "home", "00000001", "savedata"), exist_ok=True)
    pkg = args.pkg or (None if os.path.isdir(UPDATE) else find_beside("pkg", ".pkg"))
    if pkg:
        install_update(pkg, find_rpcs3())
    elif not os.path.isdir(UPDATE):
        die("the update %s is needed too: `setup --pkg FILE`, or the folder it is installed in" % APP_VER)
    return 0


def cmd_decrypt(args):
    rpcs3 = find_rpcs3()
    if not rpcs3:
        die("no RPCS3: `setup --rpcs3 <rpcs3.exe>`")
    decrypt(rpcs3, UPDATE, os.path.join(ROOT, "gamedata", "decrypt"), programs(args.programs))
    return 0


def decrypted(prog):
    return os.path.isfile(elf_path(prog)) and sha256(elf_path(prog)) == PROGRAMS[prog]["elf"]


def menu_key():
    with open(elf_path("menu"), "rb") as f:
        f.seek(MENU_KEY_AT - 0x10000)
        return f.read(16)


def decrypt(rpcs3, update, work, names):
    """RPCS3 --decrypt on copies, with a configuration folder of its own, so neither the update nor the player's RPCS3 is
    written to. The folder must not be under %TEMP%: RPCS3 does not start with one there. It ends with exit code 0
    when it decrypted nothing, so what counts is the ELF."""
    if set(names) - {"menu"} and "menu" not in names and not decrypted("menu"):
        names = ["menu"] + names   # it has the key of the others
    shutil.rmtree(work, ignore_errors=True)
    config = os.path.join(work, "rpcs3")
    os.makedirs(config)
    os.makedirs(ELFS, exist_ok=True)
    env = dict(os.environ, RPCS3_CONFIG_DIR=config + os.sep)
    try:
        for prog in names:
            p = PROGRAMS[prog]
            if decrypted(prog):
                say("%s: decrypted already" % prog)
                continue
            src = os.path.join(work, prog + ".self")
            theirs = os.path.join(update, "USRDIR", p["file"])
            if not os.path.isfile(theirs):
                die("USRDIR/%s is not in the update" % p["file"])
            shutil.copyfile(theirs, src)
            if sha256(src) != p["self"]:
                die("%s is not the one of %s %s" % (p["file"], TITLE_ID, APP_VER))
            key = b"" if prog == "menu" else menu_key().hex().upper().encode() + b"\n"
            try:
                rc = subprocess.run([rpcs3, "--decrypt", src], env=env, cwd=config, input=key,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60,
                                    creationflags=0x08000000).returncode & 0xFFFFFFFF
            except (subprocess.TimeoutExpired, OSError) as e:
                say("rpcs3: %s" % type(e).__name__)
                rc = -1
            if rc == 0xC0000135:
                die("RPCS3 needs the Microsoft Visual C++ Redistributable (x64). Install it and try again")
            made = os.path.join(work, prog + ".elf")
            if not os.path.isfile(made):
                die("RPCS3 did not decrypt %s (exit 0x%X)" % (p["file"], rc & 0xFFFFFFFF))
            if sha256(made) != p["elf"]:
                die("%s decrypted to something else than expected" % p["file"])
            os.replace(made, elf_path(prog))
            say("%s: %s -> %s" % (prog, p["file"], shown(elf_path(prog))))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def ends(path):
    """(size, SHA-256 of the first and the last 64 KB)"""
    n = os.path.getsize(path)
    with open(path, "rb") as f:
        h = hashlib.sha256(f.read(65536))
        f.seek(max(0, n - 65536))
        h.update(f.read(65536))
    return n, h.hexdigest()


# ---------------------------------------------------------------------------
# doctor
# ---------------------------------------------------------------------------

def cmd_doctor(args):
    ok = True

    def check(label, good, detail=""):
        nonlocal ok
        ok &= bool(good)
        say("  [%s] %-22s %s" % ("ok" if good else "!!", label, detail))

    say("tools")
    check("python >= 3.10", sys.version_info >= (3, 10), sys.version.split()[0])
    try:
        import capstone
        check("requirements", True, "capstone " + capstone.__version__)
    except ImportError:
        check("requirements", False, "pip install -r ps3recomp/requirements.txt")
    for exe in ("git", "cmake", "ninja"):
        check(exe, shutil.which(exe), shutil.which(exe) or "not on PATH")
    env = toolchain_env()
    clang = shutil.which("clang-cl", path=env.get("PATH"))
    check("clang-cl", clang, clang or "extract a portable LLVM to ../llvm")
    check("MSVC environment", env.get("INCLUDE"), "found" if env.get("INCLUDE") else "install VS Build Tools with C++")
    for name, found in (("DXC", find_dxc()), ("FFmpeg", find_ffmpeg()), ("SDL3", find_sdl3()), ("FSR SDK", find_fsr()),
                        ("RPCS3", find_rpcs3())):
        check(name, found, found or "not found")
    branch = subprocess.run(["git", "-C", PS3RECOMP, "log", "-1", "--format=%h %cs %D"], capture_output=True, text=True)
    check("ps3recomp", branch.returncode == 0, branch.stdout.strip())
    free = shutil.disk_usage(ROOT).free >> 30
    check("free disk space", free >= 10, "%d GB" % free)

    say("game")
    try:
        game = disc()
    except SystemExit:
        game = None
    sfo = parse_sfo(os.path.join(game, "PARAM.SFO")) if game else {}
    check("disc", sfo.get("TITLE_ID") == TITLE_ID, "%s, version %s" % (sfo.get("TITLE_ID"), sfo.get("VERSION")))
    for name, want in DATA.items():
        f = os.path.join(game or "", "USRDIR", *name.split("/"))
        check(name.split("/")[-1], os.path.isfile(f) and ends(f) == want, "%.1f GB" % (want[0] / 1e9))
    sfo = os.path.join(UPDATE, "PARAM.SFO")
    sfo = parse_sfo(sfo) if os.path.isfile(sfo) else {}
    check("update", sfo.get("APP_VER") == APP_VER, sfo.get("APP_VER") or "run `setup --pkg FILE`")
    for prog, p in PROGRAMS.items():
        f = os.path.join(UPDATE, "USRDIR", p["file"])
        check(p["file"], os.path.isfile(f) and sha256(f) == p["self"], p["name"])
        e = elf_path(prog)
        check(prog + ".elf", os.path.isfile(e) and sha256(e) == p["elf"], "decrypted" if os.path.isfile(e) else "run `decrypt`")
    say("all good" if ok else "something is missing, see [!!]")
    return 0 if ok else 1


# ---------------------------------------------------------------------------
# analyze and lift
# ---------------------------------------------------------------------------

def analyze(prog):
    """The program's functions and imports, which the lift reads."""
    elf, out = need_elf(prog), os.path.join(ANALYSIS, prog)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    with open(os.path.join(out, "analyze.log"), "w") as log:
        if run(PY + [os.path.join(TOOLS, "ppu_loader.py"), elf, "-o", out], stdout=log, stderr=subprocess.STDOUT):
            die("ppu_loader failed: " + log.name)
    return elf, out


def cmd_analyze(args):
    for prog in programs(args.programs):
        elf, out = analyze(prog)
        with open(os.path.join(out, "analyze.log"), "a") as log:
            if run(PY + [os.path.join(TOOLS, "extract_spu_images.py"), elf, "--output", os.path.join(out, "spu")],
                   stdout=log, stderr=subprocess.STDOUT):
                die("extract_spu_images failed: " + log.name)
        report = os.path.join(out, "hle_coverage.txt")
        with open(report, "w") as f:
            run(PY + [os.path.join(ROOT, "tools", "hle_coverage.py"), "--imports",
                 os.path.join(out, prog + ".imports.json")], stdout=f, stderr=subprocess.STDOUT)
        with open(report) as f:
            say("%s: %s" % (prog, f.readline().strip()))
    return 0


# The Wws_Job SPURS workload's policy module, which streams the sound system's (SCREAM) job code: a raw SPU image, no ELF
# header, the same bytes in all three programs. The runtime finds a workload's lifted policy module by an FNV-1a-64 of
# exactly the bytes the game registers.
PM_SIZE = 0x2D00
PM_FNV = 0xCEDB9A67A0C3A305
PM_BASE = 0xA00              # policy modules load and enter at LS 0xA00
PM_IMAGE_ID = 0x57575350
JOB_CODE_LS = 0x4000         # where it streams a job's code


def fnv1a64(data):
    h = 1469598103934665603
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def policy_module(prog):
    with open(need_elf(prog), "rb") as f:
        f.seek(PROGRAMS[prog]["pm"] - 0x10000)
        return f.read(PM_SIZE)


def lift_policy_module():
    pms = {prog: policy_module(prog) for prog in PROGRAMS}
    if len(set(pms.values())) != 1:
        die("the three programs' policy modules differ")
    pm = pms["menu"]
    if fnv1a64(pm) != PM_FNV:
        die("the policy module is not the one expected")
    out = os.path.join(SPU, "wwspm")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    os.makedirs(ANALYSIS, exist_ok=True)
    raw, elf = os.path.join(ANALYSIS, "wwsjob_pm.bin"), os.path.join(ANALYSIS, "wwsjob_pm.elf")
    with open(raw, "wb") as f:
        f.write(pm)
    if run(PY + [os.path.join(TOOLS, "wrap_spu_elf.py"), raw, "--out", elf, "--base", hex(PM_BASE),
            "--entry", hex(PM_BASE)], stdout=subprocess.DEVNULL):
        die("wrap_spu_elf failed")
    if run(PY + [os.path.join(TOOLS, "spu_lifter.py"), elf, "--auto-functions", elf, "--symbol-prefix",
            "wwspm_", "--merge-chunks", "-o", out], stdout=subprocess.DEVNULL):
        die("spu_lifter failed on the policy module")
    sys.path.insert(0, TOOLS)
    from build_spu_workloads import debase_includes
    for f in ("spu_recomp.h", "spu_recomp.c"):
        debase_includes(os.path.join(out, f))
    entry = "wwspm_spu_func_%08X" % PM_BASE
    with open(os.path.join(out, "wwspm_register.c"), "w", newline="\n") as f:
        f.write("/* Generated by scripts/athena.py lift: the lifted Wws_Job policy module, under the fingerprint of its\n"
                " * raw bytes, which is what cellSpursAddWorkload looks it up by. */\n"
                "#include \"spu_workload.h\"\n\n"
                "extern void spu_begin_image(int image_id);\n"
                "extern void %s(spu_context*);\n"
                "extern void wwspm_spu_recomp_register(void);\n\n"
                "__attribute__((constructor)) static void athena_register_wws_pm(void)\n{\n"
                "    spu_begin_image(%d);\n    wwspm_spu_recomp_register();\n"
                "    spu_workload_register_img(0x%016XULL, %s, %d, \"wwsjob_pm\");\n    spu_begin_image(0);\n}\n"
                % (entry, PM_IMAGE_ID, fnv1a64(pm), entry, PM_IMAGE_ID))
    say("policy module: fnv 0x%016X -> spu/wwspm/" % fnv1a64(pm))


def write_job_regions(prog):
    """The policy module streams job code with plain GETs from the program's copy of each embedded SPU ELF linked at its
    code buffer. The runtime's SPU pipeline lifts those under image ids of their own; registering each code segment
    makes whichever one is resident run its lifted code instead of the interpreter. The addresses are the program's."""
    sys.path.insert(0, TOOLS)
    from spu_elf import scan_spu_candidates
    with open(need_elf(prog), "rb") as f:
        buf = f.read()
    lines = []
    for off, info, err in scan_spu_candidates(buf):
        if err or len(info["executable"]) != 1 or info["executable"][0]["addr"] != JOB_CODE_LS:
            continue
        seg = info["executable"][0]
        # The code alone: a job DMAs its own data into the segment's tail.
        end = max([s["addr"] + s["size"] for s in info["sections"] if s["flags"] & 4] or [seg["addr"] + seg["filesz"]])
        digest = hashlib.sha256(buf[off:off + info["size"]]).hexdigest()
        lines.append("    spu_overlay_register_region(0x%08XU, 0x%X, %d);  /* spu_%s */\n"
                     % (0x10000 + off + seg["off"], end - seg["addr"], 0x10000000 | int(digest[:7], 16), digest[:16]))
    out = os.path.join(SPU, prog)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "job_regions.c"), "w", newline="\n") as f:
        f.write("/* Generated by scripts/athena.py lift: where %s keeps the job code the policy module streams. */\n"
                "#include <stdint.h>\n\n"
                "extern void spu_overlay_register_region(uint32_t content_ea, uint32_t span, int image_id);\n\n"
                "__attribute__((constructor)) static void athena_register_job_regions(void)\n{\n%s}\n"
                % (PROGRAMS[prog]["file"], "".join(lines)))
    say("%s: %d job modules" % (prog, len(lines)))


def sync_dir(src, dst):
    """src's files over dst's, the unchanged ones left alone, so the build after it is incremental."""
    os.makedirs(dst, exist_ok=True)
    new = set(os.listdir(src))
    for f in set(os.listdir(dst)) - new:
        os.remove(os.path.join(dst, f))
    changed = 0
    for f in new:
        a, b = os.path.join(src, f), os.path.join(dst, f)
        if not os.path.isfile(b) or os.path.getsize(a) != os.path.getsize(b) or sha256(a) != sha256(b):
            os.replace(a, b)
            changed += 1
    shutil.rmtree(src)
    return changed, len(new)


CHUNKS = "96"   # source files a program is split into: the same on every PC


def lift(prog, jobs=None, chunks=CHUNKS):
    elf, an = need_elf(prog), os.path.join(ANALYSIS, prog)
    funcs, imports = (os.path.join(an, "%s.%s.json" % (prog, k)) for k in ("functions", "imports"))
    if not (os.path.isfile(funcs) and os.path.isfile(imports)):
        die("run `analyze` first")
    stage = os.path.join(RECOMPILED, prog + ".new")
    shutil.rmtree(stage, ignore_errors=True)
    cmd = PY + [os.path.join(TOOLS, "ppu_lifter.py"), elf, "--functions", funcs, "--hle-stubs", imports,
                "--output", stage, "--jobs", str(free_jobs(128, jobs)), "--chunks", chunks,
                "--code-end", hex(code_end(elf)), "--lazy-flags", "on"]
    hooks = os.path.join(ROOT, "scripts", "hooks_%s.json" % prog)
    if os.path.isfile(hooks):
        cmd += ["--insn-hooks", hooks]
    with open(os.path.join(an, "lift.log"), "w") as log:
        if run(cmd, stdout=log, stderr=subprocess.STDOUT):
            die("ppu_lifter failed: " + log.name)
    changed, total = sync_dir(stage, os.path.join(RECOMPILED, prog))
    say("%s: %d files, %d changed" % (prog, total, changed))
    write_job_regions(prog)


def cmd_lift(args):
    for prog in programs(args.programs):
        lift(prog, args.jobs, args.chunks)
    lift_policy_module()
    return 0


# ---------------------------------------------------------------------------
# build and run
# ---------------------------------------------------------------------------

def cmd_build(args):
    for prog in PROGRAMS:
        if not os.path.isfile(os.path.join(RECOMPILED, prog, "ppu_recomp.h")):
            die("no lifted code of %s: run `lift` first" % prog)
    env = toolchain_env()
    if not shutil.which("clang-cl", path=env.get("PATH")):
        die("clang-cl not found; see `doctor`")
    if args.fresh:
        shutil.rmtree(BUILD, ignore_errors=True)
    ffmpeg, sdl3 = find_ffmpeg(), find_sdl3()
    opts = ["-DPS3RECOMP_FFMPEG_RUNTIME=" + ("ON" if ffmpeg else "OFF")]
    if ffmpeg:
        opts.append("-DPS3RECOMP_FFMPEG_INCLUDE_DIR=" + os.path.join(ffmpeg, "include"))
    if sdl3:
        opts.append("-DPS3RECOMP_SDL3_INCLUDE_DIR=" + os.path.join(sdl3, "include"))
    if run(["cmake", "-S", ROOT, "-B", BUILD, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=" + args.config,
            "-DCMAKE_C_COMPILER=clang-cl", "-DCMAKE_CXX_COMPILER=clang-cl", "-DPORT_SPU_INPUTS=" + ";".join(map(need_elf, PROGRAMS)),
            "-DPython3_EXECUTABLE=" + sys.executable] + opts + ["-D" + d for d in args.define], env=env):
        die("cmake configure failed")
    cmd = ["cmake", "--build", BUILD, "-j", str(free_jobs(900, args.jobs))]
    if args.target:
        cmd += ["--target"] + args.target
    if run(cmd, env=env):
        die("the build failed")
    # Beside the exe, for a start without this script. FFmpeg's are the two it loads and what they need.
    ff = ffmpeg and os.path.join(ffmpeg, "bin")
    ff_dlls = [f for f in os.listdir(ff) if re.match(r"(avcodec|avutil|swresample)-\d+\.dll$", f)] if ff else []
    for src, names in ((find_dxc(), DXC_DLLS), (sdl3 and os.path.join(sdl3, "lib", "x64"), ("SDL3.dll",)), (ff, ff_dlls),
                       (find_fsr(), FSR_DLLS)):
        for f in names if src else ():
            a, b = os.path.join(src, f), os.path.join(BUILD, f)
            if os.path.isfile(a) and (not os.path.isfile(b) or os.path.getmtime(a) != os.path.getmtime(b)):
                shutil.copy2(a, b)
    return 0


def run_env(verbose=False):
    env = dict(os.environ)
    env.setdefault("PS3_VFS_ROOT", os.path.join(ROOT, "vfs"))
    env.setdefault("PS3_HDD0_ROOT", HDD0)
    env.setdefault("ATHENA_ELF_DIR", ELFS)
    env.setdefault("D3D12_SHADER_CACHE", os.path.join(BUILD, "d3d12_shader_cache.bin"))
    env.setdefault("PS3_VERBOSE", "1" if verbose else "0")
    env.setdefault("ATHENA_SETTINGS", os.path.join(ROOT, "athena-r.ini"))
    ffmpeg = find_ffmpeg()
    if ffmpeg:
        env["PATH"] = os.path.join(ffmpeg, "bin") + os.pathsep + env.get("PATH", "")
    return env


def cmd_run(args):
    exe = os.path.join(BUILD, EXE)
    if not os.path.isfile(exe):
        die("no build; run `build` first")
    need_elf(args.program)
    disc()
    os.makedirs(LOGS, exist_ok=True)
    log = os.path.join(LOGS, "%s-%s.log" % (datetime.datetime.now().strftime("%Y%m%d-%H%M%S"), args.program))
    for n in range(2, 10):                      # another run may have started in the same second
        try:
            open(log, "xb").close()
            break
        except FileExistsError:
            log = re.sub(r"(-\d)?\.log$", "-%d.log" % n, log)
    env = run_env(args.verbose)
    env["ATHENA_SUPERVISED"] = "1"
    for e in args.env:
        k, _, v = e.partition("=")
        env[k] = v
    say("log: " + os.path.relpath(log, ROOT))
    args.log = log
    names, prog, back = list(PROGRAMS), args.program, []
    end = time.monotonic() + args.seconds if args.seconds else None
    with open(log, "wb") as f:
        while True:
            p = subprocess.Popen([exe, "--game", prog] + back + args.extra, cwd=ROOT, env=env, stdout=f, stderr=subprocess.STDOUT)
            say("pid: %d" % p.pid)
            try:
                rc = p.wait(max(0.1, end - time.monotonic()) if end else None) & 0xFFFFFFFF
            except subprocess.TimeoutExpired:
                p.kill()
                rc = p.wait() & 0xFFFFFFFF
                say("stopped after %d s" % args.seconds)
                break
            if not EXIT_SPAWN <= rc < EXIT_SPAWN + len(names):
                break
            prog = names[rc - EXIT_SPAWN]   # the program asked for another one: port/stubs.cpp, exitspawn2
            back = ["--from-game"] if prog == names[0] else []   # its logos have been seen
            say("exitspawn: " + prog)
    say("exit code 0x%X, %s of log" % (rc & 0xFFFFFFFF, "%.1f MB" % (os.path.getsize(log) / 2**20)))
    return 0


# What to press to get from the start of a game to its first fight, and how long that takes. PAD_SCRIPT: second:button.
CHECKS = {
    "gow1": {"pad": "55:0x4000,62:0x4000,68:0x4000", "from": 120, "seconds": 170},   # Cross through the menus
    "gow2": {"pad": "45:0x4000,52:0x4000,60:0x4000", "from": 215, "seconds": 262},
}
CHECK_BASELINE = os.path.join(ROOT, "scripts", "check_baseline.json")
# Log lines that mean a shader, a pipeline or the device failed.
CHECK_ERRORS = ("PSO FAIL", "compile FAIL", "decompile fail", "depth copy shader", "DEVICE_REMOVED", "device removed",
                "drain stalled")


def cmd_check(args):
    """Boot to the first fight, muted, dump 24 frames of it, and compare their brightness and the rate of the game's flips
    with scripts/check_baseline.json. Missing particles or one wrong texture barely move the numbers: look at the sheet."""
    import frames as fr
    c = CHECKS[args.program]
    out = os.path.join(LOGS, "check-%s-%s" % (args.program, datetime.datetime.now().strftime("%Y%m%d-%H%M%S")))
    os.makedirs(out)
    # A hard disk of its own with no saves: the buttons pressed here must not reach the player's, and a save changes the menu.
    hdd0 = os.path.join(LOGS, "check-hdd0-" + args.program)
    shutil.rmtree(hdd0, ignore_errors=True)
    shutil.copytree(os.path.join(HDD0, "game"), os.path.join(hdd0, "game"))
    os.makedirs(os.path.join(hdd0, "home", "00000001", "savedata"))
    args.env = ["PS3_HDD0_ROOT=" + hdd0, "PS3_MUTE=1", "GCM_FLIPCOUNT=1", "PAD_SCRIPT=" + c["pad"], "CELLMARK_DUMP=24", "CELLMARK_DUMP_SKIP=60",
                "CELLMARK_DUMP_EVERY=50", "CELLMARK_DUMP_MINDRAWS=400", "CELLMARK_DUMP_DIR=" + out] + args.env
    args.seconds, args.verbose, args.extra = args.seconds or c["seconds"], False, []
    cmd_run(args)
    dumped = sorted(os.path.join(out, n) for n in os.listdir(out) if n.startswith("frame_") and n.endswith(".bmp"))
    if not dumped:
        die("no frames: the game did not get to the fight")
    stats = [fr.frame_stats(f) for f in dumped]
    text = open(args.log, encoding="utf-8", errors="replace").read()
    errors = {e: text.count(e) for e in CHECK_ERRORS if e in text}
    now = {"frames": len(dumped), "mean": round(fr.median([s["mean"] for s in stats]), 1),
           "black": round(fr.median([s["black"] for s in stats]), 3), "p50": fr.median([s["p50"] for s in stats]),
           "flips_per_s": round(fr.median(fr.flip_rates(args.log, c["from"], args.seconds)), 1)}
    fr.contact_sheet(dumped, os.path.join(out, "sheet.bmp"))
    say("%(frames)d frames: mean luminance %(mean).1f, near-black %(black).3f, median %(p50)d; %(flips_per_s).1f flips/s" % now)
    say("contact sheet: " + os.path.relpath(os.path.join(out, "sheet.bmp"), ROOT))
    fails = ["%d x '%s' in the log" % (n, e) for e, n in errors.items()]
    known = json.load(open(CHECK_BASELINE)) if os.path.isfile(CHECK_BASELINE) else {}
    base = known.get(args.program)
    if args.save_baseline and not fails:
        known[args.program] = now
        with open(CHECK_BASELINE, "w", newline="\n") as f:
            f.write(json.dumps(known, indent=2) + "\n")
        say("baseline written")
    elif base:   # the fight is not the same twice, but medians over 24 frames hold still
        if abs(now["mean"] - base["mean"]) > 0.12 * base["mean"]:
            fails.append("mean luminance %.1f, baseline %.1f" % (now["mean"], base["mean"]))
        if abs(now["p50"] - base["p50"]) > max(3, 0.15 * base["p50"]):
            fails.append("median luminance %d, baseline %d" % (now["p50"], base["p50"]))
        if now["black"] > base["black"] + 0.05:
            fails.append("near-black %.3f, baseline %.3f" % (now["black"], base["black"]))
        if now["flips_per_s"] < 0.9 * base["flips_per_s"]:
            fails.append("%.1f flips/s, baseline %.1f" % (now["flips_per_s"], base["flips_per_s"]))
    else:
        fails.append("no baseline for %s" % args.program)
    for f in fails:
        say("FAIL: " + f)
    say("check %s" % ("failed" if fails else "passed"))
    return 1 if fails else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("doctor", help="check tools, submodule and game files")
    p = sub.add_parser("setup", help="mount the disc image and install the update")
    p.add_argument("--iso", help="the disc image (default: the one in ../iso)")
    p.add_argument("--pkg", help="the update 1.01, a .pkg or the folder it is installed in (default: the one in ../iso)")
    p.add_argument("--game-dir", help="or a folder that holds the disc's PS3_GAME")
    p.add_argument("--rpcs3", help="rpcs3.exe, for `decrypt`")
    for name, text in (("decrypt", "the update's SELFs -> gamedata/elf/"), ("analyze", "-> analysis/"),
                       ("lift", "-> recompiled/ and spu/")):
        p = sub.add_parser(name, help=text)
        p.add_argument("programs", nargs="*", choices=[[], *PROGRAMS], help="default: all three")
        if name == "lift":
            p.add_argument("--jobs", help="lifter worker processes (default: the CPUs, as memory allows)")
            p.add_argument("--chunks", default=CHUNKS, help="source files a program is split into")
    p = sub.add_parser("build", help="configure + build with clang-cl")
    p.add_argument("--jobs", help="parallel compile jobs (default: the CPUs, as memory allows)")
    p.add_argument("--config", default="Release", choices=["Release", "RelWithDebInfo", "Debug"])
    p.add_argument("--fresh", action="store_true", help="delete build/ first")
    p.add_argument("--target", nargs="*", help="only these, e.g. athena_gow1")
    p.add_argument("-D", dest="define", action="append", default=[], help="a CMake variable")
    p = sub.add_parser("run", help="start the port")
    p.add_argument("program", choices=list(PROGRAMS))
    p.add_argument("--seconds", type=int, default=0, help="stop it after this many seconds")
    p.add_argument("--verbose", action="store_true", help="log every lv2 wait and SPURS poll (slow)")
    p.add_argument("--env", action="append", default=[], metavar="K=V", help="a variable for the port")
    p.add_argument("extra", nargs="*", help="more arguments for the exe, after --")
    p = sub.add_parser("check", help="boot a game to its first fight and compare the picture and the frame rate")
    p.add_argument("program", choices=list(CHECKS))
    p.add_argument("--seconds", type=int, default=0)
    p.add_argument("--env", action="append", default=[], metavar="K=V", help="a variable for the port")
    p.add_argument("--save-baseline", action="store_true", help="take this run as the one to compare with")
    args = ap.parse_args()
    return {"doctor": cmd_doctor, "setup": cmd_setup, "decrypt": cmd_decrypt, "analyze": cmd_analyze, "lift": cmd_lift,
            "build": cmd_build, "run": cmd_run, "check": cmd_check}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
