# The disc and its update

BCUS98229, disc version 02.00 (PS3_SYSTEM_VER 04.2100, the pressing of the *God of War Saga* set), and the update 1.01. Bluepoint's
engine around the two PlayStation 2 games. The disc's 12.7 GB of game data are two PSARC archives; its movies are MPEG-2 (`.m2v`) with
sound beside them (`.wav`, `.vpk`), inside the archives. The disc also has 26 MP4 films, God of War II's bonus material, for the PS3's own menu.

The port runs the update's programs, as a PS3 with the update installed does, on the disc's data. The disc has an earlier build
of the same three (`GAMESEL.self`, `GOW1.self`, `GOW2.self`) and a small `EBOOT.BIN` before them; nothing here fits those.

| Program | File in the update | Functions | Code ends at | Entry OPD | Policy module |
|---|---|---|---|---|---|
| menu | `EBOOT.BIN` | 4,180 | 0x18057C | 0x1B2E48 | 0x19EA80 |
| gow1 | `GOW1.self` | 12,902 | 0x475E00 | 0x4DA9D8 | 0x4BC700 |
| gow2 | `GOW2.self` | 13,011 | 0x4BAF58 | 0x519580 | 0x4FEE00 |

All three are linked at 0x10000. Hashes are in `scripts/collection.py`, PROGRAMS.

**`GOW1.self` decrypts to the same file, byte for byte, as the EBOOT of the PSN release NPUA80490 1.01.** What is known about that one
(addresses, hooks, fixes) holds here. The program looks at how it was started: as a PSN title it opens
`/dev_hdd0/game/NPUA80490/...`, as the disc's `/dev_bdvd/PS3_GAME/USRDIR/GOW1/exec/gow1.psarc`.

## Decrypting

`EBOOT.BIN` needs no key of its own. The two games have a free license: the menu gives the key that opens them to
`sceNpDrmProcessExitSpawn2` (called at 0x1AA50, the key at `MENU_KEY_AT`). `collection.py decrypt` reads it from the player's own
menu each time and hands it to RPCS3 on its standard input. It is never stored, and `check_repo.py` turns away a file that holds it.

## Imports

gow1 and gow2 import the same 153 firmware functions, 146 of which the runtime or this port answers. Missing: `sys_prx_load_module` and
its three variants, `_sys_spu_printf_initialize` and `_finalize`, and `cellSpursLFQueueDetachLv2EventQueue`. The menu imports
132; missing are `cellRescSetWaitFlip` and `cellKbRead`. `analysis/<program>/hle_coverage.txt` has the lists.

## SPU

| Program | What | In |
|---|---|---|
| `8ba73b410302c451` | SPURS task, libgcm_spu | gow1 |
| `7beb61de3c9589fe` | the same place in God of War II | gow2 |
| `b31f90ce0033828b` | Edge Zlib | gow1, gow2 |
| `3f0b5da8da27de21` | job module of the sound system | menu, gow1, gow2 |
| `0d310fb68824c3cc` | job module of the sound system | gow1, gow2 |
| `946ae7cbd718d440` | small, entry 0xE8, linked at 0x80 | menu |
| raw, 0x2D00 bytes | the Wws_Job policy module (SCREAM), LS 0xA00 | menu, gow1, gow2 |

The names are the first 16 digits of the SHA-256. Between the two games only the first differs.
