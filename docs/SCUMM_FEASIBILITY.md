# LucasArts SCUMM games (Loom CD, Day of the Tentacle CD) feasibility on ESP32-P4

Status: desk study plus a first **host compile survey** (below). The engine has not been run, on a
host or on the P4. Source sizes come from the ScummVM `engines/scumm` tree (master, 453 files,
8.0 MB). RAM, speed and data-layout statements are estimates or recollection of ScummVM behaviour
until a host run exists, as was done for BASS (`docs/SKY_FEASIBILITY.md`).

## Owner copies (file lists reported 2026-12-17)

- **Loom** (Steam-style CD): `000.LFL`, `901..904.LFL`, `DISK01.LEC` (4.1 MB), `LOOM.EXE`,
  `Track1.ogg` (38 MB). SCUMM v4 with a single `.LEC` data file; the CD music/audio lives in the
  Ogg track(s). ScummVM plays such tracks through CD-audio emulation; it needs an Ogg Vorbis
  decoder and we do not know yet which part of the game uses `Track1.ogg` (music or audio drama).
- **Day of the Tentacle** (CD): `TENTACLE.000` (7.9 KB), `TENTACLE.001` (11.4 MB), `monster.sof` (95 MB),
  `MT32_CONTROL.ROM`, `MT32_PCM.ROM`. SCUMM v6.   `monster.sof` is the compressed speech
    file produced by ScummVM Tools (instead of `monster.sou`). In ScummVM the extension `.sof` means
    **FLAC** (`.sog` is Vorbis, `.so3` MP3), so speech needs a FLAC decoder, not the Vorbis one used
    for Loom; to be confirmed against the file header.
    **0.27.3:** DOTT starts as a v6 engine without sound and speech (subtitles only); music (iMUSE through
    the GM synth) and the FLAC speech are the next steps. The MT-32 ROMs are only for MT-32 emulation and are not needed; music would use
  the General MIDI synth, as in BASS.

## Host compile survey (2026-12-17)

Method: the ScummVM tree at `a591c649`, `g++ -m32 -std=c++11 -Os -fno-exceptions -ffunction-sections`,
with `ENABLE_SCUMM` defined and HE/v7/v8 not. Only the objects were compiled; nothing was linked into
a running program.

- 41 of 42 selected files compile without changes: all v3-v6 script/object/actor/costume/gfx/room/
  resource/sound/saveload code plus the MIDI iMUSE (`imuse.cpp`, `imuse_part`, `imuse_player`,
  `instrument`, `sysex_scumm`, `drivers/midi`). The only failure, `charset.cpp`, references
  `Graphics::FontTowns` (FM-Towns font) and needs that branch removed.
- Code size (x86 32-bit `-Os`): **629 KB text, about 1 KB data**. Largest: `scumm` 67 KB, `script_v5` 55 KB,
  `script_v6` 47 KB, `actor` 41 KB, `gfx` 40 KB, `saveload` 37 KB. Compare 133 KB for BASS.
  This excludes `charset`, the `Engine` base class and the Common/Graphics/Audio support code, and
  RISC-V code is usually somewhat larger. Flash is probably still fine, but check the OTA slot
  before committing to it.
- Linking the objects together leaves about 680 undefined symbols. Most belong to code that was left out on
  purpose and need a stub or an `#ifdef` (v2 engine, `MacGui`, HE and Towns classes, `GUI::Dialog`
  and `ScummDialog`, `SoundSE`). The rest is the shared layer: `Common::ReadStream`/`File`/`Path`/`String`,
  `ConfigManager`, `MacResManager`, `Graphics::Surface`/`CursorManager`, `Serializer`, `RandomSource`
  and the `Engine` base class. Most of these are already vendored in `components/otr_sky/scummvm`.
- Missing build prerequisites found: `backends/audiocd`, `backends/keymapper` and `backends/plugins`
  headers are pulled in by `scumm.h`/`soundcd.h`/`input.cpp`/`base/plugins.h` and have to be stubbed.
- Conclusion: no show-stopper found, but SCUMM is a real port of about the size of a second BASS
  integration plus the stub work above. The unresolved items are the run-time ones: heap, frame
  rate, room load time, Vorbis decoding and the Loom CD track usage.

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

1. **Host prototype (no hardware), next:** (compile survey done, see above; remaining: stubs, link, run) build a trimmed `engines/scumm` on the PC against a minimal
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

## Host prototype result (2026-12-17)

A headless x86-64 build of the selected SCUMM sources runs the owner's Loom files (loose `000.LFL`, `901..904.LFL`, `DISK01.LEC`) through the real engine main loop and renders the difficulty menu (STANDARD / PRACTICE / EXPERT) at 320x200. 3000 frames took about 1.3 s on the PC with a virtual clock. Not run on the device.

What the port must provide (stubs in the prototype):
- `Engine` base, `OSystem` (screen, palette, events, timer, mixer, CD manager), an FS factory.
- An `Archive` over the SD directory registered in SearchMan, because the engine opens files through it. v4 file names are lowercase (`000.lfl`, `disk01.lec`); FAT is case-insensitive.
- Loose-file Loom uses `kGenRoomNum` (`%03d.LFL`), not the Steam sub-range variant.
- `setupMusic` must skip `MidiDriver::detectDevice`; keymapper, `getMetaEngine`, dialogs and FM-Towns font code are bypassed.
- Loom Steam has no speech and no MIDI; music is CD audio from `Track1.ogg`, so an Ogg Vorbis decoder (stb_vorbis) is required in the CD manager.

Still unmeasured: peak heap, real RISC-V code size (CI only), room-load time on the P4, input to get past the intro.
## Indiana Jones 3 and 4

- Indy 3 is SCUMM v3 (ScummEngine_v3, Steam data: `%02d.LFL` plus `Indiana Jones and the Last Crusade.exe`, which holds the index; AdLib music and effects through `Player_AD` and a DOSBox OPL2 emulator, no SoundFont) in `/otr/indy3/`. Indy 4 is v5 with iMUSE via the SoundFont synth, in `/otr/indy4/`.
- Indy 4 speech (`monster.so3`) is MP3, decoded per line to PSRAM by `port/scumm_mp3.cpp` (dr_mp3). `USE_MAD` is defined for `sound.cpp` only.
- Status: built by CI, not yet verified on hardware (see `docs/ADVENTURE_TODO.md` if tracked there).

## Monkey Island 1 and 2 (v5)

- Both are SCUMM v5 (ScummEngine_v5, DOS detection fields in scumm_runner.cpp). Files: /otr/monkey/ (MONKEY.000/.001, CD music as Track*.fla or .ogg) and /otr/monkey2/ (MONKEY2.000/.001).
- MI1 CD music: scumm_cd.cpp streams FLAC with dr_flac in the same decoder task as Ogg.
- MI2: iMUSE MIDI through the same OtrMidiDriver/SoundFont synth as DOTT (MT_GM in setupMusic).
- Status: not hardware-verified.

## Space Quest I and II (AGI)

- Both use ScummVM's AGI engine inside `otr_scumm` (`startAgi(game, dir)`), data in `/otr/sq1/` and `/otr/sq2/` (VOL.*, LOGDIR/PICDIR/SNDDIR/VIEWDIR, OBJECT, WORDS.TOK). SQ1 is interpreter 2.440, SQ2 is assumed 2.936.
- Input is the on-screen key strip plus a typing dialog (printable ASCII, arrows 17..20, Enter, Esc). Audio is the PCjr three-voice emulation (`music_driver` must be "auto").
- Port requirements found the hard way: `Engine::getTotalPlayTime()` must advance (otherwise the interpreter never runs a cycle: black screen), and the PCjr generator must mix active voices when the mixer pulls small buffers (otherwise repeated growl).
- Status: SQ1 owner-verified for picture, typing and sound; SQ2 owner-confirmed working. Arrows and save/load not yet reported.

## SCI (Police Quest 1 EGA and later) - groundwork findings (2026-12-20)

- ScummVM's `engines/sci` (origin commit a591c649, same as the vendored tree) is about 190 files / 5 MB of source without SCI32. Needed beyond the engine: `common/span.h`, `common/compression/dcl.*` (script/resource decompression), and AdLib/PCjr sound drivers (OPL emulation already exists for Zak).
- Must be stubbed or removed: `console.*` (GUI debugger, AVI/Coktel video), `dialogs.*`, `kvideo.cpp` and `video/` (SEQ/AVI), Mac code (`macfont`, `maciconbar`, `graphics/maccursor.h`, `common/macresman.h` uses in `kfile.cpp`, `cursor.cpp`, `sci.cpp`), SJIS/Korean fonts, PC-98 graphics and sound drivers, `gui/saveload.h` and `gui/error.h` uses (save/load chooser in `kfile.cpp` and `guest_additions.cpp`; SCI games should use their own in-game save dialog), `engines/advancedDetector.h` in `sci.cpp` (the runner supplies the game id and platform instead of detection).
- Plan: vendor into `components/otr_scumm/scummvm/engines/sci`, host `-fsyntax-only` check of every file (as for AGI), then CI. Start with SCI0 EGA (PQ1 EGA, SQ3) with AdLib/PCjr sound; PQ1 VGA remake and SCI1+ games follow.
- Status (step 1 done, 0.29.27): the SCI0/SCI1 subset is vendored in `components/otr_scumm/scummvm/engines/sci` (77 .cpp files) and host `-fsyntax-only` clean. Left out: SCI32, `console`, `script_patches` (1.3 MB), `guest_additions`, `tts`, `kvideo`, Mac, SJIS/Korean, PC-98, Amiga/Mac, Casio, CMS, FB01, FM Towns and MT-32 drivers (only AdLib and PCjr are kept). Shim headers (`gui/error.h`, `gui/saveload.h`, `graphics/maccursor.h`, `graphics/korfont.h`, `engines/advancedDetector.h`) replace the GUI/detection dependencies, and `common/span.h` and `common/compression/dcl.*` were added. Nothing references the engine yet, so it is not linked and costs no flash.
- Still missing before a game can run (from the host symbol check): `Sci::Console`, debug hooks, `GuestAdditions`, `ScriptPatcher`, `SciTTS`, `kShowMovie`, Mac font/icon bar, SJIS/Korean fonts, the removed sound-driver factories, `Audio::makeAIFFStream`/`makeMacSndStream`/`makeLoopingAudioStream`/`makeRawStream`, and `SciEngine` members from `metaengine.cpp` (save/load hooks, `hasFeature`). Next steps: a `sci_stubs.cpp` for these, then a runner entry (`startSci`) that supplies the game id and platform and a framebuffer path like AGI, then PQ2 (SCI0, `RESOURCE.00x`) as the first target.
