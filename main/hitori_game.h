#pragma once

#include <cstdint>

namespace Hitori {

constexpr unsigned MAX_SIZE = 9;
constexpr unsigned MAX_CELLS = MAX_SIZE * MAX_SIZE;
constexpr unsigned LEVEL_COUNT = 4;
constexpr unsigned HISTORY_CAPACITY = 128;

enum Mark : uint8_t { OPEN = 0, BLACK = 1, CIRCLE = 2 };

struct Puzzle {
    uint8_t size = 0;
    uint8_t numbers[MAX_CELLS] = {};
    bool black[MAX_CELLS] = {};   // the unique solution
};

unsigned levelSize(unsigned level);
// Deterministic for a given seed and level. Returns false only if no unique puzzle was found.
bool generate(uint32_t seed, unsigned level, Puzzle &out);
// Counts solutions, stopping at `limit`. A solution shades only cells whose number is repeated
// by an unshaded cell in the same row or column, so uniqueness matches the player's reasoning.
unsigned countSolutions(const uint8_t *numbers, unsigned size, unsigned limit);

class Game {
public:
    // Finds a playable puzzle starting at `seed`; seed() reports the one that was used.
    bool start(unsigned level, uint32_t seed);
    bool restore(unsigned level, uint32_t seed, const uint8_t *marks, unsigned count);
    // OPEN -> BLACK -> CIRCLE -> OPEN
    bool cycle(unsigned cell);
    bool undo();
    // A cell whose mark differs from the solution: a wrongly shaded one first, else an unshaded
    // one that must be shaded. Returns false when nothing is left to fix.
    bool hint(unsigned &cell) const;
    // Sets the cell to its solution state (shaded or open) as one undoable step.
    bool applyHint(unsigned cell);
    void reset();
    bool started() const { return puzzle_.size != 0; }
    unsigned size() const { return puzzle_.size; }
    unsigned cells() const { return puzzle_.size * puzzle_.size; }
    unsigned level() const { return level_; }
    uint32_t seed() const { return seed_; }
    uint8_t number(unsigned cell) const { return puzzle_.numbers[cell]; }
    uint8_t mark(unsigned cell) const { return marks_[cell]; }
    const uint8_t *marks() const { return marks_; }
    // A visible number repeated by another unshaded cell in the row or column.
    bool conflict(unsigned cell) const;
    // A shaded cell that is not shaded in the solution, or a circled one that is.
    bool wrong(unsigned cell) const;
    bool complete() const;
    bool anyWrong() const;

private:
    struct Entry {
        uint8_t cell;
        uint8_t previous;
    };
    Puzzle puzzle_;
    unsigned level_ = 0;
    uint32_t seed_ = 0;
    uint8_t marks_[MAX_CELLS] = {};
    Entry history_[HISTORY_CAPACITY] = {};
    uint8_t head_ = 0, count_ = 0;
};

} // namespace Hitori
