# Player profiles and statistics

Strategy shared by the pastimes. Colour Sort uses points and level unlocking
(see [COLORSORT.md](COLORSORT.md)); Sudoku, Hitori and Solitaire use
statistics only. New games should reuse this layer.

## Rules

- The player is chosen when a game is opened: guest, a new player (CharWheel) or one from the shared
  registry (`Players`). Guest never saves anything and has every level open.
- All levels stay open. Statistics are informational.
- Time counts only while the game is active (not when paused, on the game list or while the screen sleeps).
- A run where help was used counts as a win but is never a record and is excluded from averages.
  Sudoku: the solution check; Hitori: the hint; Solitaire: the hint.
- A game restored after a reboot is not credited to any player, because the saved game has no player.
  Resuming a game started by another player is not offered.

## Metrics

| Game | Level key | Moves means |
|---|---|---|
| Sudoku | variant * 4 + difficulty (16) | digits placed (notes and erasing excluded) |
| Hitori | size/level (4) | board clicks |
| Solitaire | 0 = draw 1, 1 = draw 3 | moves counted by the engine |

Per level: started, won, wins without help, best time, best moves, and sums for the averages
(over wins without help).

## Code

- `main/game_stats.h`: `GameStats::Book` (up to 100 players x 16 levels), `begin`, `win`, `valid`. Pure logic,
  tested by `tests/test_game_stats.cpp`.
- `main/game_players.*`: `GamePlayers::Session` per game (picker, FFat file, stats screen).
- A game needs: a `Session`, `begin()` when a game starts, `win()` with level, seconds, moves and a help flag,
  a player button and a statistics button in its menu.
- Stats are stored in one FFat file per game, written atomically. Games with more than 16 levels need a larger
  `MAX_LEVELS`, which changes the file format (old files are then ignored).
