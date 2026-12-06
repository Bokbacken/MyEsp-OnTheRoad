#include <cstdio>
#include <cstring>

#include "colorsort_game.h"

static int failures = 0;
static int checks = 0;

#define CHECK(expression)                                                                    \
    do {                                                                                     \
        ++checks;                                                                            \
        if (!(expression)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expression);                \
            ++failures;                                                                      \
        }                                                                                    \
    } while (0)

using namespace ColorSort;

static bool validDeal(const State &s, unsigned level)
{
    const Level info = levelInfo(level);
    if (s.tubeCount != info.colors + info.empty) return false;
    unsigned colorLocks = 0, tubeLocks = 0, receivers = 0;
    for (unsigned t = 0; t < s.tubeCount; ++t) {
        colorLocks += s.lockKind[t] == LOCK_COLOR;
        tubeLocks += s.lockKind[t] == LOCK_TUBE;
        receivers += s.lockKind[t] == ONLY_COLOR;
        if (s.lockKind[t] && t >= info.colors) return false;
    }
    if (colorLocks != info.colorLocks || tubeLocks != info.tubeLocks || receivers != info.receivers) return false;
    unsigned seen[MAX_COLORS + 1] = {};
    for (unsigned t = 0; t < s.tubeCount; ++t)
        for (unsigned i = 0; i < s.size[t]; ++i) ++seen[s.layers[t][i]];
    for (unsigned c = 1; c <= info.colors; ++c) if (seen[c] != CAPACITY) return false;
    return true;
}

int main()
{
    // Deals are valid, deterministic, unsolved at the start and always solvable by following hints.
    for (unsigned level = 0; level < LEVEL_COUNT; ++level) {
        for (uint32_t seed = 1; seed <= 25; ++seed) {
            Game g;
            CHECK(g.start(level, seed));
            CHECK(validDeal(g.state(), level));
            CHECK(!g.won());
            Game again;
            CHECK(again.start(level, g.seed()) && !memcmp(again.state().layers, g.state().layers, sizeof(g.state().layers)));
            unsigned steps = 0;
            while (!g.won() && steps < 400) {
                Move m;
                if (!g.hint(m)) break;
                CHECK(g.pour(m.from, m.to));
                ++steps;
            }
            CHECK(g.won());
            CHECK(validDeal(g.state(), level));
        }
    }

    // Rules: pouring onto a different colour or a full tube is refused; runs move together.
    {
        State s;
        s.tubeCount = 4;
        const uint8_t a[] = {1, 2, 2, 2}, b[] = {1, 1, 1}, c[] = {2}, d[] = {3, 3, 3, 3};
        memcpy(s.layers[0], a, 4); s.size[0] = 4;
        memcpy(s.layers[1], b, 3); s.size[1] = 3;
        memcpy(s.layers[2], c, 1); s.size[2] = 1;
        memcpy(s.layers[3], d, 4); s.size[3] = 4;
        Game g;
        CHECK(!g.restore(0, 1, s));   // wrong tube count for the level, and colour counts are not four each
        State t;
        t.tubeCount = 6;
        const uint8_t t0[] = {1, 2, 2, 2}, t1[] = {1, 1, 1, 3}, t2[] = {2, 3, 3, 3}, t3[] = {4, 4, 4, 4};
        memcpy(t.layers[0], t0, 4); t.size[0] = 4;
        memcpy(t.layers[1], t1, 4); t.size[1] = 4;
        memcpy(t.layers[2], t2, 4); t.size[2] = 4;
        memcpy(t.layers[3], t3, 4); t.size[3] = 4;
        CHECK(g.restore(0, 7, t));
        CHECK(!g.canPour(0, 1));      // full target
        CHECK(!g.canPour(0, 0));
        CHECK(!g.canPour(4, 0));      // empty source
        CHECK(!g.canPour(3, 0));      // full target
        CHECK(g.pour(0, 4));          // the run of three 2s goes to an empty tube
        CHECK(g.state().size[0] == 1 && g.state().size[4] == 3);
        CHECK(g.pour(2, 0) == false); // top of tube 2 is 3, tube 0 now ends in 1
        CHECK(g.pour(1, 5) && g.state().size[5] == 1 && g.state().layers[5][0] == 3);
        CHECK(g.pour(2, 5) && g.state().size[5] == 4 && g.state().size[2] == 1);
        CHECK(g.pour(2, 4) && g.state().size[4] == 4 && g.won() == false);
        CHECK(g.state().moves == 4);
        CHECK(g.undo() && g.state().moves == 3 && g.state().size[4] == 3 && g.state().size[2] == 1);
        CHECK(g.undo() && g.undo() && g.undo() && !g.undo());
        CHECK(!memcmp(g.state().layers, t.layers, sizeof(t.layers)));
        CHECK(g.state().moves == 0);
    }

    // Restoring rejects tampered saves.
    {
        Game g;
        CHECK(g.start(0, 5));
        State s = g.state();
        CHECK(g.restore(0, g.seed(), s));
        s.layers[0][0] = 9;
        CHECK(!g.restore(0, g.seed(), s));
        s = g.state();
        s.size[0] = 5;
        CHECK(!g.restore(0, g.seed(), s));
        s = g.state();
        s.historyCount = 1;
        s.history[0] = Move{0, 0, 1};
        CHECK(!g.restore(0, g.seed(), s));
    }

    // Restart returns to the dealt position; a position without moves is reported as stuck.
    {
        Game g;
        CHECK(g.start(1, 11));
        const State dealt = g.state();
        Move m;
        CHECK(g.hint(m) && g.pour(m.from, m.to));
        CHECK(g.restart() && !memcmp(g.state().layers, dealt.layers, sizeof(dealt.layers)) && g.state().moves == 0);
        CHECK(!g.stuck());
        State full;
        full.tubeCount = 6;
        const uint8_t t0[] = {1, 2, 1, 2}, t1[] = {2, 1, 2, 1}, t2[] = {3, 4, 3, 4}, t3[] = {4, 3, 4, 3};
        memcpy(full.layers[0], t0, 4); full.size[0] = 4;
        memcpy(full.layers[1], t1, 4); full.size[1] = 4;
        memcpy(full.layers[2], t2, 4); full.size[2] = 4;
        memcpy(full.layers[3], t3, 4); full.size[3] = 4;
        full.size[4] = 0;
        CHECK(g.restore(0, 3, full));
        CHECK(!g.stuck());   // two empty tubes still accept layers
    }

    // Locks: a locked tube is closed until its colour or key tube is finished; finished tubes are inert.
    {
        State s;
        s.tubeCount = 6;
        const uint8_t t0[] = {1, 1, 1, 2}, t1[] = {2, 2, 2, 1}, t2[] = {3, 3, 3, 3}, t3[] = {4, 4, 4, 4};
        memcpy(s.layers[0], t0, 4); s.size[0] = 4;
        memcpy(s.layers[1], t1, 4); s.size[1] = 4;
        memcpy(s.layers[2], t2, 4); s.size[2] = 4;
        memcpy(s.layers[3], t3, 4); s.size[3] = 4;
        s.lockKind[0] = LOCK_COLOR; s.lockArg[0] = 3;   // opens when colour 3 is finished (it already is)
        s.lockKind[1] = LOCK_TUBE;  s.lockArg[1] = 2;   // opens when tube 2 is finished
        Game g;
        CHECK(g.restore(0, 3, s) == false);   // level 0 has no locks
        s.lockKind[0] = s.lockKind[1] = 0; s.lockArg[0] = s.lockArg[1] = 0;
        CHECK(g.restore(0, 3, s));
        CHECK(!g.locked(0) && !g.selectable(2) && !g.canPour(2, 4));   // finished tube cannot be used
        State l;
        l.tubeCount = 10;
        const uint8_t a[] = {1, 2, 3, 4}, b[] = {2, 3, 4, 1}, c[] = {3, 4, 1, 2}, d[] = {4, 1, 2, 3}, e[] = {5, 6, 7, 8},
                      f[] = {6, 7, 8, 5}, h[] = {7, 8, 5, 6}, i[] = {8, 5, 6, 7};
        const uint8_t *tubes[] = {a, b, c, d, e, f, h, i};
        for (unsigned t = 0; t < 8; ++t) { memcpy(l.layers[t], tubes[t], 4); l.size[t] = 4; }
        l.lockKind[0] = LOCK_COLOR; l.lockArg[0] = 5;
        l.lockKind[1] = LOCK_COLOR; l.lockArg[1] = 6;
        Game g2;
        CHECK(g2.restore(4, 9, l));
        CHECK(g2.locked(0) && g2.locked(1) && !g2.selectable(0) && !g2.locked(2));
        CHECK(!g2.canPour(0, 8) && !g2.canPour(2, 0) && g2.canPour(2, 8));
        for (uint32_t seed = 1; seed <= 20; ++seed) {
            // Receiver tubes only ever accept their colour, and only while holding nothing else.
            Game gr;
            CHECK(gr.start(6, seed));
            const State &st = gr.state();
            Move hm;
            for (unsigned step = 0; step < 200 && !gr.won(); ++step) {
                for (unsigned r = 0; r < st.tubeCount; ++r) {
                    if (st.lockKind[r] != ONLY_COLOR) continue;
                    for (unsigned f = 0; f < st.tubeCount; ++f) {
                        if (f == r || !st.size[f] || !gr.canPour(f, r)) continue;
                        CHECK(st.layers[f][st.size[f] - 1] == st.lockArg[r]);
                        CHECK(st.size[r] == 0 || st.layers[r][0] == st.lockArg[r]);
                    }
                }
                if (!gr.hint(hm)) break;
                gr.pour(hm.from, hm.to);
            }
        }
        l.lockKind[0] = LOCK_COLOR; l.lockArg[0] = 9;
        CHECK(!g2.restore(4, 9, l));   // colour out of range
    }

    // Receivers: a finished tube may pour its colour into a receiver waiting for it, nowhere else; dead() agrees with hint().
    for (uint32_t seed = 1; seed <= 30; ++seed) {
        Game g;
        CHECK(g.start(6, seed));
        const State &st = g.state();
        uint32_t rng = seed * 2654435761u + 1;
        for (unsigned step = 0; step < 120 && !g.won(); ++step) {
            for (unsigned f = 0; f < st.tubeCount; ++f)
                for (unsigned t = 0; t < st.tubeCount; ++t)
                    if (g.canPour(f, t) && g.tubeDone(f)) {
                        CHECK(st.lockKind[t] == ONLY_COLOR && st.lockArg[t] == st.layers[f][0]);
                        CHECK(st.lockKind[f] != ONLY_COLOR);
                        CHECK(g.selectable(f));
                    }
            Move hm;
            const bool dead = g.dead();
            const bool hinted = g.hint(hm);
            CHECK(!(dead && hinted));
            if (dead || g.stuck()) break;
            unsigned from = 0, to = 0, found = 0;
            for (unsigned f = 0; f < st.tubeCount; ++f)
                for (unsigned t = 0; t < st.tubeCount; ++t)
                    if (g.canPour(f, t) && (rng = rng * 1664525u + 1013904223u, (rng >> 16) % ++found == 0)) { from = f; to = t; }
            if (!found) break;
            g.pour(from, to);
        }
    }

    // Scoring and the score book
    CHECK(pointsFor(0, 0, 0) == 100 && pointsFor(3, 0, 0) == 400);
    CHECK(pointsFor(0, 2, 5) == 55 && pointsFor(0, 100, 100) == 20 && pointsFor(7, 1000, 1000) == 160);
    CHECK(unlockPoints(0) == 0);
    for (unsigned l = 1; l < LEVEL_COUNT; ++l) CHECK(unlockPoints(l) > unlockPoints(l - 1));
    {
        ScoreBook book;
        CHECK(book.valid() && !book.find(7));
        CHECK(book.award(7, 2, 150) && book.award(7, 2, 50) && book.award(9, 0, 10));
        CHECK(book.find(7) && book.find(7)->points == 200 && book.find(7)->wins[2] == 2 && book.find(9)->wins[0] == 1);
        CHECK(!book.award(0, 0, 1) && !book.award(7, LEVEL_COUNT, 1));
        for (unsigned id = 100; id < 100 + SCORE_PLAYERS; ++id) book.award(uint16_t(id), 0, 1);
        CHECK(book.count == SCORE_PLAYERS && !book.award(5000, 0, 1) && book.award(7, 1, 1));
        book.count = SCORE_PLAYERS + 1;
        CHECK(!book.valid());
    }

    // Fog: only the top run of a fogged tube is visible; locked, empty and later tubes never are
    {
        Game g;
        CHECK(g.start(8, 3));
        const auto &st = g.state();
        unsigned fogged = 0;
        for (unsigned t = 0; t < st.tubeCount; ++t) {
            const unsigned hidden = g.hiddenLayers(t);
            if (hidden) { ++fogged; CHECK(t < 8 && hidden < st.size[t]); }
            if (t >= 8) CHECK(hidden == 0);
        }
        CHECK(fogged > 0 && fogged <= levelInfo(8).fog);
        Game plain;
        CHECK(plain.start(2, 3));
        for (unsigned t = 0; t < plain.state().tubeCount; ++t) CHECK(plain.hiddenLayers(t) == 0);
    }
    // Extra tubes: limited, empty, saved with the state, and still solvable
    {
        Game g;
        CHECK(g.start(0, 5) && g.extraTubes() == 0 && g.canAddTube());
        const unsigned base = g.state().tubeCount;
        CHECK(g.addTube() && g.addTube() && !g.canAddTube() && !g.addTube());
        CHECK(g.state().tubeCount == base + 2 && g.state().size[base] == 0 && g.extraTubes() == 2);
        Game r;
        CHECK(r.restore(0, g.seed(), g.state()) && r.extraTubes() == 2);
        State bad = g.state();
        bad.tubeCount = uint8_t(base + 3);
        CHECK(!r.restore(0, g.seed(), bad));
        Move m;
        CHECK(g.hint(m));
        Game big;
        CHECK(big.start(9, 1) && big.state().tubeCount == 13 && big.addTube() && !big.addTube());   // MAX_TUBES caps it
        CHECK(extraTubeCost(0, 0) == 50 && extraTubeCost(0, 1) == 100 && extraTubeCost(9, 0) == 500);
    }
    // Shared pot: points earned minus points spent; old score files convert
    {
        ScoreBook book;
        CHECK(book.award(4, 1, 300) && book.balance(4) == 300);
        CHECK(book.spend(4, 120) && book.balance(4) == 180 && book.find(4)->points == 300);
        CHECK(!book.spend(4, 181) && book.balance(4) == 180 && !book.spend(9, 1) && book.spend(9, 0));
        auto *old = new ScoreBookV1();
        CHECK(old->valid());
        old->count = 1;
        old->items[0].id = 11;
        old->items[0].wins[3] = 4;
        old->items[0].points = 777;
        ScoreBook conv;
        conv.fromV1(*old);
        delete old;
        CHECK(conv.valid() && conv.find(11) && conv.find(11)->wins[3] == 4 && conv.balance(11) == 777 && conv.find(11)->spent == 0);
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
