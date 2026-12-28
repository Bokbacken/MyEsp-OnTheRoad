# Adventure data on the SD card

The firmware does not include any game data. Each game needs the owner's own
legally acquired copy, placed in its folder below `/sdcard/otr/`. The
**Adventures** menu lists a game only when its folder exists (an empty folder
is enough), so create just the folders for the games you have.

File names are matched case-insensitively on the FAT card. Save games are
written to `saves/` inside each game folder and are not part of the game data.

| Menu entry | Folder | Required files | Optional files |
|---|---|---|---|
| Beneath a Steel Sky | `bass` | `sky.dsk`, `sky.dnr`, `sky.cpt` | – |
| Loom (CD) | `loom` | `000.LFL`, `901.LFL` (and `902`–`904.LFL`), `DISK01.LEC` | `Track1.ogg` (CD music) |
| Day of the Tentacle (CD) | `tentacle` | `TENTACLE.000`, `TENTACLE.001` | `monster.sof` (FLAC speech) |
| The Secret of Monkey Island | `monkey` | `MONKEY.000`, `MONKEY.001` | CD music `Track*.fla` / `.ogg` |
| Monkey Island 2: LeChuck's Revenge | `monkey2` | `MONKEY2.000`, `MONKEY2.001` | – |
| Indiana Jones and the Last Crusade (Steam/DOS) | `indy3` | `01.LFL` … (the `NN.LFL` files) and `Indiana Jones and the Last Crusade.exe` (the Steam build keeps the index in the exe, so `00.LFL` is not needed) | – |
| Indiana Jones and the Fate of Atlantis (CD) | `indy4` | `ATLANTIS.000`, `ATLANTIS.001` | `monster.so3` (MP3 speech) |
| Zak McKracken (FM Towns, experimental) | `zak/enhanced` | `00.LFL` ... `59.LFL` (+ `98.LFL`, `99.LFL` if present) |
| Space Quest III (SCI0, experimental) | `sq3` | `RESOURCE.MAP`, `RESOURCE.001` and the other `RESOURCE.00x` files, plus any `PATCH.*` files (the `.EXE`, `.DRV` and `DOSBOX` files are not needed) |
| Space Quest I VGA remake (SCI1.1, experimental) | `sq1vga` | `RESOURCE.MAP`, `RESOURCE.000` and the other `RESOURCE.00x` files, plus any `PATCH.*` files (the `.EXE`, `.DRV` and `DOSBOX` files are not needed). The original AGI Space Quest I stays in `sq1` |
| Space Quest IV (SCI1.1 CD, experimental) | `sq4` | `RESOURCE.MAP`, `RESOURCE.000`, `RESOURCE.AUD` and any `PATCH.*` files |
| Space Quest V (SCI1.1, experimental) | `sq5` | `RESOURCE.MAP`, `RESOURCE.000`, `RESOURCE.AUD`, `RESOURCE.MSG`, `MESSAGE.MAP`, plus `*.V56`/`*.P56`/`*.SCR`/`*.HEP`/`*.FON` patch files |
| Laura Bow: The Colonel's Bequest (SCI0, experimental) | `lb1` | `RESOURCE.MAP`, `RESOURCE.001` - `RESOURCE.010` |
| Laura Bow 2: The Dagger of Amon Ra (SCI1, experimental) | `lb2` | `RESOURCE.MAP`, `RESOURCE.000`, `RESOURCE.MSG`, `MESSAGE.MAP`, `*.MSG` |
| The Castle of Dr. Brain (SCI1, experimental) | `drbrain` | `RESOURCE.MAP`, `RESOURCE.000` - `RESOURCE.002` |
| Manhunter: New York (AGI v3, experimental) | `mh1` | `MHDIR`, `MHVOL.0` - `MHVOL.12`, `OBJECT`, `WORDS.TOK` |
| Manhunter 2: San Francisco (AGI v3, experimental) | `mh2` | `MH2DIR`, `MH2VOL.0` - `MH2VOL.15`, `OBJECT`, `WORDS.TOK` |
| Police Quest III (SCI1 EGA, experimental) | `pq3` | `RESOURCE.MAP`, `RESOURCE.000` - `RESOURCE.004`, plus `*.SCR`/`*.TEX`/`*.V56` patch files |
| Gold Rush! (AGI v3, experimental) | goldrush | GRDIR, GRVOL.0 - GRVOL.2, OBJECT, WORDS.TOK |
| Police Quest II (SCI0, experimental; Steam collection `pq2` folder) | `pq2` | `RESOURCE.MAP`, `RESOURCE.001`, `RESOURCE.002`, `RESOURCE.003`, `PATCH.000`, `PATCH.101` (the `.EXE`, `.DRV` and `DOSBOX` files are not needed) |
| Police Quest I (AGI, experimental; copy the contents of the `EGA` folder of the Steam collection, not the VGA remake in the parent folder) | `pq1` | `LOGDIR`, `PICDIR`, `VIEWDIR`, `SNDDIR`, `OBJECT`, `WORDS.TOK`, `AGIDATA.OVL`, `VOL.0`, `VOL.1`, `VOL.2` |
| Space Quest II (AGI, experimental; same files as SQ1) | `sq2` | `LOGDIR`, `PICDIR`, `VIEWDIR`, `SNDDIR`, `OBJECT`, `WORDS.TOK`, `AGIDATA.OVL`, `VOL.0` (+ `VOL.1`, `VOL.2`) |
| Space Quest I (AGI, experimental) | `sq1` | `LOGDIR`, `PICDIR`, `VIEWDIR`, `SNDDIR`, `OBJECT`, `WORDS.TOK`, `AGIDATA.OVL`, `VOL.0` (+ `VOL.1`) |

## Shared

- `/sdcard/otr/sf2/` – a General MIDI SoundFont (`.sf2`) used for the music of
  DOTT, Monkey Island 2 and Indy 4 (iMUSE). Loom, Monkey Island 1 and Indy 3
  do not need it (Indy 3 plays AdLib music through the built-in OPL emulator).
- MT-32 ROMs (`MT32_*.ROM`) and unused `Track*` files can stay on the card;
  they are ignored.
- Chips Challenge lives in the game library (`/sdcard/games/<category>/chips/` with `game.ini` `type=chips`).

## Notes

- Copy protection: the Steam/CD releases above are expected to run without
  manual look-ups. See `docs/NEW_GAME_CHECKLIST.md` for how to check a new game.
- Listing is decided when the Adventures menu opens; add or remove a folder
  and reopen the menu.
- Hardware-verified status of each game is tracked in `docs/ADVENTURE_TODO.md`
  and `docs/SCUMM_FEASIBILITY.md`.
