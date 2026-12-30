// DOS program (The Incredible Machine) on the device: the otr_dos emulator in its own task.
#pragma once
#include <cstdint>

namespace OtrTim {

constexpr int W = 640;
constexpr int H = 480;   // the program uses 400..480 of these rows

enum class State { Idle, Running, Ended, Failed };

// dataDir holds the game files; exe is the program to run (e.g. "TIM.EXE").
// clockIps: emulated clock in instructions per second (0 = default 4 M); an NNN.ips file in the folder still overrides it.
bool start(const char *dataDir, const char *exe, uint32_t clockIps = 0, uint32_t fixes = 0, const char *args = "", int logLevel = 0, const char *optFile = "");   // fixes: GameIni::DosFix bits (1 = full 64-colour EGA DAC, 2 = ignore page select, 4 = honour CGA ports 3D8/3D9)
void stop();
State state();
const char *message();

// Copies the latest frame (W*H 8-bit indices into pal) and the 8-bit RGB palette (768 bytes). Rows is the visible
// height. Returns true if it changed since seq.
bool copyFrame(uint8_t *pix, uint8_t *pal768, int &rows, uint32_t &seq);

// Mouse position in frame pixels (x 0..W-1, y 0..rows-1) and buttons (bit0 left, bit1 right).
void mouse(int x, int y, int buttons);
void key(uint8_t scancode, uint8_t ascii, bool down);

// Mixer source: PC speaker square wave at 22 050 Hz mono.
void audioRender(int32_t *acc, int n, int gainQ8);

// Emulated MIPS over the last second, for the status line.
int mips10();

// Appends one line to this run's performance log (/sdcard/otr/perf/<game>_<version>_<date-time>.log); no-op when no log is open.
void perfNote(const char *line);

}  // namespace OtrTim
