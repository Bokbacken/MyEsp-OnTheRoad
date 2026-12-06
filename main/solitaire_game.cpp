#include "solitaire_game.h"

#include <cstring>

namespace Solitaire {

namespace {
struct Rng {
    uint32_t x;
    uint32_t next()
    {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return x;
    }
};
} // namespace

void Game::start(uint32_t seed, unsigned draw)
{
    seed_ = seed;
    s_ = State{};
    s_.drawCount = draw == 3 ? 3 : 1;
    undoHead_ = undoCount_ = 0;
    uint8_t deck[52];
    for (unsigned i = 0; i < 52; ++i) deck[i] = static_cast<uint8_t>(i);
    Rng rng{seed ? seed : 0x9E3779B9u};
    for (unsigned i = 51; i > 0; --i) {
        const unsigned j = rng.next() % (i + 1);
        const uint8_t t = deck[i];
        deck[i] = deck[j];
        deck[j] = t;
    }
    unsigned n = 0;
    for (unsigned c = 0; c < COLUMNS; ++c) {
        for (unsigned k = 0; k <= c; ++k) s_.column[c][k] = deck[n++];
        s_.columnCount[c] = static_cast<uint8_t>(c + 1);
        s_.columnDown[c] = static_cast<uint8_t>(c);
    }
    for (; n < 52; ++n) s_.stock[s_.stockCount++] = deck[n];
    started_ = true;
}

bool Game::restore(uint32_t seed, const State &saved)
{
    bool seen[52] = {};
    unsigned total = 0;
    auto take = [&](unsigned card) {
        if (card >= 52 || seen[card]) return false;
        seen[card] = true;
        ++total;
        return true;
    };
    if (saved.stockCount > STOCK_CAPACITY || saved.wasteCount > STOCK_CAPACITY ||
        (saved.drawCount != 1 && saved.drawCount != 3)) return false;
    for (unsigned i = 0; i < saved.stockCount; ++i) if (!take(saved.stock[i])) return false;
    for (unsigned i = 0; i < saved.wasteCount; ++i) if (!take(saved.waste[i])) return false;
    for (unsigned s = 0; s < 4; ++s) {
        if (saved.foundation[s] > 13) return false;
        for (unsigned r = 0; r < saved.foundation[s]; ++r) if (!take(s * 13 + r)) return false;
    }
    for (unsigned c = 0; c < COLUMNS; ++c) {
        if (saved.columnCount[c] > COLUMN_CAPACITY || saved.columnDown[c] > saved.columnCount[c]) return false;
        if (saved.columnCount[c] && saved.columnDown[c] == saved.columnCount[c]) return false;
        for (unsigned i = 0; i < saved.columnCount[c]; ++i) if (!take(saved.column[c][i])) return false;
    }
    if (total != 52) return false;
    s_ = saved;
    seed_ = seed;
    undoHead_ = undoCount_ = 0;
    started_ = true;
    return true;
}

bool Game::won() const
{
    return s_.foundation[0] == 13 && s_.foundation[1] == 13 && s_.foundation[2] == 13 && s_.foundation[3] == 13;
}

void Game::push()
{
    undo_[undoHead_] = s_;
    undoHead_ = static_cast<uint8_t>((undoHead_ + 1) % UNDO_DEPTH);
    if (undoCount_ < UNDO_DEPTH) ++undoCount_;
    ++s_.moves;
}

bool Game::undo()
{
    if (!undoCount_) return false;
    undoHead_ = static_cast<uint8_t>((undoHead_ + UNDO_DEPTH - 1) % UNDO_DEPTH);
    --undoCount_;
    s_ = undo_[undoHead_];
    return true;
}

void Game::flip(unsigned column)
{
    if (s_.columnCount[column] && s_.columnDown[column] == s_.columnCount[column]) --s_.columnDown[column];
}

bool Game::canPlace(unsigned card, unsigned column) const
{
    if (column >= COLUMNS) return false;
    if (!s_.columnCount[column]) return rankOf(card) == 12;
    const unsigned top = s_.column[column][s_.columnCount[column] - 1];
    return isRed(top) != isRed(card) && rankOf(top) == rankOf(card) + 1;
}

bool Game::canToFoundation(unsigned card) const
{
    return card < 52 && s_.foundation[suitOf(card)] == rankOf(card);
}

bool Game::draw()
{
    if (!started_) return false;
    if (s_.stockCount) {
        push();
        for (unsigned i = 0; i < s_.drawCount && s_.stockCount; ++i) s_.waste[s_.wasteCount++] = s_.stock[--s_.stockCount];
        return true;
    }
    if (!s_.wasteCount) return false;
    push();
    for (unsigned i = s_.wasteCount; i > 0; --i) s_.stock[s_.stockCount++] = s_.waste[i - 1];
    s_.wasteCount = 0;
    return true;
}

bool Game::canWasteToColumn(unsigned column) const
{
    return s_.wasteCount && canPlace(s_.waste[s_.wasteCount - 1], column);
}

bool Game::wasteToColumn(unsigned column)
{
    if (!canWasteToColumn(column)) return false;
    push();
    s_.column[column][s_.columnCount[column]++] = s_.waste[--s_.wasteCount];
    return true;
}

bool Game::wasteToFoundation()
{
    if (!s_.wasteCount || !canToFoundation(s_.waste[s_.wasteCount - 1])) return false;
    push();
    const unsigned card = s_.waste[--s_.wasteCount];
    ++s_.foundation[suitOf(card)];
    return true;
}

bool Game::canColumnToColumn(unsigned from, unsigned index, unsigned to) const
{
    if (from >= COLUMNS || to >= COLUMNS || from == to) return false;
    if (index >= s_.columnCount[from] || index < s_.columnDown[from]) return false;
    for (unsigned i = index; i + 1 < s_.columnCount[from]; ++i) {
        const unsigned a = s_.column[from][i], b = s_.column[from][i + 1];
        if (isRed(a) == isRed(b) || rankOf(a) != rankOf(b) + 1) return false;
    }
    if (s_.columnCount[to] + (s_.columnCount[from] - index) > COLUMN_CAPACITY) return false;
    return canPlace(s_.column[from][index], to);
}

bool Game::columnToColumn(unsigned from, unsigned index, unsigned to)
{
    if (!canColumnToColumn(from, index, to)) return false;
    push();
    const unsigned run = s_.columnCount[from] - index;
    memcpy(&s_.column[to][s_.columnCount[to]], &s_.column[from][index], run);
    s_.columnCount[to] = static_cast<uint8_t>(s_.columnCount[to] + run);
    s_.columnCount[from] = static_cast<uint8_t>(index);
    flip(from);
    return true;
}

bool Game::columnToFoundation(unsigned column)
{
    if (column >= COLUMNS || !s_.columnCount[column]) return false;
    const unsigned card = s_.column[column][s_.columnCount[column] - 1];
    if (s_.columnCount[column] <= s_.columnDown[column] || !canToFoundation(card)) return false;
    push();
    --s_.columnCount[column];
    ++s_.foundation[suitOf(card)];
    flip(column);
    return true;
}

bool Game::foundationToColumn(unsigned suit, unsigned column)
{
    if (suit >= 4 || !s_.foundation[suit]) return false;
    const unsigned card = suit * 13 + s_.foundation[suit] - 1;
    if (!canPlace(card, column) || s_.columnCount[column] >= COLUMN_CAPACITY) return false;
    push();
    --s_.foundation[suit];
    s_.column[column][s_.columnCount[column]++] = static_cast<uint8_t>(card);
    return true;
}

bool Game::autoStep()
{
    if (wasteToFoundation()) return true;
    for (unsigned c = 0; c < COLUMNS; ++c) if (columnToFoundation(c)) return true;
    return false;
}

bool Game::canAutoFinish() const
{
    if (!started_ || won()) return false;
    for (unsigned c = 0; c < COLUMNS; ++c) if (s_.columnDown[c]) return false;
    return true;
}

bool Game::autoFinishStep(unsigned &idle)
{
    if (!canAutoFinish()) return false;
    if (autoStep()) { idle = 0; return true; }
    const unsigned cards = s_.stockCount + s_.wasteCount;
    if (cards == 0 || idle > cards) return false;
    ++idle;
    return draw();
}

bool Game::hint(Hint &out) const
{
    out = Hint{};
    if (s_.wasteCount && canToFoundation(s_.waste[s_.wasteCount - 1])) {
        out.kind = Hint::WASTE_FOUNDATION;
        return true;
    }
    for (unsigned c = 0; c < COLUMNS; ++c) {
        if (s_.columnCount[c] > s_.columnDown[c] && canToFoundation(s_.column[c][s_.columnCount[c] - 1])) {
            out = {Hint::COLUMN_FOUNDATION, static_cast<uint8_t>(c), static_cast<uint8_t>(s_.columnCount[c] - 1), 0};
            return true;
        }
    }
    // A move that turns a face-down card, or a king run into an empty column from a stack.
    for (unsigned from = 0; from < COLUMNS; ++from) {
        if (s_.columnCount[from] == s_.columnDown[from]) continue;
        const unsigned index = s_.columnDown[from];
        for (unsigned to = 0; to < COLUMNS; ++to) {
            if (!canColumnToColumn(from, index, to)) continue;
            if (index > 0 || s_.columnCount[to]) {
                out = {Hint::COLUMN_COLUMN, static_cast<uint8_t>(from), static_cast<uint8_t>(index),
                       static_cast<uint8_t>(to)};
                return true;
            }
        }
    }
    if (s_.wasteCount) {
        for (unsigned to = 0; to < COLUMNS; ++to) {
            if (canWasteToColumn(to)) {
                out = {Hint::WASTE_COLUMN, 0, 0, static_cast<uint8_t>(to)};
                return true;
            }
        }
    }
    // Moving a lower run onto another column is only useful when it makes room or reveals nothing,
    // so it is offered last and never for a king already at the bottom of its column.
    for (unsigned from = 0; from < COLUMNS; ++from) {
        for (unsigned index = s_.columnDown[from]; index < s_.columnCount[from]; ++index) {
            for (unsigned to = 0; to < COLUMNS; ++to) {
                if (!canColumnToColumn(from, index, to)) continue;
                if (index == 0 && s_.columnCount[to] == 0) continue;
                if (index == s_.columnDown[from] && index == 0) continue;
                out = {Hint::COLUMN_COLUMN, static_cast<uint8_t>(from), static_cast<uint8_t>(index),
                       static_cast<uint8_t>(to)};
                return true;
            }
        }
    }
    if (s_.stockCount || s_.wasteCount) {
        out.kind = Hint::DRAW;
        return true;
    }
    return false;
}

} // namespace Solitaire
