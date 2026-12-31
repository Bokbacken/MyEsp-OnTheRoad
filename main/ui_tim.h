#pragma once

#include <stdint.h>

#include "game_ini.h"

namespace UiTim {
struct Options {
    uint32_t clockIps = 0;   // emulated clock in instr/s; 0 = default
    uint32_t fixes = 0;      // GameIni::DosFix bits
    char optimize[64] = "";   // .opt file in the game folder (game.ini optimize=)
    char args[64] = "";      // command tail for the program (game.ini args=)
    int mouseSpeed = 100;      // game.ini sensitivity=, percent
    int extMouseSpeed = 100;   // game.ini extmouse=, percent
    bool showMips = true;      // game.ini mips=off hides the MIPS counter
    int logLevel = 0;          // game.ini log=: 0 off, 1 basic, 2 debug
    bool hidePointer = false;  // game.ini pointer=off
    bool buttons = false;    // touch buttons for a platformer instead of mouse emulation
    GameIni::Layout layout;  // picture area and touch buttons (presets already applied)
};
// Runs a DOS program in the emulator (experimental): id is the game-mode boot id, dir the SD folder, exe the
// program inside it. Called from the game library (game.ini).
void showGame(const char *id, const char *dir, const char *exe, const Options &opt);
}
