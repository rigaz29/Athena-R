Athena-R @VERSION@

A PC port of God of War Collection (PS3): God of War and God of War II, made by static recompilation.
https://github.com/rigaz29/Athena-R

This download holds nothing of the games. You need your own copy: the US disc BCUS98229 and its update 1.01. This is an
alpha: neither game has been played from start to finish on it.


WHAT YOU NEED

- Windows 10 or 11, 64-bit.
- A CPU with AVX2 and FMA3, a graphics card with Direct3D 12, and 8 GB of memory.
- Your disc as a decrypted disc image (.iso) or folder, on a disk where it can stay: the games' files are read from it
  while you play.
- The update 1.01: the file UP9000-BCUS98229_00-GOWHDCLSHIP02222-A0101-V0100-PE.pkg (39 MB), or RPCS3 with it installed.
- RPCS3 (https://rpcs3.net), once. The launcher can download it.
- About 1 GB free on the disk with your Windows account while the games' code is built, 0.3 GB after that.


FIRST START

1. Unpack this whole folder anywhere, with the kit folder beside Athena-R.exe, and start Athena-R.exe. It is not signed:
   if Windows stops it, choose More info, then Run anyway.
2. Press Choose... and pick your disc image. For a folder, pick the PS3_DISC.SFB in it. Windows mounts the image as a
   drive, read-only.
3. Choose the rpcs3.exe you have, or press Download RPCS3: the official build is fetched from GitHub, used and removed.
   It needs the Microsoft Visual C++ Redistributable (x64), and neither your disc nor your RPCS3 is written to. If
   Windows' firewall asks about rpcs3.exe, Cancel is fine: no network is needed.
4. The update is found by itself if its .pkg is in the folder with your disc image, or if it is installed in the RPCS3
   you chose. Otherwise the launcher asks for it.
5. Then the launcher builds the games' code on your PC: about 3 minutes on a Core i5-12400F, more on a slower CPU. You can stop it
   or close the launcher; it goes on from there the next time.
6. Pick a game. Its first start prepares the shaders, which takes a moment.


IN A GAME

F1, or L3 held for half a second, opens the settings. F11 switches between a window and the whole screen, F12 takes a
screenshot. Select and Start held together for a second, or Esc, ask whether to go back to the Collection's menu.
Xbox controllers work, and PlayStation, Nintendo and others through SDL3; the keyboard's keys are on the launcher's
Controls page. The launcher takes a controller too: A plays, left and right choose the game, LB and RB the page.


WHERE YOUR FILES GO

Settings, saves with their copies, shaders, logs and the games' code are in %LOCALAPPDATA%\Athena-R. To keep them in this
folder instead, put an empty file named portable.txt beside Athena-R.exe before the first start.


WITH RECOMPLAUNCHER

RecompLauncher (https://recomplauncher.com) reads the recomplauncher.json here: it asks for your disc image, the update
and your rpcs3.exe, runs the steps above and starts each game directly. Everything then stays in the recompdata folder of
the game's folder there. To go on with saves from before, copy gamedata\dev_hdd0 from %LOCALAPPDATA%\Athena-R into it.


TO UPDATE

Unpack the new version over this folder, or into a new one. Your files stay where they are, and the games' code is built
again when the new version needs it. New versions: https://github.com/rigaz29/Athena-R/releases


IF SOMETHING GOES WRONG

Report it at https://github.com/rigaz29/Athena-R/issues with the newest log from the logs folder (System, Logs in the
launcher), or game-code\build.log if the building failed. Logs can hold the names of your folders. Never attach files of
the game.


LICENSES

See the licenses folder, THIRD-PARTY.txt in it first. God of War is a trademark of Sony Interactive Entertainment. This
is a fan project, not affiliated with or endorsed by Sony Interactive Entertainment, Santa Monica Studio or Bluepoint
Games.
