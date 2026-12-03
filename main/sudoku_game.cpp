#include "sudoku_game.h"

#include <cstring>
#include <new>

#include "sudoku_puzzles.h"
#include "sudoku_variant_puzzles.h"

namespace Sudoku {
namespace {

constexpr uint16_t kAllDigits = 0x3FE;
constexpr unsigned kPeerCapacity = 40;

// Hyper (Windoku) regions are the 3x3 blocks whose top-left corners are (1,1), (1,5), (5,1) and (5,5).
int hyperRegion(unsigned cell)
{
    const unsigned row = cell / 9, column = cell % 9;
    const int r = row >= 1 && row <= 3 ? 0 : row >= 5 && row <= 7 ? 1 : -1;
    const int c = column >= 1 && column <= 3 ? 0 : column >= 5 && column <= 7 ? 1 : -1;
    return r < 0 || c < 0 ? -1 : r * 2 + c;
}

struct Solver {
    uint8_t cells[CELL_COUNT];
    uint8_t peerCount[CELL_COUNT] = {};
    uint8_t peers[CELL_COUNT][kPeerCapacity];
    uint8_t first[CELL_COUNT] = {};
    unsigned limit = 1;
    unsigned found = 0;

    bool initialize(const char *puzzle, Variant variant)
    {
        for (unsigned cell = 0; cell < CELL_COUNT; ++cell) {
            for (unsigned other = 0; other < CELL_COUNT; ++other)
                if (related(variant, cell, other)) peers[cell][peerCount[cell]++] = static_cast<uint8_t>(other);
            const char ch = puzzle[cell];
            if (ch < '0' || ch > '9') return false;
            cells[cell] = static_cast<uint8_t>(ch - '0');
        }
        for (unsigned cell = 0; cell < CELL_COUNT; ++cell) {
            if (!cells[cell]) continue;
            for (unsigned i = 0; i < peerCount[cell]; ++i)
                if (cells[peers[cell][i]] == cells[cell]) return false;
        }
        return true;
    }

    uint16_t candidates(unsigned cell) const
    {
        uint16_t mask = kAllDigits;
        for (unsigned i = 0; i < peerCount[cell]; ++i)
            mask &= static_cast<uint16_t>(~(1U << cells[peers[cell][i]]));
        return mask;
    }

    // Returns true once `limit` solutions have been found.
    bool search()
    {
        unsigned best = CELL_COUNT, bestCount = 10;
        uint16_t bestOptions = 0;
        for (unsigned cell = 0; cell < CELL_COUNT; ++cell) {
            if (cells[cell]) continue;
            const uint16_t options = candidates(cell);
            unsigned count = 0;
            for (uint16_t bits = options; bits; bits &= static_cast<uint16_t>(bits - 1)) ++count;
            if (count < bestCount) {
                best = cell;
                bestCount = count;
                bestOptions = options;
                if (count <= 1) break;
            }
        }
        if (best == CELL_COUNT) {
            if (!found) std::memcpy(first, cells, CELL_COUNT);
            return ++found >= limit;
        }
        for (unsigned digit = 1; digit <= 9; ++digit) {
            if (!(bestOptions & (1U << digit))) continue;
            cells[best] = static_cast<uint8_t>(digit);
            if (search()) return true;
        }
        cells[best] = 0;
        return false;
    }
};

bool validDifficulty(Difficulty difficulty)
{
    return static_cast<unsigned>(difficulty) < 4;
}

bool validVariant(Variant variant)
{
    return static_cast<unsigned>(variant) < VARIANT_COUNT;
}

} // namespace

bool related(Variant variant, unsigned a, unsigned b)
{
    if (a == b || a >= CELL_COUNT || b >= CELL_COUNT) return false;
    const int ra = static_cast<int>(a / 9), ca = static_cast<int>(a % 9);
    const int rb = static_cast<int>(b / 9), cb = static_cast<int>(b % 9);
    if (ra == rb || ca == cb || (ra / 3 == rb / 3 && ca / 3 == cb / 3)) return true;
    switch (variant) {
    case Variant::X:
        return (ra == ca && rb == cb) || (ra + ca == 8 && rb + cb == 8);
    case Variant::HYPER: {
        const int region = hyperRegion(a);
        return region >= 0 && region == hyperRegion(b);
    }
    case Variant::ANTI_KNIGHT: {
        const int dr = ra > rb ? ra - rb : rb - ra, dc = ca > cb ? ca - cb : cb - ca;
        return (dr == 1 && dc == 2) || (dr == 2 && dc == 1);
    }
    default:
        return false;
    }
}

unsigned countSolutions(const char *puzzle, Variant variant, unsigned limit)
{
    if (!puzzle || std::strlen(puzzle) != CELL_COUNT || !validVariant(variant)) return 0;
    auto *solver = new (std::nothrow) Solver{};
    if (!solver) return 0;
    solver->limit = limit ? limit : 1;
    unsigned found = 0;
    if (solver->initialize(puzzle, variant)) {
        solver->search();
        found = solver->found;
    }
    delete solver;
    return found;
}

bool Game::start(Difficulty difficulty, unsigned puzzleIndex)
{
    if (!validDifficulty(difficulty) || puzzleIndex >= BLOCK_SIZE) return false;
    return startFromGivens(
        difficulty, puzzleIndex, detail::kPuzzleGivens[static_cast<unsigned>(difficulty)][puzzleIndex]);
}

bool Game::startBundled(Variant variant, Difficulty difficulty, unsigned puzzleIndex)
{
    if (variant == Variant::CLASSIC) return start(difficulty, puzzleIndex);
    if (!validVariant(variant) || !validDifficulty(difficulty) || puzzleIndex >= BLOCK_SIZE) return false;
    return startFromGivens(
        difficulty, puzzleIndex,
        detail::kVariantPuzzleGivens[static_cast<unsigned>(variant) - 1][static_cast<unsigned>(difficulty)][puzzleIndex],
        variant);
}

bool Game::startFromGivens(Difficulty difficulty, unsigned puzzleIndex, const char *source,
                           Variant variant)
{
    if (!validDifficulty(difficulty) || !validVariant(variant) || !source ||
        std::strlen(source) != CELL_COUNT) return false;
    auto *solver = new (std::nothrow) Solver{};
    if (!solver) return false;
    solver->limit = 1;
    uint8_t solution[CELL_COUNT];
    const bool solved = solver->initialize(source, variant) && (solver->search(), solver->found > 0);
    if (solved) std::memcpy(solution, solver->first, CELL_COUNT);
    delete solver;
    if (!solved) return false;

    std::memcpy(givens_, source, CELL_COUNT);
    givens_[CELL_COUNT] = '\0';
    std::memcpy(solution_, solution, CELL_COUNT);
    for (unsigned cell = 0; cell < CELL_COUNT; ++cell) {
        values_[cell] = static_cast<uint8_t>(givens_[cell] - '0');
        notes_[cell] = 0;
    }
    difficulty_ = difficulty;
    variant_ = variant;
    puzzleIndex_ = puzzleIndex;
    started_ = true;
    historyHead_ = historySize_ = historyCursor_ = 0;
    return true;
}

bool Game::put(unsigned cell, uint8_t digit, bool notesMode)
{
    if (!started_ || cell >= CELL_COUNT || digit < 1 || digit > 9 || fixed(cell)) return false;
    uint8_t nextValue = values_[cell];
    uint16_t nextNotes = notes_[cell];
    if (notesMode) {
        if (nextValue) return false;
        nextNotes ^= static_cast<uint16_t>(1U << (digit - 1));
    } else {
        nextValue = digit;
        nextNotes = 0;
    }
    if (nextValue == values_[cell] && nextNotes == notes_[cell]) return true;
    record(cell, nextValue, nextNotes);
    return true;
}

bool Game::erase(unsigned cell)
{
    if (!started_ || cell >= CELL_COUNT || fixed(cell)) return false;
    if (!values_[cell] && !notes_[cell]) return true;
    record(cell, 0, 0);
    return true;
}

void Game::record(unsigned cell, uint8_t value, uint16_t notes)
{
    if (historyCursor_ < historySize_) historySize_ = historyCursor_;
    if (historySize_ == HISTORY_CAPACITY) {
        historyHead_ = static_cast<uint8_t>((historyHead_ + 1) % HISTORY_CAPACITY);
        --historySize_;
        --historyCursor_;
    }
    const unsigned slot = (historyHead_ + historySize_) % HISTORY_CAPACITY;
    history_[slot] = {static_cast<uint8_t>(cell), values_[cell], value, notes_[cell], notes};
    values_[cell] = value;
    notes_[cell] = notes;
    ++historySize_;
    historyCursor_ = historySize_;
}

void Game::apply(const Action &action, bool forward)
{
    values_[action.cell] = forward ? action.newValue : action.oldValue;
    notes_[action.cell] = forward ? action.newNotes : action.oldNotes;
}

bool Game::undo()
{
    if (!started_ || !historyCursor_) return false;
    const unsigned slot = (historyHead_ + historyCursor_ - 1) % HISTORY_CAPACITY;
    apply(history_[slot], false);
    --historyCursor_;
    return true;
}

bool Game::redo()
{
    if (!started_ || historyCursor_ >= historySize_) return false;
    const unsigned slot = (historyHead_ + historyCursor_) % HISTORY_CAPACITY;
    apply(history_[slot], true);
    ++historyCursor_;
    return true;
}

void Game::clearHistory()
{
    historyHead_ = historySize_ = historyCursor_ = 0;
}

bool Game::fixed(unsigned cell) const
{
    return started_ && cell < CELL_COUNT && givens_[cell] != '0';
}

uint8_t Game::value(unsigned cell) const
{
    return started_ && cell < CELL_COUNT ? values_[cell] : 0;
}

uint16_t Game::notes(unsigned cell) const
{
    return started_ && cell < CELL_COUNT ? notes_[cell] : 0;
}

bool Game::incorrect(unsigned cell) const
{
    if (!started_ || cell >= CELL_COUNT || !values_[cell]) return false;
    for (unsigned peer = 0; peer < CELL_COUNT; ++peer)
        if (values_[peer] == values_[cell] && related(variant_, cell, peer)) return true;
    return false;
}

bool Game::matchesSolution(unsigned cell) const
{
    return started_ && cell < CELL_COUNT && values_[cell] &&
           values_[cell] == solution_[cell];
}

bool Game::complete() const
{
    if (!started_) return false;
    for (unsigned cell = 0; cell < CELL_COUNT; ++cell)
        if (values_[cell] != solution_[cell]) return false;
    return true;
}

unsigned Game::puzzleIndex() const
{
    return puzzleIndex_;
}

Difficulty Game::difficulty() const
{
    return difficulty_;
}

Variant Game::variant() const
{
    return variant_;
}

const char *Game::givens() const
{
    return started_ ? givens_ : "";
}

} // namespace Sudoku
