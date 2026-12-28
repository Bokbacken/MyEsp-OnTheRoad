#pragma once

namespace UiChips {
// Start page for Chip's Challenge. `dir` is the game library folder whose subfolders are the level sets and `bootId` its
// library id (enters game mode); both null = redisplay the start page of the running game.
void show(const char *dir, const char *bootId);
}
