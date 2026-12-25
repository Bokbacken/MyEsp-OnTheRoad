#pragma once
#include <stdint.h>

// Minimal mono OPL2 (AdLib) synth on top of the ScummVM DOSBox DBOPL core, for the DOS emulator.
// Not thread safe: callers serialise writes and generation.
extern "C" {
void *otrOplCreate(uint32_t rate);
void otrOplWrite(void *chip, uint8_t reg, uint8_t val);
void otrOplGenerate(void *chip, int32_t *out, int n);
void otrOplDestroy(void *chip);
}
