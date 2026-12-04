#include "hitori_game.h"

#include <string.h>

namespace Hitori {
namespace {

struct Rng {
    uint32_t s;
    uint32_t next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    unsigned below(unsigned n) { return next() % n; }
};

Rng makeRng(uint32_t seed)
{
    uint32_t s = seed * 2654435761u + 0x9E3779B9u;
    return Rng{s ? s : 1u};
}

constexpr uint8_t UNKNOWN = 0, SHADED = 1, WHITE = 2;

struct Solver {
    unsigned n;
    const uint8_t *num;
    bool repeated[MAX_CELLS];
    unsigned limit;
    unsigned found = 0;

    Solver(const uint8_t *numbers, unsigned size, unsigned max)
        : n(size), num(numbers), limit(max)
    {
        for (unsigned i = 0; i < n * n; ++i) {
            repeated[i] = false;
            const unsigned r = i / n, c = i % n;
            for (unsigned k = 0; k < n; ++k) {
                if (k != c && num[r * n + k] == num[i]) repeated[i] = true;
                if (k != r && num[k * n + c] == num[i]) repeated[i] = true;
            }
        }
    }

    bool propagate(uint8_t *s) const
    {
        bool changed = true;
        while (changed) {
            changed = false;
            for (unsigned i = 0; i < n * n; ++i) {
                const unsigned r = i / n, c = i % n;
                if (s[i] == SHADED) {
                    const int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
                    for (unsigned d = 0; d < 4; ++d) {
                        const int rr = int(r) + dr[d], cc = int(c) + dc[d];
                        if (rr < 0 || cc < 0 || rr >= int(n) || cc >= int(n)) continue;
                        uint8_t &t = s[rr * n + cc];
                        if (t == SHADED) return false;
                        if (t == UNKNOWN) { t = WHITE; changed = true; }
                    }
                } else if (s[i] == WHITE) {
                    for (unsigned k = 0; k < n; ++k) {
                        const unsigned peers[2] = {r * n + k, k * n + c};
                        for (unsigned p = 0; p < 2; ++p) {
                            const unsigned j = peers[p];
                            if (j == i || num[j] != num[i]) continue;
                            if (s[j] == WHITE) return false;
                            if (s[j] == UNKNOWN) { s[j] = SHADED; changed = true; }
                        }
                    }
                }
            }
        }
        return true;
    }

    bool connected(const uint8_t *s) const
    {
        uint8_t queue[MAX_CELLS];
        bool seen[MAX_CELLS] = {};
        unsigned total = 0, start = MAX_CELLS;
        for (unsigned i = 0; i < n * n; ++i)
            if (s[i] != SHADED) { ++total; if (start == MAX_CELLS) start = i; }
        if (!total) return false;
        unsigned head = 0, tail = 0, reached = 1;
        queue[tail++] = static_cast<uint8_t>(start);
        seen[start] = true;
        while (head < tail) {
            const unsigned i = queue[head++], r = i / n, c = i % n;
            const int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
            for (unsigned d = 0; d < 4; ++d) {
                const int rr = int(r) + dr[d], cc = int(c) + dc[d];
                if (rr < 0 || cc < 0 || rr >= int(n) || cc >= int(n)) continue;
                const unsigned j = rr * n + cc;
                if (seen[j] || s[j] == SHADED) continue;
                seen[j] = true;
                ++reached;
                queue[tail++] = static_cast<uint8_t>(j);
            }
        }
        return reached == total;
    }

    // Every shaded cell must repeat the number of an unshaded cell in its row or column.
    bool justified(const uint8_t *s) const
    {
        for (unsigned i = 0; i < n * n; ++i) {
            if (s[i] != SHADED) continue;
            const unsigned r = i / n, c = i % n;
            bool ok = false;
            for (unsigned k = 0; k < n && !ok; ++k) {
                if (k != c && s[r * n + k] != SHADED && num[r * n + k] == num[i]) ok = true;
                if (k != r && s[k * n + c] != SHADED && num[k * n + c] == num[i]) ok = true;
            }
            if (!ok) return false;
        }
        return true;
    }

    void search(uint8_t *s)
    {
        if (found >= limit || !propagate(s) || !connected(s)) return;
        unsigned pick = MAX_CELLS;
        for (unsigned i = 0; i < n * n; ++i)
            if (s[i] == UNKNOWN && repeated[i]) { pick = i; break; }
        if (pick == MAX_CELLS) {
            if (justified(s)) ++found;
            return;
        }
        for (unsigned v = 0; v < 2; ++v) {
            const uint8_t value = v ? WHITE : SHADED;
            uint8_t copy[MAX_CELLS];
            memcpy(copy, s, sizeof(copy));
            copy[pick] = value;
            search(copy);
            if (found >= limit) return;
        }
    }
};

bool grid(const unsigned n, const bool *black, unsigned i, int dr, int dc)
{
    const int r = int(i / n) + dr, c = int(i % n) + dc;
    return r >= 0 && c >= 0 && r < int(n) && c < int(n) && black[r * n + c];
}

bool whiteConnected(unsigned n, const bool *black)
{
    uint8_t queue[MAX_CELLS];
    bool seen[MAX_CELLS] = {};
    unsigned total = 0, start = MAX_CELLS;
    for (unsigned i = 0; i < n * n; ++i)
        if (!black[i]) { ++total; if (start == MAX_CELLS) start = i; }
    if (!total) return false;
    unsigned head = 0, tail = 0, reached = 1;
    queue[tail++] = static_cast<uint8_t>(start);
    seen[start] = true;
    while (head < tail) {
        const unsigned i = queue[head++], r = i / n, c = i % n;
        const int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
        for (unsigned d = 0; d < 4; ++d) {
            const int rr = int(r) + dr[d], cc = int(c) + dc[d];
            if (rr < 0 || cc < 0 || rr >= int(n) || cc >= int(n)) continue;
            const unsigned j = rr * n + cc;
            if (seen[j] || black[j]) continue;
            seen[j] = true;
            ++reached;
            queue[tail++] = static_cast<uint8_t>(j);
        }
    }
    return reached == total;
}

void shuffle(Rng &rng, uint8_t *values, unsigned count)
{
    for (unsigned i = count; i > 1; --i) {
        const unsigned j = rng.below(i);
        const uint8_t t = values[i - 1];
        values[i - 1] = values[j];
        values[j] = t;
    }
}

bool attempt(Rng &rng, unsigned level, Puzzle &p)
{
    const unsigned n = levelSize(level);
    static constexpr unsigned targetPercent[LEVEL_COUNT] = {20, 22, 22, 29};
    const unsigned target = n * n * targetPercent[level] / 100;

    uint8_t rows[MAX_SIZE], cols[MAX_SIZE], symbols[MAX_SIZE];
    for (unsigned i = 0; i < n; ++i) rows[i] = cols[i] = symbols[i] = static_cast<uint8_t>(i);
    shuffle(rng, rows, n);
    shuffle(rng, cols, n);
    shuffle(rng, symbols, n);
    p = Puzzle();
    p.size = static_cast<uint8_t>(n);
    for (unsigned r = 0; r < n; ++r)
        for (unsigned c = 0; c < n; ++c)
            p.numbers[r * n + c] = static_cast<uint8_t>(symbols[(rows[r] + cols[c]) % n] + 1);

    uint8_t order[MAX_CELLS];
    for (unsigned i = 0; i < n * n; ++i) order[i] = static_cast<uint8_t>(i);
    shuffle(rng, order, n * n);
    unsigned placed = 0;
    for (unsigned k = 0; k < n * n && placed < target; ++k) {
        const unsigned i = order[k];
        if (grid(n, p.black, i, -1, 0) || grid(n, p.black, i, 1, 0) ||
            grid(n, p.black, i, 0, -1) || grid(n, p.black, i, 0, 1)) continue;
        p.black[i] = true;
        if (!whiteConnected(n, p.black)) { p.black[i] = false; continue; }
        ++placed;
    }
    if (placed + 2 < target) return false;

    // Each shaded cell repeats the number of a white cell in its row or column.
    uint8_t original[MAX_CELLS];
    memcpy(original, p.numbers, sizeof(original));
    for (unsigned i = 0; i < n * n; ++i) {
        if (!p.black[i]) continue;
        const unsigned r = i / n, c = i % n;
        uint8_t options[2 * MAX_SIZE];
        unsigned count = 0;
        for (unsigned k = 0; k < n; ++k) {
            if (k != c && !p.black[r * n + k]) options[count++] = original[r * n + k];
            if (k != r && !p.black[k * n + c]) options[count++] = original[k * n + c];
        }
        if (!count) return false;
        p.numbers[i] = options[rng.below(count)];
    }
    return countSolutions(p.numbers, n, 2) == 1;
}

} // namespace

unsigned levelSize(unsigned level)
{
    static constexpr uint8_t sizes[LEVEL_COUNT] = {5, 7, 9, 9};
    return sizes[level < LEVEL_COUNT ? level : 0];
}

unsigned countSolutions(const uint8_t *numbers, unsigned size, unsigned limit)
{
    if (!numbers || size < 2 || size > MAX_SIZE || !limit) return 0;
    Solver solver(numbers, size, limit);
    uint8_t state[MAX_CELLS] = {};
    for (unsigned i = 0; i < size * size; ++i)
        if (!solver.repeated[i]) state[i] = WHITE;
    solver.search(state);
    return solver.found;
}

bool generate(uint32_t seed, unsigned level, Puzzle &out)
{
    if (level >= LEVEL_COUNT) return false;
    Rng rng = makeRng(seed);
    for (unsigned tries = 0; tries < 300; ++tries)
        if (attempt(rng, level, out)) return true;
    return false;
}

bool Game::start(unsigned level, uint32_t seed)
{
    if (level >= LEVEL_COUNT) return false;
    for (unsigned i = 0; i < 16; ++i) {
        if (generate(seed + i, level, puzzle_)) {
            level_ = level;
            seed_ = seed + i;
            reset();
            return true;
        }
    }
    puzzle_.size = 0;
    return false;
}

bool Game::restore(unsigned level, uint32_t seed, const uint8_t *marks, unsigned count)
{
    if (level >= LEVEL_COUNT || !generate(seed, level, puzzle_)) { puzzle_.size = 0; return false; }
    level_ = level;
    seed_ = seed;
    reset();
    if (marks && count == cells())
        for (unsigned i = 0; i < count; ++i) marks_[i] = marks[i] <= CIRCLE ? marks[i] : uint8_t(OPEN);
    return true;
}

void Game::reset()
{
    memset(marks_, 0, sizeof(marks_));
    head_ = count_ = 0;
}

bool Game::cycle(unsigned cell)
{
    if (cell >= cells()) return false;
    history_[head_] = {static_cast<uint8_t>(cell), marks_[cell]};
    head_ = static_cast<uint8_t>((head_ + 1) % HISTORY_CAPACITY);
    if (count_ < HISTORY_CAPACITY) ++count_;
    marks_[cell] = static_cast<uint8_t>((marks_[cell] + 1) % 3);
    return true;
}

bool Game::hint(unsigned &cell) const
{
    for (unsigned i = 0; i < cells(); ++i)
        if (!puzzle_.black[i] && marks_[i] == BLACK) { cell = i; return true; }
    for (unsigned i = 0; i < cells(); ++i)
        if (puzzle_.black[i] && marks_[i] != BLACK) { cell = i; return true; }
    return false;
}

bool Game::applyHint(unsigned cell)
{
    if (cell >= cells()) return false;
    const uint8_t target = puzzle_.black[cell] ? BLACK : OPEN;
    if (marks_[cell] == target) return false;
    history_[head_] = {static_cast<uint8_t>(cell), marks_[cell]};
    head_ = static_cast<uint8_t>((head_ + 1) % HISTORY_CAPACITY);
    if (count_ < HISTORY_CAPACITY) ++count_;
    marks_[cell] = target;
    return true;
}

bool Game::undo()
{
    if (!count_) return false;
    head_ = static_cast<uint8_t>((head_ + HISTORY_CAPACITY - 1) % HISTORY_CAPACITY);
    --count_;
    marks_[history_[head_].cell] = history_[head_].previous;
    return true;
}

bool Game::conflict(unsigned cell) const
{
    if (cell >= cells() || marks_[cell] == BLACK) return false;
    const unsigned n = size(), r = cell / n, c = cell % n;
    for (unsigned k = 0; k < n; ++k) {
        const unsigned a = r * n + k, b = k * n + c;
        if (a != cell && marks_[a] != BLACK && puzzle_.numbers[a] == puzzle_.numbers[cell]) return true;
        if (b != cell && marks_[b] != BLACK && puzzle_.numbers[b] == puzzle_.numbers[cell]) return true;
    }
    return false;
}

bool Game::wrong(unsigned cell) const
{
    if (cell >= cells()) return false;
    return (marks_[cell] == BLACK && !puzzle_.black[cell]) ||
           (marks_[cell] == CIRCLE && puzzle_.black[cell]);
}

bool Game::anyWrong() const
{
    for (unsigned i = 0; i < cells(); ++i)
        if (wrong(i)) return true;
    return false;
}

bool Game::complete() const
{
    if (!started()) return false;
    for (unsigned i = 0; i < cells(); ++i)
        if ((marks_[i] == BLACK) != puzzle_.black[i]) return false;
    return true;
}

} // namespace Hitori
