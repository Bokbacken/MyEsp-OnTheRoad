// Commander Keen 1-3 on the device: CloneKeen (GPL) running in its own task against a small SDL shim.
#pragma once
#include <cstdint>

namespace OtrKeen {

constexpr int W = 320;
constexpr int H = 240;

enum class State { Idle, Running, Ended, Failed };

// dataDir holds the episode's original game files; episode is 1..3.
bool start(const char *dataDir, int episode);
void stop();
State state();
const char *message();   // last error / missing-file text, valid after Failed or Ended

// Copies the latest 8-bit frame (W*H) and RGB palette (768 bytes). Returns true if it changed since seq.
bool copyFrame(uint8_t *pix, uint8_t *pal768, uint32_t &seq);

// Key events use SDL 1.2 key codes (see components/otr_keen/port/SDL.h).
void key(int sym, bool down);

// Mixer source: adds the PC-speaker sounds at 22 050 Hz mono.
void audioRender(int32_t *acc, int n, int gainQ8);

}  // namespace OtrKeen
