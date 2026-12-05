#pragma once

#include <cstdint>
#include "app_players.h"
#include "game_stats.h"

// Player choice and statistics screens shared by the pastimes. One Session per game; the
// statistics live in an FFat file per game and the guest (id 0) is never recorded.
namespace GamePlayers {

struct Session {
    const char *file;   // e.g. "/hitori_stats.bin"
    const char *tag;    // log tag
    bool chosen = false;
    uint16_t id = 0;
    char name[PLAYER_NAME_CAP] = "";
};

// Shows the player picker; `done` runs after a player (or guest) was chosen.
void pick(Session &s, void (*done)());
void begin(Session &s, uint16_t playerId, unsigned level);
void win(Session &s, uint16_t playerId, const GameStats::Result &r);
// Statistics screen for the chosen player; `back` returns to the game's menu.
void showStats(Session &s, unsigned levels, const char *(*levelName)(unsigned), void (*back)());

}  // namespace GamePlayers
