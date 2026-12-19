# Checklist: porting a new adventure/classic game

Go through this before implementing, and record the answers in the game's
section of `docs/SCUMM_FEASIBILITY.md` (or the matching engine doc).

## 1. Files on the SD card
- Exact list of files in the owner's copy (Steam/GOG/CD/floppy differ).
- Which are needed: index/data files, `.exe` (some Steam builds keep the
  index in the exe, e.g. Indy3), speech/sound files, CD audio tracks.
- Language/version detection: does the engine detect the owner's version?
- Save file name/target (e.g. Indy4 saves as `atlantis`). Verify save + load.

## 2. Copy protection
- Does the game ask a manual/code-wheel question? Look it up in the manual
  and note whether the Steam/GOG release removed it (MI2 and MI1 code
  wheels, Zak, SQ/PQ manual lookups).
- If it stays: on-screen keys for the answer (digits, letters, Enter,
  Backspace) and a documented answer table.

## 3. Audio
- Music format: MIDI (SoundFont) / AdLib-OPL (`Player_AD`, DOSBox OPL) /
  digital CD tracks / iMUSE / MT-32-only.
- Speech: format (VOC/MP3/OGG/FLAC), decode cost and stack/PSRAM needs.
- Sound effects: separate channel or inside the music stream.
- Check that all three are heard on hardware.

## 4. Input / on-screen controls
- Mouse only (pointer pad + L/R buttons)?
- Keyboard-only parts: fistfights (Indy3), code entry, Loom distaff notes,
  function keys for save/load/skip/pause, `.`/Esc for skipping cutscenes.
- Mini-games with their own keys (fights, insult sword fighting is menu,
  Chips/Yatzy-style games).
- Controls must sit under the picture; tapping the picture is not enough.

## 5. Display
- Native resolution, aspect ratio, scaling to the picture area, rotation.
- Verb/inventory UI usable by touch (verb shortcuts for DOTT).

## 6. Resources
- Internal RAM/stack limits (engine task ~20 KB stack), PSRAM allocations.
- SD reads must never happen in the audio callback.
- Load times, large-file handling, crash/Guru dump from first boot.

## 7. Delivery
- Version bump + CHANGELOG, docs, language strings (en/sv).
- Owner-verified results only: starts, picture, sound, speech, saves,
  controls, copy-protection step, end of a full scene.
