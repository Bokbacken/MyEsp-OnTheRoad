#include "colorsort_game.h"

#include <string.h>
#include <algorithm>
#include <vector>

namespace ColorSort {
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

struct Board {
    uint8_t n = 0;
    uint8_t layers[MAX_TUBES][CAPACITY];
    uint8_t size[MAX_TUBES];
};

Board boardOf(const State &s)
{
    Board b;
    b.n = s.tubeCount;
    memcpy(b.layers, s.layers, sizeof(b.layers));
    memcpy(b.size, s.size, sizeof(b.size));
    return b;
}

unsigned topRun(const Board &b, unsigned t)
{
    const unsigned n = b.size[t];
    if (!n) return 0;
    unsigned run = 1;
    while (run < n && b.layers[t][n - 1 - run] == b.layers[t][n - 1]) ++run;
    return run;
}

bool allSame(const Board &b, unsigned t) { return b.size[t] > 0 && topRun(b, t) == b.size[t]; }
bool done(const Board &b, unsigned t) { return b.size[t] == CAPACITY && allSame(b, t); }

bool legal(const Board &b, unsigned from, unsigned to)
{
    if (from == to || !b.size[from] || b.size[to] >= CAPACITY) return false;
    return b.size[to] == 0 || b.layers[to][b.size[to] - 1] == b.layers[from][b.size[from] - 1];
}

unsigned pourCount(const Board &b, unsigned from, unsigned to)
{
    return std::min(topRun(b, from), CAPACITY - unsigned(b.size[to]));
}

unsigned apply(Board &b, unsigned from, unsigned to)
{
    const unsigned count = pourCount(b, from, to);
    const uint8_t color = b.layers[from][b.size[from] - 1];
    for (unsigned i = 0; i < count; ++i) {
        b.layers[from][--b.size[from]] = 0;
        b.layers[to][b.size[to]++] = color;
    }
    return count;
}

bool solved(const Board &b)
{
    for (unsigned t = 0; t < b.n; ++t) if (b.size[t] && !done(b, t)) return false;
    return true;
}

// Moves that cannot make progress: leaving a finished tube, or moving a uniform tube to an empty one.
bool pointless(const Board &b, unsigned from, unsigned to)
{
    if (done(b, from)) return true;
    return b.size[to] == 0 && allSame(b, from);
}

uint64_t canonicalHash(const Board &b)
{
    uint32_t codes[MAX_TUBES];
    for (unsigned t = 0; t < b.n; ++t) {
        uint32_t c = b.size[t];
        for (unsigned i = 0; i < CAPACITY; ++i) c = c * 11 + b.layers[t][i];
        codes[t] = c;
    }
    std::sort(codes, codes + b.n);
    uint64_t h = 1469598103934665603ull;
    for (unsigned t = 0; t < b.n; ++t) {
        h ^= codes[t];
        h *= 1099511628211ull;
    }
    return h ? h : 1;
}

struct Visited {
    std::vector<uint64_t> slots;
    uint64_t mask;
    explicit Visited(unsigned capacity)
    {
        unsigned size = 1024;
        while (size < capacity * 2) size <<= 1;
        slots.assign(size, 0);
        mask = size - 1;
    }
    // True when the hash was new.
    bool insert(uint64_t h)
    {
        uint64_t i = h & mask;
        while (slots[i]) {
            if (slots[i] == h) return false;
            i = (i + 1) & mask;
        }
        slots[i] = h;
        return true;
    }
};

struct Frame {
    Board board;
    uint16_t next;
    uint8_t from, to;
};

constexpr unsigned MAX_DEPTH = PLAN_CAPACITY - 1;

bool search(const Board &start, unsigned nodeLimit, Move *path, unsigned &length)
{
    length = 0;
    if (solved(start)) return false;
    Visited visited(nodeLimit + 1);
    visited.insert(canonicalHash(start));
    std::vector<Frame> stack;
    stack.reserve(MAX_DEPTH + 1);
    stack.push_back(Frame{start, 0, 0, 0});
    unsigned nodes = 0;
    const unsigned n = start.n, pairs = n * n;
    while (!stack.empty()) {
        Frame &f = stack.back();
        bool advanced = false;
        while (f.next < 2 * pairs) {
            const unsigned idx = f.next++;
            const unsigned from = (idx % pairs) / n, to = (idx % pairs) % n;
            const bool wantEmpty = idx >= pairs;
            if (!legal(f.board, from, to) || (f.board.size[to] == 0) != wantEmpty || pointless(f.board, from, to)) continue;
            Board next = f.board;
            apply(next, from, to);
            if (solved(next)) {
                for (size_t i = 1; i < stack.size(); ++i) path[length++] = Move{stack[i].from, stack[i].to, 0};
                path[length++] = Move{uint8_t(from), uint8_t(to), 0};
                return true;
            }
            if (stack.size() >= MAX_DEPTH || !visited.insert(canonicalHash(next))) continue;
            if (++nodes > nodeLimit) return false;
            stack.push_back(Frame{next, 0, uint8_t(from), uint8_t(to)});
            advanced = true;
            break;
        }
        if (!advanced) stack.pop_back();
    }
    return false;
}

}  // namespace

Level levelInfo(unsigned level)
{
    static const Level levels[LEVEL_COUNT] = {{4, 2}, {6, 2}, {8, 2}, {10, 3}};
    return levels[level < LEVEL_COUNT ? level : 0];
}

bool solve(const State &state, unsigned nodeLimit, Move &first)
{
    Move path[PLAN_CAPACITY];
    unsigned length;
    if (!search(boardOf(state), nodeLimit, path, length)) return false;
    first = path[0];
    return true;
}

bool generate(uint32_t seed, unsigned level, State &out)
{
    const Level info = levelInfo(level);
    const unsigned total = info.colors * CAPACITY;
    Rng rng = makeRng(seed * 31 + level);
    for (unsigned attempt = 0; attempt < 60; ++attempt) {
        uint8_t pool[MAX_COLORS * CAPACITY];
        for (unsigned i = 0; i < total; ++i) pool[i] = uint8_t(i / CAPACITY + 1);
        for (unsigned i = total - 1; i > 0; --i) std::swap(pool[i], pool[rng.below(i + 1)]);
        State s;
        s.tubeCount = uint8_t(info.colors + info.empty);
        for (unsigned t = 0; t < info.colors; ++t) {
            for (unsigned i = 0; i < CAPACITY; ++i) s.layers[t][i] = pool[t * CAPACITY + i];
            s.size[t] = CAPACITY;
        }
        const Board b = boardOf(s);
        bool ok = true;
        for (unsigned t = 0; t < info.colors; ++t) if (done(b, t)) ok = false;
        if (!ok) continue;
        Move path[PLAN_CAPACITY];
        unsigned length;
        if (!search(b, 6000, path, length)) continue;
        out = s;
        return true;
    }
    return false;
}

bool Game::start(unsigned level, uint32_t seed)
{
    if (level >= LEVEL_COUNT) return false;
    for (unsigned i = 0; i < 8; ++i) {
        if (generate(seed + i, level, state_)) {
            level_ = level;
            seed_ = seed + i;
            planLength_ = 0;
            return true;
        }
    }
    return false;
}

bool Game::restore(unsigned level, uint32_t seed, const State &saved)
{
    if (level >= LEVEL_COUNT) return false;
    const Level info = levelInfo(level);
    if (saved.tubeCount != info.colors + info.empty || saved.historyCount > HISTORY_CAPACITY) return false;
    unsigned seen[MAX_COLORS + 1] = {};
    for (unsigned t = 0; t < saved.tubeCount; ++t) {
        if (saved.size[t] > CAPACITY) return false;
        for (unsigned i = 0; i < CAPACITY; ++i) {
            const unsigned v = saved.layers[t][i];
            if (i >= saved.size[t]) { if (v) return false; continue; }
            if (v < 1 || v > info.colors) return false;
            ++seen[v];
        }
    }
    for (unsigned c = 1; c <= info.colors; ++c) if (seen[c] != CAPACITY) return false;
    for (unsigned i = 0; i < saved.historyCount; ++i) {
        const Move &m = saved.history[i];
        if (m.from >= saved.tubeCount || m.to >= saved.tubeCount || m.from == m.to || m.count < 1 || m.count > CAPACITY) return false;
    }
    state_ = saved;
    planLength_ = 0;
    level_ = level;
    seed_ = seed;
    return true;
}

bool Game::canPour(unsigned from, unsigned to) const
{
    if (from >= state_.tubeCount || to >= state_.tubeCount) return false;
    return legal(boardOf(state_), from, to);
}

bool Game::pour(unsigned from, unsigned to)
{
    if (!canPour(from, to)) return false;
    Board b = boardOf(state_);
    const unsigned count = apply(b, from, to);
    memcpy(state_.layers, b.layers, sizeof(b.layers));
    memcpy(state_.size, b.size, sizeof(b.size));
    if (state_.historyCount == HISTORY_CAPACITY) {
        memmove(state_.history, state_.history + 1, (HISTORY_CAPACITY - 1) * sizeof(Move));
        --state_.historyCount;
    }
    state_.history[state_.historyCount++] = Move{uint8_t(from), uint8_t(to), uint8_t(count)};
    ++state_.moves;
    if (planPos_ < planLength_ && plan_[planPos_].from == from && plan_[planPos_].to == to) ++planPos_;
    else planLength_ = 0;
    return true;
}

bool Game::undo()
{
    if (!state_.historyCount) return false;
    planLength_ = 0;
    const Move m = state_.history[--state_.historyCount];
    for (unsigned i = 0; i < m.count; ++i) {
        const uint8_t color = state_.layers[m.to][state_.size[m.to] - 1];
        state_.layers[m.to][--state_.size[m.to]] = 0;
        state_.layers[m.from][state_.size[m.from]++] = color;
    }
    if (state_.moves) --state_.moves;
    return true;
}

bool Game::hint(Move &move) const
{
    if (!started() || won()) return false;
    if (planPos_ < planLength_ && canPour(plan_[planPos_].from, plan_[planPos_].to)) {
        move = plan_[planPos_];
        return true;
    }
    if (!search(boardOf(state_), 20000, plan_, planLength_)) { planLength_ = 0; return false; }
    planPos_ = 0;
    move = plan_[0];
    return true;
}

bool Game::restart()
{
    if (!started()) return false;
    planLength_ = 0;
    return generate(seed_, level_, state_);
}

bool Game::won() const { return started() && solved(boardOf(state_)); }

bool Game::stuck() const
{
    const Board b = boardOf(state_);
    for (unsigned f = 0; f < b.n; ++f)
        for (unsigned t = 0; t < b.n; ++t)
            if (legal(b, f, t)) return false;
    return !solved(b);
}

bool Game::tubeDone(unsigned tube) const { return tube < state_.tubeCount && done(boardOf(state_), tube); }

}  // namespace ColorSort
