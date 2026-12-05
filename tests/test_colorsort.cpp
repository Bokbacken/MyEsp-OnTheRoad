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

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
