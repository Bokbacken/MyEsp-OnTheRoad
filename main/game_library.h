// game_library.h - scans /sdcard/games/<category>/<game>/ (category.ini, game.ini); see docs/GAME_LIBRARY.md.
#pragma once

#include <vector>

#include "game_ini.h"

namespace GameLibrary {

constexpr const char *kRoot = "/sdcard/games";

struct Category {
    char folder[48] = "";
    GameIni::Entry info;
};

struct Game {
    char category[48] = "";
    char folder[48] = "";
    GameIni::Game ini;   // type/execute are resolved: a missing type is guessed, a missing execute is the only .exe/.com
};

// Visible categories (not hidden, at least one subfolder), sorted by sortorder then title.
std::vector<Category> categories();

// Visible games of one category that this firmware can start, sorted by sortorder then title.
std::vector<Game> games(const char *category);

// Loads and resolves one game. False if the folder or its game.ini cannot be used.
bool load(const char *category, const char *folder, Game &out);

// True if the firmware has a launcher for the (resolved) type.
bool supported(const Game &g);

// Absolute path of the game folder.
void gameDir(const Game &g, char *out, size_t cap);

// Boot id used for the game-mode reboot: "lib:<category>/<game>".
void bootId(const Game &g, char *out, size_t cap);
bool parseBootId(const char *id, char *category, size_t catCap, char *folder, size_t folderCap);

// Normal mode: reboots into game mode for `g` (does not return in practice). False if it could not start.
bool start(const Game &g);

// Game mode: starts the game named by the boot id. False if the id is unknown or the type has no launcher.
bool run(const char *bootId);

}  // namespace GameLibrary
