#pragma once

#include <cstdint>

namespace ColorSort {

constexpr unsigned CAPACITY = 4;        // layers per tube
constexpr unsigned MAX_TUBES = 14;
constexpr unsigned MAX_COLORS = 10;
constexpr unsigned LEVEL_COUNT = 10;
constexpr unsigned MAX_EXTRA_TUBES = 2;   // Empty tubes a player can add to one puzzle
constexpr unsigned HISTORY_CAPACITY = 256;
constexpr unsigned PLAN_CAPACITY = 161;   // longest solution path the solver keeps

struct Level {
    uint8_t colors, empty;
    uint8_t colorLocks, tubeLocks;
    uint8_t receivers;               // tubes that can only be emptied, then refilled with one colour
    uint8_t fog = 0;                 // plain full tubes whose layers below the top colour are hidden ("?")
};

// Tubes and colours per level: tubes = colours + empty.
Level levelInfo(unsigned level);

struct Move {
    uint8_t from = 0, to = 0, count = 0;   // `count` layers were poured (history only)
};

enum LockKind : uint8_t { LOCK_NONE = 0, LOCK_COLOR = 1, LOCK_TUBE = 2, ONLY_COLOR = 3 };

struct State {
    uint8_t tubeCount = 0;
    // A locked tube can neither be poured from nor into until its lock opens: LOCK_COLOR opens when some
    // ONLY_COLOR (not a lock): the tube accepts pours only of colour lockArg and only while it holds nothing else.
    // tube is finished in colour lockArg, LOCK_TUBE when tube lockArg is finished.
    uint8_t lockKind[MAX_TUBES] = {};
    uint8_t lockArg[MAX_TUBES] = {};
    uint8_t layers[MAX_TUBES][CAPACITY] = {};   // 0 = empty, 1..MAX_COLORS = colour, bottom first
    uint8_t size[MAX_TUBES] = {};
    uint16_t moves = 0;
    uint16_t historyCount = 0;
    Move history[HISTORY_CAPACITY];
};

// Deterministic for a given seed and level. Every generated deal has been solved by the solver.
bool generate(uint32_t seed, unsigned level, State &out);
// Depth-first search; fills `first` with the opening move of a solution. `nodeLimit` bounds the work.
bool solve(const State &state, unsigned nodeLimit, Move &first);

class Game {
public:
    // Finds a playable deal starting at `seed`; seed() reports the one that was used.
    bool start(unsigned level, uint32_t seed);
    bool restore(unsigned level, uint32_t seed, const State &saved);
    // Pours the top run of `from` onto `to`. Returns false when the move is not allowed.
    bool pour(unsigned from, unsigned to);
    bool canPour(unsigned from, unsigned to) const;
    bool undo();
    bool canUndo() const { return state_.historyCount > 0; }
    // The next move of a solution from the current position.
    bool hint(Move &move) const;
    // Starts the same deal again.
    bool restart();
    bool started() const { return state_.tubeCount != 0; }
    unsigned level() const { return level_; }
    uint32_t seed() const { return seed_; }
    const State &state() const { return state_; }
    bool won() const;
    // No tube can receive anything: the player must undo.
    bool stuck() const;
    // True when the position is provably unwinnable (exhaustive search ended without a solution); false when
    // a solution exists or the search limit was hit first.
    bool dead() const;
    // A tube that is full of one colour.
    bool tubeDone(unsigned tube) const;
    // A locked tube whose lock has not opened yet.
    bool locked(unsigned tube) const;
    // A tube the player may pick up: it holds something, is not finished and is not locked.
    bool selectable(unsigned tube) const;
    // Bottom layers of the tube that are hidden: in a fogged tube only the top colour run is visible.
    unsigned hiddenLayers(unsigned tube) const;
    // Empty tubes added on top of the level's own tubes (bought by the player).
    unsigned extraTubes() const;
    bool canAddTube() const;
    bool addTube();

private:
    State state_;
    // The solution found for the last hint; kept so repeated hints follow one consistent path.
    mutable Move plan_[PLAN_CAPACITY];
    mutable unsigned planLength_ = 0, planPos_ = 0;
    unsigned level_ = 0;
    uint32_t seed_ = 0;
};

// Scoring: a win scores 100 x (level + 1) minus 15 per hint and 3 per undo, never below a fifth of that.
// A level opens once the player has collected unlockPoints(level) points; guests have every level open.
uint32_t pointsFor(unsigned level, unsigned hints, unsigned undos);
uint32_t unlockPoints(unsigned level);
// Price of the next extra tube (`already` have been added): 50 x (level + 1), doubled for each earlier one.
uint32_t extraTubeCost(unsigned level, unsigned already);

constexpr unsigned SCORE_PLAYERS = 200;

constexpr unsigned LEVEL_COUNT_V1 = 8;

struct Progress {
    uint16_t id;
    uint16_t wins[LEVEL_COUNT];
    uint32_t points;   // Earned in total; levels open on this
    uint32_t spent;    // Spent on extra tubes; the balance is points - spent
};

// The file format before levels 9-10 and spending (kept so old files can be read).
struct ProgressV1 {
    uint16_t id;
    uint16_t wins[LEVEL_COUNT_V1];
    uint32_t points;
};
struct ScoreBookV1 {
    uint32_t magic = 0x43534231;
    uint16_t count = 0;
    uint16_t reserved = 0;
    ProgressV1 items[SCORE_PLAYERS] = {};
    bool valid() const;
};

// Per-player points and wins, keyed by the player registry id; persisted as one small file by the UI.
struct ScoreBook {
    uint32_t magic = 0x43534232;
    uint16_t count = 0;
    uint16_t reserved = 0;
    Progress items[SCORE_PLAYERS] = {};

    const Progress *find(uint16_t id) const;
    uint32_t balance(uint16_t id) const;
    // Takes `amount` from the player's balance; false when it is not enough.
    bool spend(uint16_t id, uint32_t amount);
    void fromV1(const ScoreBookV1 &old);
    bool valid() const;
    // Adds points and one win for the player, creating the entry when needed; false when the book is full.
    bool award(uint16_t id, unsigned level, uint32_t points);
};

}  // namespace ColorSort
