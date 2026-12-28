# Athena-R

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

A PC port of *God of War Collection* (PS3, BCUS98229): *God of War* and *God of War II*, by static recompilation on
[ps3recomp](https://github.com/rigaz29/ps3recomp). An alpha: neither game has been
played from start to finish on it. [docs/PROGRESS.md](docs/PROGRESS.md) has what was tried.

**There is nothing of the game in this repository or in its downloads.** You need your own copy of the disc, BCUS98229 version 02.00, as a
decrypted disc image or folder, and its update 1.01 (`UP9000-BCUS98229_00-GOWHDCLSHIP02222-A0101-V0100-PE.pkg`, or the
folder RPCS3 installed it in).

## Playing

1. Unpack the zip from the [releases](https://github.com/rigaz29/Athena-R/releases) into a folder of its own and start
   `Athena-R.exe`. It is not signed: if Windows stops it, choose More info, then Run anyway.
2. Choose your disc image.
3. Choose your `rpcs3.exe`, or let the launcher download the official one. It opens the update and decrypts the games' programs, once.
4. The update is found beside the disc image or in your RPCS3; otherwise the launcher asks for it.
5. The launcher builds the games' code on your PC: 3 to 5 minutes on a Core i5-12400F, and 1 GB of disk while it does.
6. Pick a game.

Windows 10 or 11 x64, a CPU with AVX2 and FMA3, a Direct3D 12 GPU, 8 GB of memory. The README.txt in the zip has the rest: where
your files go, updating, reporting a problem.

## Building from source

Windows 10 or 11 x64, a CPU with AVX2 and FMA3, a Direct3D 12 GPU, 20 GB of free disk space. Tools: Python 3.10+, CMake,
Ninja, Visual Studio Build Tools with C++, and beside this folder a portable LLVM (`../llvm`), a shared FFmpeg
(`../ffmpeg/<build>`) and SDL3's MSVC development package (`../sdl3/<version>`); for FSR 3.1 / 4.1 also AMD's
[FSR SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) 2.4.0 (`../fsr-sdk/FidelityFX-SDK-2.4.0`). [RPCS3](https://rpcs3.net) decrypts the
executables.

```
git submodule update --init
pip install -r ps3recomp/requirements.txt
python scripts/athena.py setup --iso "<your disc image>.iso" --pkg "<the update>.pkg" --rpcs3 "<rpcs3.exe>"
python scripts/athena.py decrypt
python scripts/athena.py doctor
python scripts/athena.py analyze
python scripts/athena.py lift
python scripts/athena.py build
python scripts/athena.py run gow1
```

The disc image is mounted read-only and never written to; the update is unpacked into `gamedata/`, with the
key `setup` finds in your RPCS3. `run menu`, `run gow1`
and `run gow2` start the three programs.

`build\Athena-R.exe` by itself opens the launcher: both games and the Collection's menu to play, all the settings, the saves with
their copies, and the trophies, for the mouse, the keyboard or a controller. It comes back when a game is closed. Its animations can
be switched off under System.

F1, or L3 held for half a second, opens the settings over the running game, in English or Indonesian: the internal
resolution (720p to 4K, from the next start), scaling (AMD FSR 1, 3.1 and 4.1), sharpening, anti-aliasing, colours, window, controls. The game is held still meanwhile and changes are kept in `athena-r.ini`.
"AMD FSR 3.1 / 4.1", for the next start, gives the smoothest edges in a window larger than the internal resolution: FSR 4.1 on a
Radeon RX 6000 or newer with a recent driver, FSR 3.1 on other cards. It asks much more of the graphics card than FSR 1.
Ultrawide, under Display, fills a screen wider than 16:9 with the scene: more of it at the sides, the interface as it was in the middle.
Cheats, all off at first, change what Kratos takes and deals, the red orbs, the magic and the Rage. Auto QTE there answers quick time
events by itself, all of them or only the buttons pressed again and again; the button that starts one stays yours.
Texture mods: PNG or DDS pictures in a folder of `mods`, switched on the launcher's Mods page. [docs/MODS.md](docs/MODS.md) tells how to
make one, and an HD pack from your own disc.
The Saves tab lists copies of earlier saves, the last 20 of each game, and puts one back from the Collection's menu or the launcher.
The last tab lists the trophies of both games; a notice shows as one is earned.

The keyboard plays beside a controller: W A S D for the left stick, the arrows for the right one, Space for Cross, J or the left mouse
button for Square, K or the right one for Triangle, L or F for Circle, Left Shift, E, Q and R for L1, R1, L2 and R2, C and V for L3 and
R3, 1 to 4 for the D-pad, Enter for Start, Tab for Select. The launcher changes them under Controls, Keyboard. The buttons the games show
are those of what is played with: Xbox's, Nintendo's, the keys, or the PlayStation ones they have.

F11 switches between a window and the whole screen, F12 takes a picture.

In a game, Select and Start held together for a second, or Esc, ask whether to go back to the Collection's menu. In the menu
they close the program.

## Legal

A fan project, not affiliated with or endorsed by Sony Interactive Entertainment, Santa Monica Studio or Bluepoint Games.
God of War is a trademark of Sony Interactive Entertainment. The code here is MIT licensed ([LICENSE](LICENSE));
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) has the rest. Never commit anything made from the game:
`scripts/check_repo.py` turns it away.
