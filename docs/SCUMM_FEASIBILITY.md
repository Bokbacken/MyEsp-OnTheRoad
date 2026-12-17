# LucasArts SCUMM games (Loom CD, Day of the Tentacle CD) feasibility on ESP32-P4

Status: **desk study only**. No code, no build and no measurement on the P4 or a host yet. Source
sizes come from the ScummVM `engines/scumm` tree (master, 453 files, 8.0 MB). Everything about
RAM, speed and data layout below is an estimate or recollection of ScummVM behaviour and must be
verified with a host prototype first, as was done for BASS (`docs/SKY_FEASIBILITY.md`).

## Games and engine versions

| Game | Owner's copy | SCUMM version | Display | Music | Speech |
|---|---|---|---|---|---|
| Loom | CD (VGA talkie) | v4 | 320x200, 256 colours | MIDI (Roland/AdLib data) through iMUSE-style drivers | CD speech |
| Day of the Tentacle | CD | v6 | 320x200, 256 colours | iMUSE MIDI (not the digital iMUSE of Dig/Full Throttle) | CD speech, large `monster.sou` |

Both use one ScummVM engine (`engines/scumm`). Day of the Tentacle also contains the full
Maniac Mansion (v5-style script in a v6 container), which comes along without extra work.

## Size of the engine compared with BASS

| | BASS (`engines/sky`) | SCUMM (`engines/scumm`) |
|---|---|---|
| Source in tree | 0.7 MB, 46 files | 8.0 MB, 453 files in total |
| Subset needed | everything | about 1.5-2 MB of source (see below) |
| Heap measured/expected | 1.55 MB (measured, host) | unknown, estimate 1-3 MB for v4/v6 |

The 8 MB total is misleading: most of it is games and features we do not need.

- **Exclude:** `he/` (1.8 MB, Humongous Entertainment), `insane/` (1.5 MB, Full Throttle/Rebel),
  `smush/` (SMUSH video, not used by Loom or DOTT), `macgui/`, `m68k/`, NES/PC-Engine/C64/Apple II
  players, FM-Towns/Amiga/Mac drivers, `imuse_digi/` (digital iMUSE, v7+), `debugger/`, the
  `detection*` tables (91 KB MD5 table) and the GUI/dialog code (`gfx_gui`, `dialogs`).
- **Keep:** the 109 top-level files (2.8 MB, including HE-only files that must be stubbed or excluded),
  `imuse/` (MIDI iMUSE, 0.3 MB) with the MIDI driver (`drivers/midi.cpp`), plus the VOC/sound path.
  After removing the `he`/`v7`/`v8` script files and the unused versions the practical set is
  roughly `scumm.cpp`, `script_v5/v6.cpp`, `gfx.cpp`, `actor.cpp`, `akos.cpp`, `costume.cpp`,
  `object.cpp`, `room.cpp`, `charset.cpp`, `string.cpp`, `verbs.cpp`, `resource*.cpp`,
  `sound.cpp`, `saveload.cpp`, `input.cpp`, `palette.cpp` and `imuse/*`.
- Expect compile-time entanglement: `scumm.cpp` and `gfx.cpp` contain `#ifdef`-guarded
  code for many versions; the `ScummEngine` class is one very large class (`scumm.h`, 64 KB).
  Building with only v4-v6 enabled should be possible with the ScummVM `ENABLE_SCUMM_7_8` and
  `ENABLE_HE` defines turned off.

## Differences that matter on the P4

### Loom (v4)
- Smallest SCUMM target; scripts are simple, the original ran in far less than 1 MB.
- No verbs on screen. The player plays "drafts" on a staff with the mouse. Touch input should work,
  but the draft staff is small; it needs a larger, touch-friendly staff and a visible list of known drafts.
- Fits the existing pointer model (tap = left click, hold = right click is not needed).

### Day of the Tentacle (v6)
- Larger resource set and more actors, so heap and CPU are higher than Loom and BASS.
- Verb/inventory interface (nine verbs plus an inventory strip); touch needs the same help as BASS:
  a fine-aim pad and likely quick buttons for inventory and "use X with Y".
- Cutscenes use scripted animation, not SMUSH video, so no video decoder is required.
- Speech lives in `monster.sou` (hundreds of MB, VOC with Creative compression in the CD release).
  ScummVM reads it with random access. The decoder must handle the compressed VOC format;
  check it on the owner's actual files (some CD releases are already repacked).

## Resource handling and memory

- SCUMM does not map the game files; it loads rooms, scripts, costumes and sounds into a heap
  of fixed size (ScummVM `ResourceManager` with its own garbage collector), and
  `CONFIG_SPIRAM_USE_MALLOC` already places allocations above 4 KB in PSRAM. Expect heap
  use in the low megabytes; PSRAM is ample.
- The v4/v6 index files (`*.LFL`, `*.00x`, `tentacle.000/001`) are read with `Common::File`,
  so the existing FatFs-backed `Common::File` of `otr_sky` is reusable.
- Per-room load times from the SD card are unknown; the BASS experience (data read through
  file handles without pre-load) was acceptable but is no proof for SCUMM.

## Audio

- **Effects and speech:** VOC samples; a VOC decoder plus the mixer exists in the BASS port
  (`sky_audio.cpp`) for raw PCM and can be extended; ScummVM's `Audio::` mixer could be shimmed instead.
- **Music:** iMUSE (`imuse/`) drives a MIDI driver. Our `OtrSky::MidiOut` abstraction and GM
  synth (SoundFont, `Sf::Synth`) can serve as the MIDI backend. The data is written for
  Roland MT-32/GM-like patches in the CD version, and the instrument mapping used for BASS
  (MT-32 to GM) is reusable. iMUSE sends sysex and controller messages that our `GmChannel`
  does not handle yet.
- **Risk:** low-latency timing. iMUSE expects a 100 Hz-ish timer callback; BASS polled at 50 Hz.

## Input and UI (reusable from BASS)

Reusable: landscape layout with the 320x200 picture at 2x in the upper-left, side column of buttons,
fine-aim pad, Save/Load/Settings dialogs, per-player save directory, settings screen.
New: verb/inventory shortcuts for DOTT, the draft staff helper for Loom, and a way to skip
cutscenes (`Esc` in SCUMM).

## Risks (largest first)

1. **Engine entanglement and build size:** pulling the SCUMM subset out of ScummVM may drag in
   far more of the Common layer (`Graphics`, `Audio`, `Common::` containers, `ConfMan`) than BASS did.
2. **Frame rate:** SCUMM redraws dirty rectangles with a virtual screen composed from
   several strips; at 2x scaling plus the cursor the P4 should cope, but measure it.
3. **RAM headroom with the synth loaded:** the SoundFont is loaded fully into memory for BASS;
   DOTT's own heap comes on top.
4. **Speech format:** the compressed VOC variants in `monster.sou`.
5. **Save compatibility and `saveload.cpp`:** relies on ScummVM serialization; keep `ScummVM` save
   format and add our own per-player directory.
6. **Licence:** GPLv2+, same as BASS; private use only unless that changes.

## Proposed plan

1. **Host prototype (no hardware):** build a trimmed `engines/scumm` on the PC against a minimal
   `OSystem`, headless, as was done for BASS. Targets: Loom CD first, then DOTT. Measure source
   subset, 32-bit `-Os` code size, peak heap, and whether room loading works with real files.
   This answers risks 1 and 3 before any firmware work.
2. **Loom on the P4:** `components/otr_scumm` (or an extension of `otr_sky`'s port layer), launch
   from the Pastimes page, pointer and button column from the BASS UI, no audio first.
3. **Effects and speech**, then **music** through the existing GM synth.
4. **Day of the Tentacle:** same component, verb shortcuts, speech from `monster.sou`.

Not started. Needs from the owner: the exact file lists of the Loom CD and DOTT CD copies on disk
(names and sizes of `*.LFL`, `*.000`, `*.001`, `monster.sou`, `*.exe`), to confirm the version and the
layout of the speech file.
