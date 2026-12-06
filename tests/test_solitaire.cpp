#include <cstdio>
#include <initializer_list>
#include <cstring>

#include "solitaire_game.h"

static int failures = 0;
static int checks = 0;

#define CHECK(expression)                                                                    \
    do {                                                                                     \
        ++checks;                                                                            \
        if (!(expression)) {                                                                 \
            ++failures;                                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expression);                     \
        }                                                                                    \
    } while (0)

using namespace Solitaire;

static unsigned card(unsigned suit, unsigned rank) { return suit * 13 + rank; }

static State emptyState()
{
    State s;
    s.drawCount = 1;
    return s;
}

static unsigned countCards(const State &s)
{
    unsigned n = s.stockCount + s.wasteCount;
    for (unsigned i = 0; i < 4; ++i) n += s.foundation[i];
    for (unsigned c = 0; c < COLUMNS; ++c) n += s.columnCount[c];
    return n;
}

int main()
{
    // Deal: 28 tableau cards, 24 stock, all 52 unique, deterministic per seed.
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        Game g, h;
        g.start(seed, 1);
        h.start(seed, 1);
        const State &s = g.state();
        bool seen[52] = {};
        CHECK(countCards(s) == 52 && s.stockCount == 24);
        for (unsigned c = 0; c < COLUMNS; ++c) {
            CHECK(s.columnCount[c] == c + 1 && s.columnDown[c] == c);
            for (unsigned i = 0; i < s.columnCount[c]; ++i) { CHECK(!seen[s.column[c][i]]); seen[s.column[c][i]] = true; }
        }
        for (unsigned i = 0; i < s.stockCount; ++i) { CHECK(!seen[s.stock[i]]); seen[s.stock[i]] = true; }
        CHECK(memcmp(&g.state(), &h.state(), sizeof(State)) == 0);
        Game restored;
        CHECK(restored.restore(seed, s));
    }
    {
        Game a, b;
        a.start(1, 1);
        b.start(2, 1);
        CHECK(memcmp(&a.state(), &b.state(), sizeof(State)) != 0);
    }

    // Draw 1 / draw 3 and recycling keep the original order.
    for (unsigned draw : {1u, 3u}) {
        Game g;
        g.start(7, draw);
        uint8_t first[STOCK_CAPACITY];
        memcpy(first, g.state().stock, sizeof(first));
        const unsigned total = g.state().stockCount;
        unsigned guard = 0;
        while (g.state().stockCount && guard++ < 40) CHECK(g.draw());
        CHECK(g.state().wasteCount == total && g.state().stockCount == 0);
        CHECK(g.draw());   // recycle
        CHECK(g.state().stockCount == total && g.state().wasteCount == 0);
        CHECK(memcmp(first, g.state().stock, total) == 0);
        CHECK(g.draw() && g.state().wasteCount == (draw == 3 ? 3u : 1u));
    }

    // Column rules on a hand-built position (the rest of the deck sits in the foundations/stock).
    {
        // Direct moves on a hand-built position (restore is bypassed by building with start + play is
        // not possible, so use restore with a valid full deck: put filler cards in the foundations).
        State s = emptyState();
        // Build: columns hold specific cards; foundations hold the lower cards of each suit.
        // spades: 0..6 in foundation (A-7), hearts 0..4, diamonds 0..4, clubs 0..5
        s.foundation[0] = 7; s.foundation[1] = 5; s.foundation[2] = 5; s.foundation[3] = 6;
        auto put = [&](unsigned c, unsigned suit, unsigned rank) { s.column[c][s.columnCount[c]++] = static_cast<uint8_t>(card(suit, rank)); };
        // Remaining 52 - (7+5+5+6) = 29 cards must all be placed; spread them over columns/stock/waste.
        bool used[52] = {};
        for (unsigned suit = 0; suit < 4; ++suit) for (unsigned r = 0; r < s.foundation[suit]; ++r) used[card(suit, r)] = true;
        // face-down filler: column 6 gets as many unused cards as fit, rest to stock
        auto fillerNext = [&]() -> int { for (unsigned c = 0; c < 52; ++c) if (!used[c]) return int(c); return -1; };
        // Specific cards under test
        put(0, 1, 5);                // 6 of hearts alone in column 0
        used[card(1, 5)] = true;
        put(1, 0, 8); put(1, 1, 6); used[card(0, 8)] = used[card(1, 6)] = true;  // 9s (down), 7h
        s.columnDown[1] = 1;
        put(2, 0, 12); used[card(0, 12)] = true;                                  // king of spades
        put(3, 3, 6); put(3, 2, 5); used[card(3, 6)] = used[card(2, 5)] = true;   // 7c, 6d run (wrong: 7c black, 6d red OK)
        put(4, 2, 7); used[card(2, 7)] = true;                                    // 8d
        // Rest to stock (24) and waste (remainder), keeping the playable waste card an ace-less filler
        for (int c = fillerNext(); c >= 0; c = fillerNext()) {
            used[c] = true;
            if (s.stockCount < STOCK_CAPACITY) s.stock[s.stockCount++] = static_cast<uint8_t>(c);
            else if (s.wasteCount < STOCK_CAPACITY) s.waste[s.wasteCount++] = static_cast<uint8_t>(c);
            else put(5, suitOf(c), rankOf(c));
        }
        Game g;
        const bool ok = g.restore(3, s);
        CHECK(ok);
        if (ok) {
            CHECK(g.canColumnToColumn(3, 0, 4));      // 7c,6d run onto 8d
            CHECK(!g.canColumnToColumn(3, 1, 0));     // 6d onto 6h: wrong rank
            CHECK(!g.canColumnToColumn(1, 0, 4));     // face-down card cannot move
            const State before = g.state();
            CHECK(g.columnToColumn(3, 0, 4) && g.state().columnCount[4] == 3 && g.state().columnCount[3] == 0);
            CHECK(g.undo() && memcmp(&before.column[3], &g.state().column[3], sizeof(before.column[3])) == 0);
            CHECK(!g.undo());
        }
    }

    // Automatic finish: every card face up, foundations hold A-10 of each suit.
    for (int stuck = 0; stuck < 2; ++stuck) {
        State s = emptyState();
        for (unsigned i = 0; i < 4; ++i) s.foundation[i] = 10;
        auto put = [&](unsigned c, unsigned suit, unsigned rank) { s.column[c][s.columnCount[c]++] = static_cast<uint8_t>(card(suit, rank)); };
        // K, Q, J of each suit per column; the club jack is in the stock, or (stuck) the heart jack is under its king.
        put(0, 0, 12); put(0, 1, 11); put(0, 0, 10);
        put(2, 2, 12); put(2, 0, 11); put(2, 2, 10);
        put(3, 3, 12); put(3, 2, 11);
        if (!stuck) { put(1, 1, 12); put(1, 3, 11); put(1, 1, 10); s.stock[s.stockCount++] = static_cast<uint8_t>(card(3, 10)); }
        else { put(1, 1, 10); put(1, 1, 12); put(1, 3, 11); s.stock[s.stockCount++] = static_cast<uint8_t>(card(3, 10)); }
        Game g;
        CHECK(g.restore(5, s));
        CHECK(g.canAutoFinish());
        unsigned idle = 0, guard = 0;
        while (g.autoFinishStep(idle) && guard++ < 200) {}
        CHECK(guard < 200);
        CHECK(g.won() == (stuck == 0));
    }
    {
        Game g;
        g.start(2, 1);
        unsigned idle = 0;
        CHECK(!g.canAutoFinish() && !g.autoFinishStep(idle));   // face-down cards remain
    }

    // Foundation and flipping: build a tiny endgame through the public API.
    {
        Game g;
        g.start(11, 1);
        // Auto-play whatever is available: invariants must hold at every step.
        unsigned steps = 0;
        for (int i = 0; i < 300; ++i) {
            Hint h;
            if (!g.hint(h)) break;
            bool ok = false;
            switch (h.kind) {
            case Hint::DRAW: ok = g.draw(); break;
            case Hint::WASTE_FOUNDATION: ok = g.wasteToFoundation(); break;
            case Hint::WASTE_COLUMN: ok = g.wasteToColumn(h.to); break;
            case Hint::COLUMN_FOUNDATION: ok = g.columnToFoundation(h.from); break;
            case Hint::COLUMN_COLUMN: ok = g.columnToColumn(h.from, h.index, h.to); break;
            default: break;
            }
            CHECK(ok);
            CHECK(countCards(g.state()) == 52);
            for (unsigned c = 0; c < COLUMNS; ++c)
                CHECK(g.state().columnCount[c] == 0 || g.state().columnDown[c] < g.state().columnCount[c]);
            ++steps;
        }
        CHECK(steps > 0);
        Game copy;
        CHECK(copy.restore(11, g.state()));
    }

    // Many seeds: the hint loop never produces an invalid move or corrupts the deck.
    for (uint32_t seed = 1; seed <= 300; ++seed) {
        Game g;
        g.start(seed, seed % 2 ? 1 : 3);
        for (int i = 0; i < 400 && !g.won(); ++i) {
            Hint h;
            if (!g.hint(h)) break;
            bool ok = false;
            switch (h.kind) {
            case Hint::DRAW: ok = g.draw(); break;
            case Hint::WASTE_FOUNDATION: ok = g.wasteToFoundation(); break;
            case Hint::WASTE_COLUMN: ok = g.wasteToColumn(h.to); break;
            case Hint::COLUMN_FOUNDATION: ok = g.columnToFoundation(h.from); break;
            case Hint::COLUMN_COLUMN: ok = g.columnToColumn(h.from, h.index, h.to); break;
            default: break;
            }
            if (!ok) { CHECK(ok); break; }
        }
        CHECK(countCards(g.state()) == 52);
        Game copy;
        CHECK(copy.restore(seed, g.state()));
    }

    // Auto-fill finishes a position where everything can go to the foundations.
    {
        State s = emptyState();
        for (unsigned suit = 0; suit < 4; ++suit) s.foundation[suit] = 11;   // up to J
        unsigned col = 0;
        for (unsigned suit = 0; suit < 4; ++suit) {
            s.column[col][s.columnCount[col]++] = static_cast<uint8_t>(card(suit, 12));   // kings
            ++col;
        }
        // queens are in foundation (rank 11 means ranks 0..10 placed) -> the queens are missing
        for (unsigned suit = 0; suit < 4; ++suit) s.waste[s.wasteCount++] = static_cast<uint8_t>(card(suit, 11));
        Game g;
        CHECK(g.restore(5, s));
        unsigned n = 0;
        while (g.autoStep()) ++n;
        CHECK(n == 8 && g.won());
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
