# Progress

What was run on the development PC (i5-12400F, RX 6700 XT, Windows 11), and what it showed.

| | menu | God of War | God of War II |
|---|---|---|---|
| Decrypted, lifted, built | yes | yes | yes |
| Starts | yes, and starts either game | yes, as the disc's update | yes, as the disc's update |
| Movies | the three logos | the opening one, 30 a second | the opening ones, 30 a second |
| First fight | - | yes, 59.9 pictures a second | yes, 59.9 pictures a second |
| The picture | right | right | glows are squares, see below |
| Trophy set | - | loads | loads |
| Save and load | - | not tried here | not tried |
| Sound | not listened to: automated runs are muted | the same | the same |

`python scripts/collection.py check gow1` (or `gow2`) runs a game to its first fight and compares the picture's brightness and the
frame rate with `scripts/check_baseline.json`. The contact sheet it leaves in `logs/` is for the eye. God of War II has no baseline yet:
its picture is not right.

## Known

- God of War II: the glow around the lamps of the first hall is a square with hard edges, and some frames of the fight are black.
- NID 0x45FE2FCE (`_sys_spu_printf_initialize`) is unanswered in both games, which do not mind.
- Neither game imports a way back to the menu: on a PS3 they are left through the XMB.

## Found on the way

- **The menu stopped at its first copy.** Its copy routine (0x3B604) hands copies to an SPU program on raw SPU 0, except those that
  touch the stack, which it knows by the top four bits of `r1`. With the main thread's stack at 0x0FF00000, address 0 was "on the
  stack", the PPU copied, and the fence it then waited for never came. The main stack is now the first at 0xD0000000, as on a PS3.
- **The menu was black.** It draws at 2560x1440 and halves that into its display buffers with the 2D engine, in pieces of 512x512.
  The D3D12 backend now draws such copies from the target that holds the source (ps3recomp, `BLIT_RESOLVE`).
