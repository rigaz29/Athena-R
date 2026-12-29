# Progress

What was run on the development PC (i5-12400F, RX 6700 XT, Windows 11), and what it showed.

| | menu | God of War | God of War II |
|---|---|---|---|
| Decrypted, lifted, built | yes | yes | yes |
| Starts | yes, and starts either game | yes, as the disc's update | yes, as the disc's update |
| Movies | the three logos | the opening one, 30 a second | the opening ones, 30 a second |
| First fight | - | yes, 59.9 pictures a second | yes, 59.9 pictures a second |
| The picture | right, by eye | as in RPCS3 or better (below) | as in RPCS3 or better (below) |
| Trophies | both lists | one won by playing | loads, none won yet |
| Save and load | - | works, played by hand (2026-12-27) | saved by hand (2026-12-27), loads here and in RPCS3 |
| Credits | play to the end and return to the menu, or leave with Circle | - | - |
| Bonus Content | the original's notice: its videos (`PS3_CONTENT/VIDEODIR`, MP4) are opened from the XMB | - | - |
| Sound | not listened to: automated runs are muted | the same | the same |

`python scripts/athena.py check gow1` (or `gow2`) runs a game to its first fight and compares the picture's brightness and the
frame rate with `scripts/check_baseline.json`. The contact sheet it leaves in `logs/` is for the eye: the first
baseline of God of War was of a picture without its fog. What was compared with RPCS3 is below.

## Known

- The shaders are built before the first start (`port/shader_build.cpp`): 83 vertex and 57 fragment programs for all three
  programs, two seconds, again only for a new build or graphics driver. The games keep them in their ELFs as gzip files of effects
  (`gowshader.cfx`, 776 combinations of its switches, 55 different programs). `ATHENA_SHADER_BUILD=0` leaves it out.
- F1, or L3 held, opens the settings over the running game or menu, in English or Indonesian (`port/game_menu.cpp`,
  `port/options.cpp`, `port/lang/id.po`; from Origins-R). Tried in all three programs with keys and in God of War II with a pad's
  reports: the picture's settings show while the game is held still, all but anisotropic filtering (it reaches the samplers, but both games ask for it themselves already and no difference was measured), and the choices go along from
  the menu into a game.
- The internal resolution (`graphics.render_scale`: 1, 1.5, 2, 3 or `native`, the window's when the game starts) draws the scene, its
  depth and the 2D at 720p times that; the blurred copies of the glow stay as the games size them. Tried in the first save points
  and first fights of both games: over the same scripted scenes 720p and 4K differ by about 1 of 255 in mean brightness. On the
  RX 6700 XT 1440p holds 60 a second in God of War's first fight; at 4K, two samples a pixel make the scene 7680x2160, and with
  enemies close to the camera a frame takes up to 20 ms: 40 to 57 a second for moments. The next start takes a change.
- Ultrawide (`display.ultrawide`, off; from the next start; `port/ultrawide.cpp`): both games' cameras get as much more to the sides as
  the window is wider than 16:9, the height stays. The interface and the movies stay in the 16:9 in the middle, a darkening or fade over
  the whole picture reaches the edges. Black bars: the Collection's menu, the movies, the Power Up screens, and God of War's title with
  the pull back that opens its story, whose fire ends beside the 16:9. Tried at 21:9 and 32:9 in both games: title, load screen, first
  save point, Power Up; at 21:9 also a new game's first minute, a walk and blows in God of War, and God of War II at 1440p with the
  menu open. The middle is the 16:9's picture, by eye. Not tried: later levels, where a scene made for 16:9 may show its end at the
  sides or people waiting there for their entrance.
- Trophies (`port/trophies.cpp`, from Origins-R): a notice as one is earned and both games' lists in the menu's last tab, read from the
  update's `TROPDIR`; 36 in God of War, 35 in God of War II. What is won is kept in `dev_hdd0/home/00000001/trophy`, apart from the
  saves. God of War gave "Getting My Ass Kicked" by itself after enough deaths, in two runs; in God of War II only the notices' demo
  (`ATHENA_TROPHY_DEMO=0,5`) was seen, no trophy of its own yet. Those earned before this build were kept too, without a notice.
- Save copies (`port/saves.cpp`): the runtime copies a game's whole save folder, all slots, before the game writes over it; the last 20
  are in `dev_hdd0/home/00000001/savedata_backup`. The menu's Saves tab lists them and puts one back, only from the disc's menu: a
  running game holds parts of its save in memory. The save in use becomes a copy itself. Tried on copies of real saves: both games'
  own saves made one, God of War II refused a damaged save ("Error loading file") and loaded the one put back, and with a file of
  the save locked nothing was changed. The latest save has no copy until the next one.
- The launcher (`port/launcher.cpp`, `port/launcher_art.cpp`; `port/session.cpp` from Origins-R mounts the disc and runs the
  programs one after the other, as `athena.py run` does). Its pictures are drawn from paths, none is the game's. Tried with posted
  mouse, key and controller messages, on copies of the saves: every page, the presets, a copy put back, both games started and closed,
  God of War started from the Collection's menu, a game killed (it says so and names the log) and no disc known. On the development PC at
  1120x720 a picture takes 5 ms, a quarter of one core and about 12% of the GPU at its idle clocks; nothing while another window is in
  front, a game runs or the animations are off. Not tried: a real controller, a display at more than 100%, the disc's file dialog.
  `ATHENA_LAUNCHER_FRONT=1` animates it behind other windows and prints its picture times, for a test.
- Lines (sparks) are drawn one pixel wide, whatever width the game sets: thinner the higher the internal resolution.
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
- **A plain brown picture for a moment in God of War II's second room**, with Kratos near the camera. The camera passed through
  something close by, and its surface covered the screen. What lies before the near plane is clipped on a PS3: the system starts
  ZMIN_MAX_CONTROL at 1, neither game writes it, and the runtime started it at 0, a clamp. It starts at 1 now. The same walk gave
  9 such pictures before and none after. `RSX_DEPTH_CLIP=0` is the old way.

- **Nothing drawn over a game held still was shown.** A present with no draws since the last is left out here, as it would show an
  empty target, so the settings never came up and the question about going back only by its first frame, its cursor standing still.
  `rsx_d3d12_backend_present_again` shows the last picture again, with what lies over it.

- **Ultrawide stretched the interface with the scene.** The interface goes through the same camera code, and its layout is worked out from
  that camera's tangent: that value is made narrower again where the layout reads it (0x16B8F0, 0x26E2E4 in God of War II).
- **Black bars over play in ultrawide.** The runtime tells a scene from a menu by its draws into a target of the display's size, and did
  not know one held in two samples a pixel.
- **Movies were stretched in ultrawide.** They are 640x480 for the whole 16:9, and the runtime looked for pictures of the display's size.

- **Only the menus and the text came out sharper at a higher internal resolution.** The scene is antialiased with two samples a pixel
  and held as 2560x720, which was not taken for the display's size. The resolve pass needs no change: it reads between a pixel's two
  samples, at any size. The half pixel in the viewports' offsets is one of the larger target's pixels now, not of the guest's, or the
  first row and column stay undrawn.

## The buttons on the screen

They follow the controller or the keyboard in use (`input.button_icons`; `ATHENA_BUTTON_ICONS=cycle` goes through all four sets).

- The games have no pictures of buttons to replace: a button is a shadow, a disc and a sign, each a mesh in one colour, and a shoulder
  button a plate with letters of the font. `rsx_shape_hook.h` in the runtime names such a draw by a hash of its first corners and lets
  the port take back the draws of a complete button and draw a picture in their place, with the game's own program and matrix.
- The render thread takes records as they are made; with the hook on, the last four of a batch are held back for this.
- Only R_Perm and R_Shell (God of War), R_PermA and R_ShellA (God of War II) hold these shapes, of all 510 WADs. Their ids are the table
  in `port/button_icons.cpp`.
- Seen in both games: the title, the load screen, a prompt at a save point, the Power Up screen, also dimmed behind a message and at
  1440p.
- The interface is laid out for 4:3 and drawn as wide as the screen, so the games' discs are ovals; the pictures are drawn round.
- The Collection's own menu is four pictures of the whole screen with the Cross painted in; the button in use is painted over it.
- The large signs of quick time events are replaced too, in both games. Seen by starting events in a running game (see Cheats and
  Auto QTE), not yet in a finisher.
- Not tried: a real Xbox, PlayStation or Nintendo controller. The D-pad, the sticks, Start and Select stay the games' own drawings.

## Cheats and Auto QTE

`port/cheats.cpp` and `port/qte.cpp`, called by the lifted code at the places in `scripts/hooks_gow1.json` and `hooks_gow2.json`; the
settings are `[cheats]`. `ATHENA_CHEAT_LOG=1` writes down each hit, orb and event.

- All that hurts a character comes through one method (`func_000613A4`, `func_00066BE8`), so damage taken and dealt is one number there.
- One hit: a boss takes 5x instead. God of War II's files say who is one (ordinary characters have 500 at most, bosses 730 and more).
  In God of War the limit, 250, comes from the thirteen characters of the ship alone.
- God of War's meter counts red orbs in 300s, so its 60,000 shows as 199.
- Red orbs at 10x in God of War's first fight: 150 where the game's own count gave 15. In God of War II not yet seen at a pickup.
- A quick time event is a timed press, a turn of the stick (which way it points, one after the other) or a repeated press. The first two
  are answered after 0.3 s; the last from its start, for it is given up when no press came for 0.16 to 0.5 s.
- Tried by turning a script task of a running game into the start of an event, and the game's own code took it from there: every kind in
  both games ends as won, a repeated press after 1.3 s of the 3 it has. Off, nothing changes.
- The magic of God of War II that grows with circle pressed again and again: 24 presses counted, none without.
- Not tried: a whole finisher or boss, Rage (Kratos has none in the saves here), God of War's magics. Breaking free by other ways than
  these events was not looked for.

## Texture mods

`port/textures.cpp` (after Origins-R's), on the runtime's texture hooks; it asks `port/button_icons.cpp` first. docs/MODS.md is the
guide.

- Every texture of both games is a GTF in the WADs of the two PSARCs: A8R8G8B8, D8R8G8B8 or DXT. `scripts/textures.py` finds 5,120.
- Their ids are the ones the running games ask for: 107 of 112 on the ship, 124 of 129 in the Bathhouse. The others are a picture
  of the whole screen (1280x720) and four of 4 or 8 texels.
- Seen: a PNG and an HD pack in both games, a mod over a pack, a broken file (the game's own stays, a line in the log), all of them
  off and on again while playing, single ones off in the launcher.
- The HD pack chose one size for a whole texture, and left some 2,600 almost as they were. No threshold parts them: at a loss of 0.127
  of the contrast an armour's pattern was gone, at 0.191 bricks were still better from half. `fine()` decides by place instead.
- That pack for what is drawn up to the first fight (216 textures), at 1080p in both games: 59.1 and 59.7 flips a second, 59.7 and
  59.9 without it. Ornaments, floor patterns and wood are crisper; it is a small difference from the game's usual distance.
- The disc has 557 textures larger itself (`twins()`): the same picture at 32x32, then the same colours place by place, so that a
  wall with a band of another colour is not taken. All pairs were looked at. The title screen's Kratos is some 5 of 255 darker than
  the one that is played, so a larger picture gets the smaller one's colours (`coloured()`).
- `scripts/kratos_textures.py`: 12 blades and 12 textures of Kratos. An upscaler made the noise of a 128x64 blade into spots, which a
  bright light in God of War II's first scene showed; it is smoothed where nothing is drawn. Seen in the games, with 59.7 and 59.9
  flips a second: his clothes and first blade in God of War, his armour and blade in God of War II up to the first fight. The other
  blades and his clothes later in God of War II only as pictures.
- The whole HD pack was not made: time and size are from samples.

## FSR 3.1 / 4.1

`graphics.scaling = fsr3` and `graphics.fsr_version` (`auto` or `3.1`), from the next start; the runtime's `rsx_fsr3.cpp` with AMD's
signed DLLs, which `athena.py build` copies beside the exe from the FSR SDK. Without them the picture is scaled without FSR.

- FSR needs to know what moved each pixel since the last frame. Both games give their vertex programs the projection alone (c256) and
  each piece's matrix straight to the camera (c260), so nothing in a frame says where its camera is. `athena_camera`
  (`port/ultrawide.cpp`, a hook in each game) hands over each view as the game works it out; the runtime takes the one that puts the
  world's origin where most of the frame's draws have theirs. Of about 14,000 frames from a new game to the first fight 12 had none:
  those are scaled without FSR.
- With the camera alone, FSR 3.1 tore everything that moves by itself: Kratos's edges, a swinging lamp and its chain. Each
  draw of the scene is kept for a frame, and drawn again for its motion with both frames' constants, joints and all
  (`cam_objects` in the backend). Almost all draws count as moving, since a draw does not say which joints are its own: 0.1 to 0.24
  ms of the processor a frame.
- The scene is held in two samples a pixel and put together at 1280x720, with its depth; the clear of that depth is where
  the interface begins, which is drawn over the upscaled picture and is not touched.
- Seen on the RX 6700 XT, with FSR 4.1.2 and 3.1.6: standing and running in both games' first save points at 720p to 1080p, 4.1 at
  1.5x with ultrawide, the Power Up screens, God of War II's save question and the menu over the game. The two screens and the question are, to
  the eye, as without FSR.
- `check gow1` and `check gow2` with FSR 4.1 at 1080p, both at once: 59.7 and 59.9 pictures a second.
- Not tried: other graphics cards, a whole level, a boss.

## The release

`scripts/package.py release` makes the zip: the exe, the libraries it loads, and `kit/`, with which the launcher (`port/builder.cpp`)
builds the games' three DLLs on the player's PC (`scripts/kit.py`): Python, clang and the lifter, no Visual Studio or Windows SDK.

- The update's `.pkg` is opened by `scripts/update_pkg.py`. The key is not in it: it is found in the player's own `rpcs3.exe` by its
  SHA-256, in 2 seconds, and the AES is Windows'. RPCS3's own `--installpkg` was tried first: it stops at a question in a window.
- On the development PC all of it takes 2:50 (12 compiles at a time, 193 MB each at most), and 0.6 GB of disk. The lifted code is
  byte for byte the one `athena.py lift` makes.
- Before it is zipped every file is searched for the games' bytes, PS3 keys and traces of this PC (`audit.txt`), and the
  packed Kit has to build the DLLs from the `.pkg`, from a folder with brackets in its name into one with accented letters.
- Tried on the unpacked zip with its windows and file dialogs, as a player has it: no update found, a wrong file for it, the `.pkg`,
  stopped at 38% and gone on with in a new start, RPCS3 downloaded and removed, code of another version, and then `check gow1` and
  `check gow2` with the DLLs it made. For RecompLauncher (`recomplauncher.json`) `--prepare` and `--play` were tried with its
  arguments and folder, not RecompLauncher itself, nor Linux.
- Not tried: another PC, a processor or graphics card of another make, Windows 10.

## Compared with RPCS3

`tools/rpcs3_run.py` runs the disc and the update in RPCS3 from `gamedata/rpcs3cmp`, a folder of its own with copies of the
saves, presses keys and takes pictures. Compare with `TV_BORDER=1`. RPCS3 needs Write Color Buffers, the plain Shader Recompiler (the
other modes leave draws out while they compile) and the monitor on.

- God of War, the first save point: the mean colour is the same to 0.2 of 255 in each channel; what differs is what moves (rain,
  light, the wet deck's shine). RPCS3's picture is 0.4 of a pixel to the side of ours, not explained.
- God of War, the opening on the cliff: RPCS3 covers the sky with fog, all but a patch. Ours is right: the resolve pass gives what
  is at the far depth or beyond (`depth >= constant`) a fog of its own, and RPCS3 on an AMD GPU, with no 24-bit depth format,
  presumably comes out a little under it.
- The wet deck's shine there comes and goes every 4.0 seconds in both, through the same steps.
- The "Loading" screen of both games: black here, the last menu's picture in RPCS3. Black is right: the frame starts with the
  game's own clear of the colour to 0, and its resolve pass copies that.
- The first fight of God of War: the same, but for RPCS3's sky, burnt out to white.
- God of War II, the first save point (a save made here): the same, but for white specks in RPCS3's windows and along a stair, which
  look like the sky's fog again.
- God of War II, the first fight, 16 pictures here and 15 there: the mean colours of windows, wall, floor and health bar differ by less
  than each side's own change from picture to picture. No second Kratos.
- Not yet: later levels, the movies side by side, the sound.
