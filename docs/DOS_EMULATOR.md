# DOS emulator (experimental)

`components/otr_dos` runs real-mode DOS programs on the ESP32-P4. First target: The Incredible Machine (TIM).

## Layout

- `otr_x86.*`: 8086/186-class interpreter (`Cpu`), memory hooks for VGA at A0000-BFFFF.
- `otr_dos.*`: HLE of DOS (INT 21h file/memory/exec), BIOS (INT 10h/16h/1Ah), planar VGA mode 12h (write modes 0-3,
  latches, CRTC start/line compare, attribute palette), INT 33h mouse, PIT/PC speaker. OPL is only reported through a
  callback (not rendered). There is no Sound Blaster.
- `port/tim_port.cpp` + `include/otr_tim.h`: runs the emulator in a pinned task (1 MB DOS memory + 256 KB VGA planes in
  PSRAM), publishes a 640x480 indexed frame when video memory changes (at most ~10 times a second), paced to the device port's `Dos::ips` (1.5 MIPS) so game timers run at
  real speed when the device is fast enough.
- `main/ui_tim.cpp`: landscape view, touchpad (drag moves the pointer with speed-dependent gain, tap clicks, tap-then-drag holds the button; right button while "R" is on), Esc button, MIPS readout.

## Data

Copy the original game files (`TIM.EXE`, `RESOURCE.*`, `*.CFG`, ...) to `/sdcard/otr/tim`. Files the game probes and
does not find (`VM.OVL`, `*.PAL`, ...) are normal.

## Host tools and tests

- `tools/dosrun.cpp`: `dosrun <root> <exe> [M-instr] [frame.bmp] [script] [ips]`; script events `AT:cX,Y`, `AT:mX,Y`,
  `AT:kSSAA` (AT in millions of instructions).
- `tests/test_x86.cpp`, `tests/test_dos.cpp`: run in `build.yaml`.

## Status

Host runs reach the title screen and the Puzzle 1 tutorial. P4 speed, touch feel and sound are not hardware-verified.
Known gaps: bottom score strip looks odd, no BLE keyboard yet, the planar write path is a virtual call per byte.
