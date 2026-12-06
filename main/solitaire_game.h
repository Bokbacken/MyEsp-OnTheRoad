#pragma once

#include <cstdint>

namespace Solitaire {

constexpr unsigned COLUMNS = 7;
constexpr unsigned COLUMN_CAPACITY = 19;   // 6 face-down + 13 face-up at most
constexpr unsigned STOCK_CAPACITY = 24;
constexpr unsigned UNDO_DEPTH = 32;

// Card id 0..51: suit = id / 13 (0 spades, 1 hearts, 2 diamonds, 3 clubs), rank = id % 13 (0 = ace).
inline unsigned suitOf(unsigned card) { return card / 13; }
inline unsigned rankOf(unsigned card) { return card % 13; }
inline bool isRed(unsigned card) { const unsigned s = suitOf(card); return s == 1 || s == 2; }

struct State {
    uint8_t stock[STOCK_CAPACITY] = {};   // next card to draw is stock[stockCount - 1]
    uint8_t stockCount = 0;
    uint8_t waste[STOCK_CAPACITY] = {};   // playable card is waste[wasteCount - 1]
    uint8_t wasteCount = 0;
    uint8_t foundation[4] = {};           // cards placed per suit
    uint8_t column[COLUMNS][COLUMN_CAPACITY] = {};
    uint8_t columnCount[COLUMNS] = {};
    uint8_t columnDown[COLUMNS] = {};     // face-down cards at the bottom of each column
    uint8_t drawCount = 1;
    uint16_t moves = 0;
};

struct Hint {
    enum Kind : uint8_t { NONE, DRAW, WASTE_FOUNDATION, WASTE_COLUMN, COLUMN_FOUNDATION, COLUMN_COLUMN };
    Kind kind = NONE;
    uint8_t from = 0;    // source column
    uint8_t index = 0;   // first moved card in the source column
    uint8_t to = 0;      // destination column
};

class Game {
public:
    // Deterministic deal for a seed; `draw` is 1 or 3.
    void start(uint32_t seed, unsigned draw);
    // Replaces the state from a saved copy. Returns false if it is not a consistent deck.
    bool restore(uint32_t seed, const State &saved);

    const State &state() const { return s_; }
    uint32_t seed() const { return seed_; }
    bool won() const;
    bool started() const { return started_; }

    // Stock click: draws one or three cards, or turns the waste over when the stock is empty.
    bool draw();
    bool wasteToColumn(unsigned column);
    bool wasteToFoundation();
    // Moves the face-up run starting at `index` of `from`.
    bool columnToColumn(unsigned from, unsigned index, unsigned to);
    bool columnToFoundation(unsigned column);
    bool foundationToColumn(unsigned suit, unsigned column);

    bool canColumnToColumn(unsigned from, unsigned index, unsigned to) const;
    bool canWasteToColumn(unsigned column) const;
    bool canToFoundation(unsigned card) const;

    // One card to a foundation (waste first, then columns). False when none can go.
    bool autoStep();
    // True when no card is face down, so the rest can be played out automatically.
    bool canAutoFinish() const;
    // One step of the automatic finish: a card to a foundation, otherwise a stock draw/recycle.
    // `idle` counts the draws since the last foundation move; false once nothing more can be done.
    bool autoFinishStep(unsigned &idle);
    bool hint(Hint &out) const;
    bool undo();
    bool canUndo() const { return undoCount_ != 0; }

private:
    void push();
    void flip(unsigned column);
    bool canPlace(unsigned card, unsigned column) const;

    State s_;
    State undo_[UNDO_DEPTH];
    uint8_t undoHead_ = 0, undoCount_ = 0;
    uint32_t seed_ = 0;
    bool started_ = false;
};

} // namespace Solitaire
