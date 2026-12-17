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
// Same for another ScummVM engine: runner replaces the Sky engine body on the engine task, required lists the
// file names that must exist in dataDir (null-terminated; may be null). The generic frame, pointer, audio and
// save plumbing below then serves that engine.
using EngineRunner = void (*)();
bool startEngine(const char *dataDir, EngineRunner runner, const char *const *required);
// Asks the engine to quit and waits (bounded) for the task to finish.
void stop();
// Adds the engine audio (mono, 22 050 Hz, 16-bit scale) to acc; meant as the board mixer's external
// source while a game runs. Safe to call when no engine is running.
void audioRender(int32_t *acc, int n, int gainQ8);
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
void pressKey(int ascii);   // queue a keyboard key (SCUMM games: Loom's c d e f g a b C notes)
void setFast(bool on);
void setPaused(bool on);

// Audio settings, effective immediately: volumes 0..100 (0 = off) and subtitles (always shown without speech data).
void setAudio(int sfxVol, int speechVol, int musicVol, bool subtitles);
// Synthesizer for the game's General MIDI music. The caller keeps it alive until after stop(); every call
// happens under the music lock (the audio callback or the engine task). Pass nullptr to detach.
class MidiOut {
public:
    virtual ~MidiOut() {}
    virtual void send(uint8_t status, uint8_t d1, uint8_t d2) = 0;
    virtual void reset() = 0;
    virtual void render(int32_t *acc, int n, int gainQ8) = 0;
};
void setMidiOut(MidiOut *out);
// Save games. The engine keeps its own save format (the ScummVM revision-6 layout without the control panel).
// A save directory must be set before start(); the engine then loads <dir>/auto.sav at startup if it exists and
// autosaves every few minutes. Requests run on the engine task at the top of its loop.
constexpr int SAVE_SLOTS = 6;  // manual slots 1..SAVE_SLOTS; slot 0 is the autosave
void setSaveDir(const char *dir);
bool slotPath(int slot, char *out, size_t cap);   // false when no directory is set or slot is out of range
bool requestSave(int slot);                       // false when another request is still pending
bool requestLoad(int slot);                       // slot -1 starts a new game
// 0 = nothing finished, 1 = done, -1 = failed, -2 = not possible right now (choosing, terminals, last rooms).
int takeResult();

}  // namespace OtrSky
