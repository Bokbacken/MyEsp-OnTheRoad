#include <cstdio>
#include <cstring>

#include "hitori_game.h"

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

// Verifies the three Hitori rules for the planted solution, independently of the solver.
static bool solutionObeysRules(const Hitori::Puzzle &p)
{
    const unsigned n = p.size;
    for (unsigned i = 0; i < n * n; ++i) {
        const unsigned r = i / n, c = i % n;
        if (p.black[i]) {
            if (c + 1 < n && p.black[i + 1]) return false;
            if (r + 1 < n && p.black[i + n]) return false;
        }
        if (p.black[i]) continue;
        for (unsigned k = 0; k < n; ++k) {
            if (k != c && !p.black[r * n + k] && p.numbers[r * n + k] == p.numbers[i]) return false;
            if (k != r && !p.black[k * n + c] && p.numbers[k * n + c] == p.numbers[i]) return false;
        }
    }
    bool seen[81] = {};
    unsigned queue[81], head = 0, tail = 0, total = 0;
    for (unsigned i = 0; i < n * n; ++i) {
        if (p.black[i]) continue;
        ++total;
        if (!tail) { queue[tail++] = i; seen[i] = true; }
    }
    unsigned reached = tail;
    while (head < tail) {
        const unsigned i = queue[head++], r = i / n, c = i % n;
        const int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
        for (int d = 0; d < 4; ++d) {
            const int rr = int(r) + dr[d], cc = int(c) + dc[d];
            if (rr < 0 || cc < 0 || rr >= int(n) || cc >= int(n)) continue;
            const unsigned j = rr * n + cc;
            if (seen[j] || p.black[j]) continue;
            seen[j] = true;
            ++reached;
            queue[tail++] = j;
        }
    }
    return reached == total;
}

int main()
{
    CHECK(Hitori::levelSize(0) == 5 && Hitori::levelSize(1) == 7);
    CHECK(Hitori::levelSize(2) == 9 && Hitori::levelSize(3) == 9);

    for (unsigned level = 0; level < Hitori::LEVEL_COUNT; ++level) {
        unsigned generated = 0;
        for (uint32_t seed = 1; seed <= 40; ++seed) {
            Hitori::Puzzle p;
            if (!Hitori::generate(seed, level, p)) continue;
            ++generated;
            CHECK(p.size == Hitori::levelSize(level));
            CHECK(solutionObeysRules(p));
            CHECK(Hitori::countSolutions(p.numbers, p.size, 2) == 1);
            unsigned blacks = 0;
            for (unsigned i = 0; i < p.size * p.size; ++i) blacks += p.black[i];
            CHECK(blacks >= p.size * p.size / 8);
            Hitori::Puzzle again;
            CHECK(Hitori::generate(seed, level, again));
            CHECK(!memcmp(&p, &again, sizeof(p)));
        }
        CHECK(generated >= 38);
        std::printf("level %u: %u/40 generated\n", level, generated);
    }

    // A puzzle with two disjoint ways to resolve the same repeat is not unique.
    const uint8_t ambiguous[] = {1, 1, 2, 2, 1, 1, 2, 2, 3, 3, 4, 4, 4, 4, 3, 3};
    CHECK(Hitori::countSolutions(ambiguous, 4, 2) != 1);
    CHECK(Hitori::countSolutions(nullptr, 4, 2) == 0);
    CHECK(Hitori::countSolutions(ambiguous, 4, 0) == 0);

    Hitori::Game game;
    CHECK(!game.started() && !game.complete());
    CHECK(!game.start(9, 1));
    CHECK(game.start(0, 7));
    CHECK(game.started() && game.size() == 5 && game.cells() == 25 && game.level() == 0);
    CHECK(!game.complete());

    Hitori::Puzzle solution;
    CHECK(Hitori::generate(game.seed(), 0, solution));
    for (unsigned i = 0; i < 25; ++i) CHECK(game.number(i) == solution.numbers[i]);

    unsigned open = 99, shaded = 99;
    for (unsigned i = 0; i < 25; ++i) (solution.black[i] ? shaded : open) = i;
    CHECK(open < 25 && shaded < 25);
    CHECK(game.cycle(open) && game.mark(open) == Hitori::BLACK && game.wrong(open));
    CHECK(game.anyWrong());
    CHECK(game.cycle(open) && game.mark(open) == Hitori::CIRCLE && !game.wrong(open));
    CHECK(game.cycle(open) && game.mark(open) == Hitori::OPEN);
    CHECK(game.undo() && game.mark(open) == Hitori::CIRCLE);
    CHECK(game.undo() && game.undo() && game.mark(open) == Hitori::OPEN && !game.undo());
    CHECK(!game.cycle(25));

    CHECK(game.cycle(shaded) && game.cycle(shaded) && game.wrong(shaded));
    game.reset();
    for (unsigned i = 0; i < 25; ++i)
        if (solution.black[i]) game.cycle(i);
    CHECK(game.complete() && !game.anyWrong());
    unsigned hinted = 99;
    CHECK(!game.hint(hinted));
    // A wrongly shaded cell is hinted before a missing one; applying is one undoable step.
    game.reset();
    CHECK(game.hint(hinted) && solution.black[hinted] && game.applyHint(hinted));
    CHECK(game.mark(hinted) == Hitori::BLACK && game.undo() && game.mark(hinted) == Hitori::OPEN);
    game.cycle(open);
    CHECK(game.hint(hinted) && hinted == open && game.applyHint(open) && game.mark(open) == Hitori::OPEN);
    CHECK(!game.applyHint(open) && !game.applyHint(25));
    game.reset();
    for (unsigned i = 0; i < 25; ++i)
        if (solution.black[i]) game.cycle(i);
    // Circled and open cells both count as unshaded.
    game.cycle(open);
    game.cycle(open);
    CHECK(game.complete());

    uint8_t saved[25];
    memcpy(saved, game.marks(), sizeof(saved));
    Hitori::Game restored;
    CHECK(restored.restore(0, game.seed(), saved, 25));
    CHECK(restored.complete() && restored.mark(open) == Hitori::CIRCLE);
    CHECK(!restored.restore(0, game.seed(), saved, 24) || restored.mark(open) == Hitori::OPEN);
    saved[0] = 9;
    CHECK(restored.restore(0, game.seed(), saved, 25) && restored.mark(0) == Hitori::OPEN);
    CHECK(!restored.restore(7, 1, saved, 25));

    // Duplicate visible numbers are flagged until one of them is shaded.
    game.reset();
    unsigned a = 99, b = 99;
    for (unsigned i = 0; i < 25 && a == 99; ++i)
        for (unsigned j = i + 1; j < 25; ++j)
            if ((i / 5 == j / 5 || i % 5 == j % 5) && game.number(i) == game.number(j)) { a = i; b = j; break; }
    CHECK(a < 25 && game.conflict(a) && game.conflict(b));
    game.cycle(a);
    CHECK(!game.conflict(a));

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
