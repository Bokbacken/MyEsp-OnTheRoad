# Beneath a Steel Sky (ScummVM `engines/sky`) feasibility on ESP32-P4

Status: first integration slice in v0.26.118 (`components/otr_sky`, `main/ui_sky.cpp`),
compiled by CI only and **unverified on hardware**. The measurements below are from a
host (Windows, x86-64) prototype, not from the P4.

## Integration status (v0.26.118)

- Menu: Pastimes page, card "Beneath a Steel Sky" (experimental).
- Data: `sky.dsk`, `sky.dnr`, `sky.cpt` in `/sdcard/otr/bass/` (not shipped; own copy of the game).
- Component `components/otr_sky`: vendored ScummVM subset (origin commit and the one local
  change in `LICENSE-ScummVM.txt`) plus a port layer in `port/` (OSystem shim, stdio `Common::File`,
  runner without intro/audio/control panel, stubs). Built `-std=gnu++11 -fno-exceptions -Os`;
  RTTI is kept on because two vendored files use `dynamic_cast`.
- Runtime: engine task "sky" (20 KB stack, priority 3, core 0) at the original 80 ms game tick;
  it publishes the 320x200 index frame and palette under a mutex. The LVGL timer (40 ms)
  scales it 2x in landscape (640x400 top-left, with a 160 px button column on the right: back, skip line, fast, pause) into an RGB565 canvas; the engine cursor is drawn on top.
- Memory: no special allocator; `CONFIG_SPIRAM_USE_MALLOC` already places allocations above
  4 KB in PSRAM, so engine data and the frame buffers land there.
- Input: touch is the mouse; tap = left click, hold 500 ms = right click, Back (header arrow) exits.
- Not included: audio (null mixer), intro, control panel, save/load, language selection (English data).
- Untested: everything on the device: start-up, SD reads, frame rate, stack size, relaunch after
  exit, touch accuracy, memory use, crash behaviour. Only host syntax checks and CI compilation exist.
- Known limitation: `OSystem` shim object and engine heap after a failed start are not reclaimed.

## Scope and licence

- Target: P4_43 only (ESP32-S3 support was removed in v0.26.117).
- Game: Beneath a Steel Sky, freeware floppy v1.3 from scummvm.org
  (`sky.dsk` 8.8 MB, `sky.dnr` 11 KB, plus `sky.cpt` from ScummVM's engine data).
- The engine is ScummVM code under GPLv2+. The owner uses the project privately,
  with friends, and does not sell it. Re-check the licence before any distribution.

## Findings

| Item | Result |
|---|---|
| Engine size | 46 files, about 26,000 lines, 0.7 MB source |
| Engine code | about 100 KB (142 KB with debug and text tables), x86-64 |
| Heap in steady state | about 1.55 MB (peak 1.57 MB), 64-bit host |
| Largest allocations | SkyCompact 297/311/42 KB, screen buffers 64 KB, scene files 16-120 KB |
| Game data | `sky.dsk` read through a file handle, not loaded into RAM |
| Display | 320x200, 8-bit palette; fits P4 480x800 at 2x |

The engine ran headless against a minimal custom `OSystem`, loaded the game and
rendered the intro scene (60 and 1500 frames). Not exercised: sound, the control
panel, save/load, mouse input, frame rate, intro cutscene.

32-bit build (`-m32 -Os -fno-exceptions -fno-rtti`, x86, without the debug module): the
engine plus the host shim is about 133 KB text and 7 KB data in 18 objects; the
largest are `logic` 22 KB, `mouse` 16 KB, `ibasstext` 15 KB and `screen` 13 KB.
This excludes ScummVM's Common layer, and RISC-V code is typically somewhat larger
than x86, so treat it as a lower bound. Flash headroom in the 7 MB OTA slot is ample.

## Difficulties

- **Music:** AdLib/OPL needs an OPL emulator; CPU cost on the P4 is the main risk.
- **Sound effects:** 11 kHz raw samples; simple to play through the audio path.
- **Common layer:** `String`, `HashMap`, `ConfMan`, `FSNode` pull in about 150 KB; replace
  or trim them. Build with `-fno-exceptions -fno-rtti -Os`.
- **UI:** the control panel and save/load use ScummVM GUI and keymapper; replace with
  the device's own touch UI.
- **Files:** `Common::File` must be backed by FatFs on the SD card.

## Next steps

1. ~~32-bit `-Os` build~~ done on x86 (see above); a RISC-V build still gives the true size.
2. Platform layer: files over FatFs, 8-bit to RGB565 blit with palette, touch to mouse.
3. Audio: sound effects first, then the music path.
4. Measure `Logic::engine` and screen update time on the P4.

Result so far: feasible, no blocker found on memory. Music CPU cost and on-device
frame rate are unmeasured.
