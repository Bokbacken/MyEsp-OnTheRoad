#include "check.h"
#include "cc_game.h"
#include <string.h>

using namespace Cc;

static Level base() {
    Level l;
    l.chipsNeeded = 1;
    for (int i = 0; i < CELLS; ++i) l.top[i] = 0x01;      // Wall everywhere
    return l;
}
static void put(Level &l, int x, int y, uint8_t t) { l.top[y * W + x] = t; }

int main() {
    // Row y=5: Chip(2) chip(3) socket(4) blue door(5) exit(6); key sits at (2,6) on the way.
    Level l = base();
    for (int x = 2; x <= 8; ++x) put(l, x, 5, 0x00);
    put(l, 2, 5, 0x6E);   // Chip facing south
    put(l, 3, 5, 0x02);
    put(l, 4, 5, 0x22);
    put(l, 5, 5, 0x16);
    put(l, 6, 5, 0x15);
    put(l, 2, 6, 0x64);   // Blue key
    Game g; g.load(l);
    CHECK(g.chipX() == 2 && g.chipY() == 5 && g.facing() == S && g.chipsLeft() == 1);
    CHECK(!g.move(WEST) && g.facing() == WEST && g.chipX() == 2);   // Wall, but Chip turns
    CHECK(g.move(E) && g.chipsLeft() == 0 && g.under(3, 5) == 0);
    CHECK(g.move(E) && g.under(4, 5) == 0);                          // Socket opens with 0 chips left
    CHECK(!g.move(E) && g.chipX() == 4);                             // Blue door needs a key
    CHECK(g.move(WEST) && g.move(WEST));
    CHECK(g.move(S) && g.key(0) == 1);
    CHECK(g.move(N) && g.move(E) && g.move(E));
    CHECK(g.move(E) && g.key(0) == 0 && g.under(5, 5) == 0);
    CHECK(g.move(E) && g.status() == Status::WON);
    CHECK(!g.move(E));                                               // No moves after winning

    // Socket stays shut while chips remain.
    l = base();
    for (int x = 1; x <= 4; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x22);
    g.load(l);
    CHECK(!g.move(E) && g.chipX() == 1);

    // Water and fire: boots protect.
    l = base();
    for (int x = 1; x <= 6; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x68); put(l, 3, 5, 0x03); put(l, 4, 5, 0x04); put(l, 5, 5, 0x69); put(l, 6, 5, 0x04);
    g.load(l);
    CHECK(g.move(E) && g.boots(0) && g.move(E) && g.status() == Status::PLAYING && g.move(E));
    CHECK(g.status() == Status::DEAD && g.death() == Death::BURNED);
    l.top[5 * W + 4] = 0x00;
    g.load(l);
    CHECK(g.move(E) && g.move(E) && g.move(E));
    CHECK(g.move(E) && g.boots(1) && g.move(E) && g.status() == Status::PLAYING);
    l.top[5 * W + 2] = 0x00;
    g.load(l);
    CHECK(g.move(E) && g.move(E) && g.status() == Status::DEAD && g.death() == Death::DROWNED);

    // Blocks: pushed, stuck against walls, sink in water.
    l = base();
    for (int x = 1; x <= 6; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x0A); put(l, 4, 5, 0x03);
    g.load(l);
    CHECK(g.block(2, 5) && g.move(E) && g.block(3, 5) && !g.block(2, 5) && g.chipX() == 2);
    CHECK(g.move(E) && !g.block(3, 5) && !g.block(4, 5) && g.under(4, 5) == 0x0B);   // Block filled the water
    l = base();
    for (int x = 1; x <= 3; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x0A);
    g.load(l);
    CHECK(g.move(E) && !g.move(E) && g.chipX() == 2 && g.block(3, 5));

    // Thin wall on the east side of (2,5) blocks leaving east and entering from the east.
    l = base();
    for (int x = 1; x <= 4; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x09);
    g.load(l);
    CHECK(g.move(E) && !g.move(E) && g.chipX() == 2 && g.move(WEST));

    // Hidden walls: invisible wall appears when bumped; fake blue wall can be walked through.
    l = base();
    for (int x = 1; x <= 4; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x2C); put(l, 3, 5, 0x1E);
    g.load(l);
    CHECK(!g.move(E) && g.under(2, 5) == 0x01);
    l.top[5 * W + 2] = 0x00;
    g.load(l);
    CHECK(g.move(E) && g.move(E) && g.under(3, 5) == 0);

    // Monsters kill on contact; bomb kills; hint is shown while standing on it.
    l = base();
    for (int x = 1; x <= 5; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x2F); put(l, 3, 5, 0x2A); put(l, 4, 5, 0x44);
    strcpy(l.hint, "Hej");
    g.load(l);
    CHECK(g.creatureCount() == 1 && g.creature(0).x == 4);
    CHECK(g.move(E) && g.showingHint() && strcmp(g.hint(), "Hej") == 0);
    CHECK(g.move(E) && !g.showingHint() && g.death() == Death::BOMB);
    l.top[5 * W + 3] = 0x00;
    g.load(l);
    CHECK(g.move(E) && g.move(E) && g.move(E) && g.death() == Death::MONSTER);

    // Layered cells: item on top, floor below; creature on top of a lower-layer tile.
    l = base();
    put(l, 1, 5, 0x6F); l.bottom[5 * W + 1] = 0x00;
    put(l, 2, 5, 0x44); l.bottom[5 * W + 2] = 0x0C;
    g.load(l);
    CHECK(g.under(2, 5) == 0x0C && g.creature(0).tile == 0x44);

    // Tap-to-walk planning avoids water and walls, and waits for keys/chips.
    l = base();
    for (int x = 1; x <= 5; ++x) put(l, x, 5, 0x00);
    for (int x = 2; x <= 4; ++x) put(l, x, 4, 0x00);
    put(l, 1, 5, 0x6E);
    put(l, 3, 5, 0x03);
    g.load(l);
    Dir d = N;
    CHECK(g.nextStep(5, 5, d) && d == E);
    CHECK(g.move(E) && g.nextStep(5, 5, d) && d == N);
    CHECK(!g.nextStep(3, 5, d));                    // Water is not a target
    CHECK(!g.nextStep(2, 5, d));                    // Already there
    CHECK(!g.nextStep(10, 10, d));                  // Walled off
    put(l, 4, 5, 0x22);
    g.load(l);
    CHECK(g.nextStep(4, 4, d) && !g.nextStep(5, 5, d));   // Socket is shut while a chip remains

    // Clock: untimed levels never expire; timed ones die with Death::TIME after the last tick.
    g.load(l);
    for (int i = 0; i < 1000; ++i) g.tick();
    CHECK(!g.timed() && g.status() == Status::PLAYING);
    l.timeLimit = 2;
    g.load(l);
    CHECK(g.timed() && g.secondsLeft() == 2);
    for (unsigned i = 0; i < 20; ++i) g.tick();
    CHECK(g.secondsLeft() == 1 && g.status() == Status::PLAYING);
    for (unsigned i = 0; i < 19; ++i) g.tick();
    CHECK(g.status() == Status::PLAYING);
    g.tick();
    CHECK(g.status() == Status::DEAD && g.death() == Death::TIME && g.secondsLeft() == 0);
    CHECK_DONE();
}
