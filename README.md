# Collection-R

A PC port of *God of War Collection* (PS3, BCUS98229): *God of War* and *God of War II*, by static recompilation on
[ps3recomp](https://github.com/rigaz29/ps3recomp). Early work: [docs/PROGRESS.md](docs/PROGRESS.md) has what runs.

**There is nothing of the game in this repository.** You need your own copy of the disc, BCUS98229 version 02.00, as a
decrypted disc image or folder, and its update 1.01 (`UP9000-BCUS98229_00-GOWHDCLSHIP02222-A0101-V0100-PE.pkg`, or the
folder RPCS3 installed it in).

## Building from source

Windows 10 or 11 x64, a CPU with AVX2 and FMA3, a Direct3D 12 GPU, 20 GB of free disk space. Tools: Python 3.10+, CMake,
Ninja, Visual Studio Build Tools with C++, and beside this folder a portable LLVM (`../llvm`), a shared FFmpeg
(`../ffmpeg/<build>`) and SDL3's MSVC development package (`../sdl3/<version>`). [RPCS3](https://rpcs3.net) decrypts the
executables.

```
git submodule update --init
pip install -r ps3recomp/requirements.txt
python scripts/collection.py setup --iso "<your disc image>.iso" --pkg "<the update>.pkg" --rpcs3 "<rpcs3.exe>"
python scripts/collection.py decrypt
python scripts/collection.py doctor
python scripts/collection.py analyze
python scripts/collection.py lift
python scripts/collection.py build
python scripts/collection.py run gow1
```

The disc image is mounted read-only and never written to; the update is unpacked into `gamedata/`. `run menu`, `run gow1`
and `run gow2` start the three programs.

In a game, Select and Start held together for a second, or Esc, ask whether to go back to the Collection's menu. In the menu
they close the program.

## Legal

A fan project, not affiliated with or endorsed by Sony Interactive Entertainment, Santa Monica Studio or Bluepoint Games.
God of War is a trademark of Sony Interactive Entertainment. The code here is MIT licensed ([LICENSE](LICENSE));
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) has the rest. Never commit anything made from the game:
`scripts/check_repo.py` turns it away.
