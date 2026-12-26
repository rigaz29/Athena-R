# Progress

What was run on the development PC (i5-12400F, RX 6700 XT, Windows 11), and what it showed.

| | menu | God of War | God of War II |
|---|---|---|---|
| Decrypted, lifted, built | yes | yes | yes |
| Starts | stops early: the PPU waits for a mailbox of raw SPU 0 | yes, as the disc's update | not tried |
| Movies | - | the opening one plays through, 30 a second | |
| First fight | - | yes, 59.9 pictures a second | |
| Save and load | - | not tried here | |
| Sound | - | not listened to: automated runs are muted | |

`python scripts/collection.py check gow1` runs God of War to its first fight and compares the picture's brightness and the frame rate with
`scripts/check_baseline.json`. The contact sheet it leaves in `logs/` is for the eye.

## Known

- NID 0x45FE2FCE (`_sys_spu_printf_initialize`) is unanswered in God of War, which does not mind.
- The menu: SPU program `946ae7cbd718d440` on raw SPU 0 sits at 0x124 with nothing in its mailbox, and the PPU polls it for ever.
