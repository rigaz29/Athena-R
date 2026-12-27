# Progress

What was run on the development PC (i5-12400F, RX 6700 XT, Windows 11), and what it showed.

| | menu | God of War | God of War II |
|---|---|---|---|
| Decrypted, lifted, built | yes | yes | yes |
| Starts | yes, and starts either game | yes, as the disc's update | yes, as the disc's update |
| Movies | the three logos | the opening one, 30 a second | the opening ones, 30 a second |
| First fight | - | yes, 59.9 pictures a second | yes, 59.9 pictures a second |
| The picture, by eye | right | right | right |
| Trophy set | - | loads | loads |
| Save and load | - | works, played by hand (2026-12-27) | not tried |
| Credits | play to the end and return to the menu, or leave with Circle | - | - |
| Bonus Content | the original's notice: its videos (`PS3_CONTENT/VIDEODIR`, MP4) are opened from the XMB | - | - |
| Sound | not listened to: automated runs are muted | the same | the same |

`python scripts/collection.py check gow1` (or `gow2`) runs a game to its first fight and compares the picture's brightness and the
frame rate with `scripts/check_baseline.json`. The contact sheet it leaves in `logs/` is for the eye: the first
baseline of God of War was of a picture without its fog. Only God of War has been compared with RPCS3 so far, in two scenes (below).

## Known

- Lines (sparks) are drawn one pixel wide, whatever width the game sets.
- NID 0x45FE2FCE (`_sys_spu_printf_initialize`) is unanswered in both games, which do not mind.
- Neither game imports a way back to the menu: on a PS3 they are left through the XMB. The port has its own
  (`port/back_to_menu.cpp`): a question that holds the game still, but not a movie. The menu then comes up in a second or two,
  without its 19 seconds of logos: `scripts/hooks_menu.json` calls the port before the menu's update, which stops the film as Circle
  stops the credits. A first start shows them, as on a PS3. A change to the hooks needs `lift menu` before `build`.

## Found on the way

- **The menu stopped at its first copy.** Its copy routine (0x3B604) hands copies to an SPU program on raw SPU 0, except those that
  touch the stack, which it knows by the top four bits of `r1`. With the main thread's stack at 0x0FF00000, address 0 was "on the
  stack", the PPU copied, and the fence it then waited for never came. The main stack is now the first at 0xD0000000, as on a PS3.
- **The menu was black.** It draws at 2560x1440 and halves that into its display buffers with the 2D engine, in pieces of 512x512.
  The D3D12 backend now draws such copies from the target that holds the source (ps3recomp, `BLIT_RESOLVE`).
- **God of War II's levels wore the wrong textures**, and God of War had no fog. Both store opaque textures as D8R8G8B8 (0x9E), which
  the D3D12 backend could decode but did not bind: the unit kept the texture of an earlier draw. Found by walking the command ring in
  a capture (`RSX_CAP_MEM`): the game set textures no draw was recorded with.
- **Some frames of God of War II's fights were black.** Its sparks are lines, which the backend recorded as flat 2D on the display, so
  a flip showed the batch before its frame was done. Lines now go through the game's vertex program like triangles.
- **God of War II showed a second, blurred Kratos beside the first, and streaks along the bottom.** Its viewports are half a pixel
  off their rectangle (VIEWPORT_OFFSET 152.5 for a width of 304), which the backend left out: each of the glow's 17 blur passes moved
  the picture by half a texel. The offset is now part of the draw (`vpd=` in a capture's manifest; `VP_SUBPIXEL=0` leaves it out).
- **Both games' picture was stretched.** They draw at 1216x684 and their last pass puts that into the middle of the 1280x720
  display, with the viewport's transform; the backend took only the rectangle, so the picture filled the display through a point
  sample, some rows and columns twice. The transform is drawn whole now. The border is a television's overscan, so
  `port/picture.cpp` changes the games' table of display modes and they draw at 1280x720. `display.tv_border = on`
  (`TV_BORDER=1`) is the console's picture, for comparing.
- **The load screen said January 1, 1970.** The times of a save's files were never filled in on Windows.

## Compared with RPCS3

`tools/rpcs3_run.py` runs the disc and the update in RPCS3 from `gamedata/rpcs3cmp`, a folder of its own with copies of the
saves, presses keys and takes pictures. Compare with `TV_BORDER=1`. RPCS3 needs Write Color Buffers, the plain Shader Recompiler (the
other modes leave draws out while they compile) and the monitor on.

- God of War, the first save point: the mean colour is the same to 0.2 of 255 in each channel; what differs is what moves (rain,
  light, the wet deck's shine). RPCS3's picture is 0.4 of a pixel to the side of ours, not explained.
- God of War, the opening on the cliff: RPCS3 covers the sky with fog, all but a patch. Ours is right: the resolve pass gives what
  is at the far depth or beyond (`depth >= constant`) a fog of its own, and RPCS3 on an AMD GPU, with no 24-bit depth format,
  presumably comes out a little under it.
- The wet deck's shine there comes and goes every 4.0 seconds in ours. The two RPCS3 pictures were 8 seconds apart, so they show one
  moment of it, and match ours at its brightest. Its other moments are not compared yet.
- Not yet: the fights, God of War II, the sound.
