// game_mode.h - reboot into a lean "game mode" for the memory-hungry ScummVM pastimes.
//
// Normal mode runs Wi-Fi (esp_hosted to the C6), TLS, the web server and the update check, which leaves
// only a small, fragmented internal heap. Game mode is a one-shot boot flag in NVS: the next boot skips
// all networking and opens the requested game directly; leaving the game reboots into normal mode.
// A crash in game mode therefore also returns to normal mode, because the flag is consumed at boot.
#pragma once
#include <stddef.h>

namespace GameMode {

// Reads and clears the boot flag. Call once, early in app_main. Copies the game id ("loom", "sky").
bool consumeBootFlag(char *game, size_t cap);

// True when this boot is a game-mode boot.
bool active();

// In normal mode: stores the flag and reboots into game mode (returns true; the call does not return in
// practice). In game mode: returns false so that the caller starts the game directly.
bool enterFor(const char *game);

// Game mode only: reboots into normal mode. Does nothing in normal mode.
void leaveToNormal();

}  // namespace GameMode
