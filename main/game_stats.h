#pragma once

#include <cstdint>
#include <cstring>

// Per-player statistics shared by the pastimes (Sudoku, Hitori, Solitaire, ...).
// Pure logic: no storage or UI, so it can be host-tested.
namespace GameStats {

constexpr unsigned MAX_LEVELS = 16;
constexpr unsigned MAX_PLAYERS = 100;
constexpr uint32_t MAGIC = 0x47535431;   // "GST1"

struct Entry {
    uint16_t played = 0;      // Games started
    uint16_t wins = 0;        // Games won, with or without help
    uint16_t cleanWins = 0;   // Wins without hints; only these count for records and averages
    uint32_t bestTime = 0;    // Seconds, 0 = none
    uint32_t bestMoves = 0;   // 0 = none
    uint32_t timeSum = 0;     // Seconds over clean wins
    uint32_t moveSum = 0;     // Moves over clean wins
};

struct Result {
    unsigned level = 0;
    bool hinted = false;
    uint32_t seconds = 0;
    uint32_t moves = 0;
};

struct Player {
    uint16_t id = 0;
    Entry level[MAX_LEVELS];
};

struct Book {
    uint32_t magic = MAGIC;
    uint32_t count = 0;
    Player player[MAX_PLAYERS];

    const Player *find(uint16_t id) const
    {
        for (uint32_t i = 0; i < count; ++i) if (player[i].id == id) return &player[i];
        return nullptr;
    }

    Player *get(uint16_t id, bool create)
    {
        if (!id) return nullptr;
        for (uint32_t i = 0; i < count; ++i) if (player[i].id == id) return &player[i];
        if (!create || count >= MAX_PLAYERS) return nullptr;
        player[count] = Player();
        player[count].id = id;
        return &player[count++];
    }

    // Counts a started game. Guest (id 0) is never recorded.
    bool begin(uint16_t id, unsigned level)
    {
        Player *p = level < MAX_LEVELS ? get(id, true) : nullptr;
        if (!p) return false;
        if (p->level[level].played < UINT16_MAX) ++p->level[level].played;
        return true;
    }

    // Records a win. A run with hints counts as a win but never as a record or in the averages.
    bool win(uint16_t id, const Result &r)
    {
        Player *p = r.level < MAX_LEVELS ? get(id, true) : nullptr;
        if (!p) return false;
        Entry &e = p->level[r.level];
        if (e.played < e.wins + 1) e.played = uint16_t(e.wins + 1);
        if (e.wins < UINT16_MAX) ++e.wins;
        if (r.hinted || e.cleanWins == UINT16_MAX) return true;
        ++e.cleanWins;
        e.timeSum += r.seconds;
        e.moveSum += r.moves;
        if (r.seconds && (!e.bestTime || r.seconds < e.bestTime)) e.bestTime = r.seconds;
        if (r.moves && (!e.bestMoves || r.moves < e.bestMoves)) e.bestMoves = r.moves;
        return true;
    }

    bool valid() const
    {
        if (magic != MAGIC || count > MAX_PLAYERS) return false;
        for (uint32_t i = 0; i < count; ++i) {
            if (!player[i].id) return false;
            for (uint32_t j = 0; j < i; ++j) if (player[j].id == player[i].id) return false;
            for (const Entry &e : player[i].level)
                if (e.cleanWins > e.wins || e.wins > e.played) return false;
        }
        return true;
    }
};

inline uint32_t averageTime(const Entry &e) { return e.cleanWins ? e.timeSum / e.cleanWins : 0; }
inline uint32_t averageMoves(const Entry &e) { return e.cleanWins ? e.moveSum / e.cleanWins : 0; }

}  // namespace GameStats
