#!/usr/bin/env python3
"""The Collection in RPCS3, driven from a script, for comparing the port with it (docs/PROGRESS.md, "Compared with RPCS3").

    python tools/rpcs3_run.py <seconds> <folder> <event,...>
        second:shot                  a picture of its window, <folder>/<second>.png
        second:key:<vk hex>[:hold]   a key to its window: 58 Cross, 43 Circle, 5A Square, 56 Triangle, 0D Start, 25-28 the d-pad

RPCS3 keeps everything in gamedata/rpcs3cmp (RPCS3_CONFIG_DIR): its settings, a copy of the update and of the saves. The
player's own RPCS3 folder is not written to. The monitor has to be on: without one RPCS3 cannot make its Vulkan surface.
"""
import ctypes
import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOME = os.path.join(ROOT, "gamedata", "rpcs3cmp")
os.environ["SHOT_EXE"] = "rpcs3.exe"
sys.path[:0] = [os.path.join(ROOT, "tools"), os.path.join(ROOT, "scripts")]
import collection  # noqa: E402
import window_shot as w  # noqa: E402


def main():
    seconds, out, events = float(sys.argv[1]), sys.argv[2], [e.split(":") for e in sys.argv[3].split(",") if e]
    boot = os.path.join(os.path.realpath(collection.disc()), "USRDIR", "EBOOT.BIN")
    if not os.path.isdir(os.path.join(HOME, "config")):
        sys.exit("no " + HOME)
    os.makedirs(out, exist_ok=True)
    w.u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    p = subprocess.Popen([collection.find_rpcs3(), "--no-gui", boot], env=dict(os.environ, RPCS3_CONFIG_DIR=HOME + os.sep), cwd=HOME)
    os.environ["SHOT_PID"] = str(p.pid)
    t0 = time.monotonic()
    for e in events:
        time.sleep(max(0, float(e[0]) - (time.monotonic() - t0)))
        if p.poll() is not None:
            break
        if e[1] == "shot":
            print(e[0], w.shot(os.path.join(out, e[0] + ".png")), flush=True)
            continue
        window, vk = w.port_window(), int(e[2], 16)
        if window:
            scan = w.u.MapVirtualKeyW(vk, 0) << 16 | (1 << 24 if 0x25 <= vk <= 0x28 else 0)   # the arrows are extended keys
            w.u.PostMessageW(window[0], 0x100, vk, 1 | scan)
            time.sleep(float(e[3]) if len(e) > 3 else .12)
            w.u.PostMessageW(window[0], 0x101, vk, (1 | scan | 0xC0000000) & 0xFFFFFFFF)
    try:
        p.wait(max(0, seconds - (time.monotonic() - t0)))
    except subprocess.TimeoutExpired:
        p.kill()
    print("exit code", p.wait())


if __name__ == "__main__":
    main()
