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
    uint8_t lockKind[MAX_TUBES];
    uint8_t lockArg[MAX_TUBES];
    bool hasLocks;
};

Board boardOf(const State &s)
{
    Board b;
    b.n = s.tubeCount;
    memcpy(b.layers, s.layers, sizeof(b.layers));
    memcpy(b.size, s.size, sizeof(b.size));
    memcpy(b.lockKind, s.lockKind, sizeof(b.lockKind));
    memcpy(b.lockArg, s.lockArg, sizeof(b.lockArg));
    b.hasLocks = false;
    for (unsigned t = 0; t < s.tubeCount; ++t) if (s.lockKind[t]) b.hasLocks = true;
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

bool open(const Board &b, unsigned t)
{
    if (b.lockKind[t] == LOCK_NONE || b.lockKind[t] == ONLY_COLOR) return true;
    if (b.lockKind[t] == LOCK_TUBE) return done(b, b.lockArg[t]);
    for (unsigned u = 0; u < b.n; ++u) if (done(b, u) && b.layers[u][0] == b.lockArg[t]) return true;
    return false;
}

bool legal(const Board &b, unsigned from, unsigned to)
{
    if (from == to || !b.size[from] || b.size[to] >= CAPACITY) return false;
    if (!open(b, from) || !open(b, to)) return false;
    const uint8_t color = b.layers[from][b.size[from] - 1];
    const bool receiver = b.lockKind[to] == ONLY_COLOR;
    // A finished tube is inert, except that its colour may move into a receiver waiting for it.
    if (done(b, from) && (b.lockKind[from] == ONLY_COLOR || !receiver || b.lockArg[to] != color)) return false;
    if (receiver && (color != b.lockArg[to] || (b.size[to] && !allSame(b, to)))) return false;
    return b.size[to] == 0 || b.layers[to][b.size[to] - 1] == color;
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
    if (done(b, from)) return b.lockKind[to] != ONLY_COLOR;
    return b.size[to] == 0 && b.lockKind[to] != ONLY_COLOR && allSame(b, from);
}

uint64_t canonicalHash(const Board &b)
{
    uint32_t codes[MAX_TUBES];
    for (unsigned t = 0; t < b.n; ++t) {
        uint32_t c = b.size[t];
        for (unsigned i = 0; i < CAPACITY; ++i) c = c * 11 + b.layers[t][i];
        codes[t] = c;
    }
    if (!b.hasLocks) std::sort(codes, codes + b.n);   // Locks tie to tube positions, so keep the order then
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

bool search(const Board &start, unsigned nodeLimit, Move *path, unsigned &length, bool *incomplete = nullptr)
{
    length = 0;
    if (incomplete) *incomplete = false;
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
            if (stack.size() >= MAX_DEPTH) {
                if (incomplete) *incomplete = true;
                continue;
            }
            if (!visited.insert(canonicalHash(next))) continue;
            if (++nodes > nodeLimit) {
                if (incomplete) *incomplete = true;
                return false;
            }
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
    static const Level levels[LEVEL_COUNT] = {{4, 2, 0, 0, 0}, {6, 2, 0, 0, 0}, {8, 2, 0, 0, 0}, {10, 3, 0, 0, 0},
                                                {8, 2, 2, 0, 0}, {10, 3, 2, 2, 0}, {8, 2, 0, 0, 3}, {10, 3, 1, 1, 2},
                                                {8, 2, 0, 0, 0, 5}, {10, 3, 1, 1, 2, 5}};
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
        bool ok = true;
        for (unsigned t = 0; t < info.colors; ++t) {
            unsigned run = 1;
            while (run < CAPACITY && s.layers[t][run] == s.layers[t][0]) ++run;
            if (run == CAPACITY) ok = false;
        }
        // Locks go on random full tubes; a colour lock never asks for a colour the tube itself traps.
        unsigned order[MAX_TUBES];
        for (unsigned t = 0; t < info.colors; ++t) order[t] = t;
        for (unsigned i = info.colors - 1; i > 0; --i) std::swap(order[i], order[rng.below(i + 1)]);
        const unsigned lockCount = info.colorLocks + info.tubeLocks;
        for (unsigned k = 0; ok && k < lockCount; ++k) {
            const unsigned t = order[k];
            if (k < info.colorLocks) {
                unsigned color = 0;
                for (unsigned tries = 0; tries < 40 && !color; ++tries) {
                    const unsigned c = rng.below(info.colors) + 1;
                    bool inside = false;
                    for (unsigned i = 0; i < CAPACITY; ++i) if (s.layers[t][i] == c) inside = true;
                    if (!inside) color = c;
                }
                if (!color) { ok = false; break; }
                s.lockKind[t] = LOCK_COLOR;
                s.lockArg[t] = uint8_t(color);
            } else {
                s.lockKind[t] = LOCK_TUBE;
                s.lockArg[t] = uint8_t(order[lockCount + info.receivers + rng.below(info.colors - lockCount - info.receivers)]);
            }
        }
        // Receivers sit on filled tubes after the locks; a tube-lock key is never a lock or a receiver.
        for (unsigned k = 0; ok && k < info.receivers; ++k) {
            const unsigned t = order[lockCount + k];
            s.lockKind[t] = ONLY_COLOR;
            s.lockArg[t] = uint8_t(rng.below(info.colors) + 1);
        }
        if (!ok) continue;
        const Board b = boardOf(s);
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
    const unsigned base = info.colors + info.empty;
    if (saved.tubeCount < base || saved.tubeCount > std::min(base + MAX_EXTRA_TUBES, MAX_TUBES) || saved.historyCount > HISTORY_CAPACITY) return false;
    for (unsigned t = base; t < saved.tubeCount; ++t) if (saved.lockKind[t] != LOCK_NONE) return false;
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
    unsigned colorLocks = 0, tubeLocks = 0, receivers = 0;
    for (unsigned t = 0; t < saved.tubeCount; ++t) {
        const unsigned kind = saved.lockKind[t], arg = saved.lockArg[t];
        if (kind == LOCK_NONE) { if (arg) return false; continue; }
        if (kind == LOCK_COLOR && arg >= 1 && arg <= info.colors) ++colorLocks;
        else if (kind == ONLY_COLOR && arg >= 1 && arg <= info.colors) ++receivers;
        else if (kind == LOCK_TUBE && arg < saved.tubeCount && arg != t && saved.lockKind[arg] == LOCK_NONE) ++tubeLocks;
        else return false;
    }
    if (colorLocks != info.colorLocks || tubeLocks != info.tubeLocks || receivers != info.receivers) return false;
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

bool Game::dead() const
{
    if (!started() || won()) return false;
    Move path[PLAN_CAPACITY];
    unsigned length;
    bool incomplete = false;
    if (search(boardOf(state_), 3000, path, length, &incomplete)) return false;
    return !incomplete;
}

bool Game::tubeDone(unsigned tube) const { return tube < state_.tubeCount && done(boardOf(state_), tube); }

bool Game::locked(unsigned tube) const { return tube < state_.tubeCount && !open(boardOf(state_), tube); }

bool Game::selectable(unsigned tube) const
{
    if (tube >= state_.tubeCount) return false;
    const Board b = boardOf(state_);
    if (b.size[tube] == 0 || !open(b, tube)) return false;
    if (!done(b, tube)) return true;
    for (unsigned to = 0; to < b.n; ++to) if (legal(b, tube, to)) return true;
    return false;
}

unsigned Game::hiddenLayers(unsigned tube) const
{
    if (!started() || tube >= state_.tubeCount || tube >= levelInfo(level_).colors || state_.lockKind[tube] != LOCK_NONE) return 0;
    const Level info = levelInfo(level_);
    unsigned rank = 0;
    for (unsigned t = 0; t < tube; ++t) if (state_.lockKind[t] == LOCK_NONE) ++rank;
    if (rank >= info.fog) return 0;
    const Board b = boardOf(state_);
    return b.size[tube] - topRun(b, tube);
}

unsigned Game::extraTubes() const
{
    if (!started()) return 0;
    const Level info = levelInfo(level_);
    return state_.tubeCount - (info.colors + info.empty);
}

bool Game::canAddTube() const
{
    return started() && !won() && extraTubes() < MAX_EXTRA_TUBES && state_.tubeCount < MAX_TUBES;
}

bool Game::addTube()
{
    if (!canAddTube()) return false;
    ++state_.tubeCount;
    planLength_ = 0;
    return true;
}

uint32_t extraTubeCost(unsigned level, unsigned already) { return (50u * (level + 1)) << std::min(already, 8u); }

uint32_t pointsFor(unsigned level, unsigned hints, unsigned undos)
{
    const uint32_t base = 100u * (level + 1), floor = base / 5, penalty = 15u * hints + 3u * undos;
    return penalty + floor >= base ? floor : base - penalty;
}

uint32_t unlockPoints(unsigned level)
{
    static const uint32_t table[LEVEL_COUNT] = {0, 300, 800, 1500, 2500, 4000, 6000, 8500, 11500, 15000};
    return table[level < LEVEL_COUNT ? level : 0];
}

const Progress *ScoreBook::find(uint16_t id) const
{
    for (unsigned i = 0; i < count && i < SCORE_PLAYERS; ++i) if (items[i].id == id) return &items[i];
    return nullptr;
}

bool ScoreBookV1::valid() const
{
    if (magic != 0x43534231 || count > SCORE_PLAYERS) return false;
    for (unsigned i = 0; i < count; ++i) if (!items[i].id) return false;
    return true;
}

void ScoreBook::fromV1(const ScoreBookV1 &old)
{
    *this = ScoreBook();
    count = old.count;
    for (unsigned i = 0; i < old.count; ++i) {
        items[i].id = old.items[i].id;
        for (unsigned l = 0; l < LEVEL_COUNT_V1; ++l) items[i].wins[l] = old.items[i].wins[l];
        items[i].points = old.items[i].points;
    }
}

uint32_t ScoreBook::balance(uint16_t id) const
{
    const Progress *p = find(id);
    return p && p->points > p->spent ? p->points - p->spent : 0;
}

bool ScoreBook::spend(uint16_t id, uint32_t amount)
{
    for (unsigned i = 0; i < count; ++i) {
        if (items[i].id != id) continue;
        if (items[i].points - std::min(items[i].points, items[i].spent) < amount) return false;
        items[i].spent += amount;
        return true;
    }
    return amount == 0;
}

bool ScoreBook::valid() const
{
    if (magic != 0x43534232 || count > SCORE_PLAYERS) return false;
    for (unsigned i = 0; i < count; ++i) if (!items[i].id) return false;
    return true;
}

bool ScoreBook::award(uint16_t id, unsigned level, uint32_t points)
{
    if (!id || level >= LEVEL_COUNT) return false;
    Progress *p = nullptr;
    for (unsigned i = 0; i < count; ++i) if (items[i].id == id) p = &items[i];
    if (!p) {
        if (count >= SCORE_PLAYERS) return false;
        p = &items[count++];
        *p = Progress{};
        p->id = id;
    }
    if (p->wins[level] < 65535) ++p->wins[level];
    p->points = p->points > 0xFFFFFFFFu - points ? 0xFFFFFFFFu : p->points + points;
    return true;
}

}  // namespace ColorSort
