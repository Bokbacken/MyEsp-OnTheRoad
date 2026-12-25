#pragma once

namespace UiTim {
// Runs The Incredible Machine from /sdcard/otr/tim/ in the DOS emulator (experimental).
void show();
// Runs another DOS program: id is the game-mode id, dir the SD folder, exe the program inside it.
void showGame(const char *id, const char *dir, const char *exe);
}
