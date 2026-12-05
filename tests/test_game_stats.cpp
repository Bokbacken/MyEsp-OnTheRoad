#include <cstdio>
#include <memory>
#include "game_stats.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    using namespace GameStats;
    auto book = std::make_unique<Book>();
    CHECK(book->valid());
    CHECK(!book->begin(0, 0));                 // guest is not recorded
    CHECK(!book->win(0, Result{0, false, 10, 5}));
    CHECK(!book->begin(1, MAX_LEVELS));
    CHECK(book->begin(1, 2));
    CHECK(book->win(1, Result{2, false, 120, 40}));
    CHECK(book->begin(1, 2));
    CHECK(book->win(1, Result{2, false, 90, 50}));
    CHECK(book->begin(1, 2));
    CHECK(book->win(1, Result{2, true, 30, 10}));   // hinted: no record
    const Entry &e = book->find(1)->level[2];
    CHECK(e.played == 3 && e.wins == 3 && e.cleanWins == 2);
    CHECK(e.bestTime == 90 && e.bestMoves == 40);
    CHECK(averageTime(e) == 105 && averageMoves(e) == 45);
    CHECK(book->find(1)->level[0].played == 0);
    CHECK(book->win(2, Result{1, false, 5, 3}));    // win without begin still consistent
    CHECK(book->find(2)->level[1].played == 1);
    CHECK(book->valid());
    CHECK(averageTime(Entry()) == 0);
    for (unsigned id = 3; id <= MAX_PLAYERS; ++id) CHECK(book->begin(uint16_t(id), 0));
    CHECK(!book->begin(500, 0));                    // full
    CHECK(book->valid());
    book->player[0].level[0].wins = 9;
    CHECK(!book->valid());
    printf("%d checks, %d failures\n", checks, fails);
    return fails != 0;
}
