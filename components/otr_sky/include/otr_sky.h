#pragma once
// Beneath a Steel Sky (ScummVM engines/sky, GPL-2+) running headless on the device.
// The engine runs in its own task; the UI polls frames and feeds pointer input. No audio.
#include <stddef.h>
#include <stdint.h>

namespace OtrSky {

constexpr int WIDTH = 320;
constexpr int HEIGHT = 200;
constexpr size_t PIXELS = size_t(WIDTH) * HEIGHT;

enum class State : uint8_t { Idle, Loading, Running, Ended, Failed };

// Starts the engine task with sky.dsk/sky.dnr/sky.cpt read from dataDir. False if it cannot start
// (a task is already running, data files missing, no memory); failReason() then says why.
bool start(const char *dataDir);
// Asks the engine to quit and waits (bounded) for the task to finish.
void stop();
State state();
const char *failReason();

// Copies the latest frame (8-bit indices + 256 RGB triplets) when its sequence number differs from
// *seq, updates *seq and returns true. Cheap when nothing changed.
bool copyFrame(uint8_t *pixels, uint8_t *palette, uint32_t *seq);

// The engine's mouse cursor sprite (8-bit palette indices, key colour is transparent). The UI draws it at the
// pointer position because the headless OSystem has no hardware cursor.
constexpr int CURSOR_MAX = 48;
struct Cursor {
    int w = 0, h = 0, hotX = 0, hotY = 0;
    uint8_t key = 0;
    bool visible = false;
    uint8_t px[CURSOR_MAX * CURSOR_MAX] = {};
};
bool copyCursor(Cursor &out, uint32_t *seq);  // true when the cursor changed since *seq

// Pointer in game coordinates (0..319, 0..199). A click is delivered on the next engine tick after
// the move; the left button is the primary action, the right button looks at things.
void pointerMove(int x, int y);
void pointerClick(bool right);
void pointerHold(bool down);

// The engine's keyboard shortcuts as buttons: skip the current spoken/text line (the space-bar action), fast mode
// (Ctrl-F) and pause (P). Escape (skip intro) is not needed because the intro is always skipped.
void skipLine();
void setFast(bool on);
void setPaused(bool on);

}  // namespace OtrSky
