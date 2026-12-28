# Commander Keen 1-3 (experimental)

Commander Keen 1-3 run on the device through [CloneKeen](https://github.com/jkirsons/CloneKeen) 8.4 (GPL-3), vendored in
`components/otr_keen` on a small SDL 1.2 shim. No game data is included: you need your own copy of the games.

Status: built from 0.30.1. Owner-confirmed on hardware (0.32.1): episodes 1-3 start from the game library and the cheat macros work.

## SD card layout

One game folder per episode in the [game library](GAME_LIBRARY.md), for example `/games/arkad/keen1/` (the category folder
is your choice). Each folder has a `game.ini`:

```
type=keen
name=Commander Keen 1
version=1        ; episode 1..3
```

Folders `/otr/keen1..3` are no longer used (move them).

Each folder must contain

1. the original game files of that episode (for example `EGAHEAD.CK1`, `EGALATCH.CK1`, `EGASPRIT.CK1`, `SOUNDS.CK1`,
   `FINALE.CK1`, `LEVEL01.CK1` ... `LEVEL16.CK1`, `LEVEL80.CK1`, `LEVEL81.CK1`, `LEVEL90.CK1`; use `CK2`/`CK3` for the other
   episodes). The files can sit directly in the folder or in a `data/` subfolder.
   The Steam collection has no `SOUNDS.CK2`/`SOUNDS.CK3` (the data is inside `KEEN2.EXE`/`KEEN3.EXE`); create them with
   `python tools/keen/extract_sounds.py KEEN2.EXE SOUNDS.CK2` (and `KEEN3.EXE SOUNDS.CK3`). Without the file the game runs silently.
2. the CloneKeen data files from `tools/keen/clonekeen-data/` (`ep1attr.dat`, `ep2attr.dat`, `ep3attr.dat`,
   `strings.dat`, `palette.ini`, `flags.ini`, `keen.conf` and the `gfx/` folder). Copy the whole folder content into each
   episode folder.

An episode appears in the Games menu when its `game.ini` exists. Missing files are reported on screen.

## Controls

Landscape screen: the picture in the middle, mirrored button columns left and right (for left- or right-hand play):
Exit (left) / Menu (right) on top, then Up, Down, Pogo, Fire, Jump, with Left and Right in the bottom corners. The touch controller reports two contacts, so a direction and an
action button can be held together.

| Button | Key |
|---|---|
| Arrows (both sides) | move, climb, look up/down |
| Jump | Ctrl |
| Pogo | Alt |
| Fire | Space |
| Menu (right, top) | Esc: the game's own menu (save, load, options with sound); Up/Down move, Fire or Jump selects |
| Back arrow (left, top) | leave the game and reboot to the normal menu |
| Enter (bottom strip) | selects in the game's menu and opens the status screen |
| Items | cheat C+T+Space: pogo, all keys, full ammo |
| God | cheat G+O+D: god mode toggle (with jump cheat) |
| Pass | holds Tab: no-clip, lets Keen pass unplayed levels on the map; tap again to release |

Cheats are enabled and 2-button firing is off (Space fires; Ctrl+Alt also fires).

Each game start reboots into the lean game mode (no network); leaving reboots back.

## Known limits

- Episodes 1-3 only (Keen 4-6 and Keen Dreams use other engines).
- Sound is the original PC-speaker output (owner confirmed it works).
- Saved games use CloneKeen's own save files in the episode folder.
- Licensing: CloneKeen is GPL-3 (`components/otr_keen/LICENSE.GPL3`).

## Keen 6: ta bort frågan om varelsen

KEEN6.EXE är LZEXE-packad. Packa upp den med unlzexe, skriv sedan i den uppackade filen: vid 0x1E3CA bytena B8 01 00 CB (mov ax,1; retf) och vid 0x1E3D7 90 90 (nop på hoppet). Adresserna gäller den testade filen (wikins Patch:Creature_Question är förskjutet 0x174F); sök annars efter frågetexten. Spara som t.ex. KEEN6P.EXE och sätt execute=KEEN6P.EXE. Agarbekraftad: fungerar.

