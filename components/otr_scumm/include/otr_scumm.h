#pragma once
// LucasArts SCUMM games (ScummVM engines/scumm, GPL-2+) on the shared headless engine plumbing of otr_sky.
// Frame, cursor, pointer, pause, save-directory and stop() are the OtrSky functions.

namespace OtrScumm {

// Starts Loom (v4 CD layout: 000.LFL, 901..904.LFL, DISK01.LEC) from dataDir. False when files are missing.
bool startLoom(const char *dataDir);

// Starts Day of the Tentacle (v6: TENTACLE.000/.001) from dataDir. Without sound; the speech file is not read yet.
bool startTentacle(const char *dataDir);

}  // namespace OtrScumm
