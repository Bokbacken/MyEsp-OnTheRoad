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

    // Events for sound.
    l = base();
    for (int x = 1; x <= 6; ++x) put(l, x, 5, 0x00);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x02); put(l, 3, 5, 0x64);
    g.load(l);
    CHECK(g.takeEvents() == 0);
    CHECK(g.move(E) && g.takeEvents() == Game::EV_CHIP && g.takeEvents() == 0);
    CHECK(g.move(E) && g.takeEvents() == Game::EV_ITEM);
    CHECK(g.move(E) && g.takeEvents() == 0);
    g.move(N);
    CHECK((g.takeEvents() & Game::EV_BUMP) != 0);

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
    // Monsters: gliders bounce along a corridor; tanks turn at the blue button; teeth hunt Chip.
    auto ticks = [](Game &gm, unsigned n) { for (unsigned i = 0; i < n; ++i) gm.tick(); };
    auto corridor = [](Level &lv, int x0, int x1) { lv = base(); for (int x = x0; x <= x1; ++x) put(lv, x, 5, 0x00); };
    corridor(l, 1, 6);
    put(l, 2, 5, 0x53);   // Glider heading east
    g.load(l);
    ticks(g, 3); CHECK(g.creature(0).x == 2);
    ticks(g, 1); CHECK(g.creature(0).x == 3);
    ticks(g, 8); CHECK(g.creature(0).x == 5);
    ticks(g, 4); CHECK(g.creature(0).x == 6);
    ticks(g, 4); CHECK(g.creature(0).x == 5 && (g.creature(0).tile & 3) == WEST);   // Dead end: turns back
    corridor(l, 1, 6);
    put(l, 2, 5, 0x4F); put(l, 4, 5, 0x28);   // Tank heading east, blue button ahead
    g.load(l);
    ticks(g, 8); CHECK(g.creature(0).x == 4 && (g.creature(0).tile & 3) == WEST);
    ticks(g, 4); CHECK(g.creature(0).x == 3);
    corridor(l, 1, 6);
    put(l, 6, 5, 0x6E); put(l, 1, 5, 0x54);   // Teeth chase Chip: one step per 8 ticks
    g.load(l);
    ticks(g, 4); CHECK(g.creature(0).x == 1);
    ticks(g, 4); CHECK(g.creature(0).x == 2);
    ticks(g, 8 * 3); CHECK(g.status() == Status::PLAYING && g.creature(0).x == 5);
    ticks(g, 8); CHECK(g.status() == Status::DEAD && g.death() == Death::MONSTER);

    // A fireball that walks into water is put out; a glider swims on.
    corridor(l, 1, 6);
    put(l, 2, 5, 0x47); put(l, 3, 5, 0x03);
    g.load(l);
    ticks(g, 4); CHECK(g.creatureCount() == 0);
    corridor(l, 1, 6);
    put(l, 2, 5, 0x53); put(l, 3, 5, 0x03);
    g.load(l);
    ticks(g, 4); CHECK(g.creatureCount() == 1 && g.creature(0).x == 3);

    // A monster that walks onto a bomb sets it off: both vanish.
    corridor(l, 1, 6);
    put(l, 2, 5, 0x53); put(l, 3, 5, 0x2A);
    g.load(l);
    ticks(g, 4); CHECK(g.creatureCount() == 0 && g.under(3, 5) == 0);

    // Green button flips toggle walls; red button releases a clone from the machine; teleports link.
    corridor(l, 1, 6);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x23); put(l, 3, 5, 0x25);
    g.load(l);
    CHECK(g.move(E) && g.under(3, 5) == 0x26 && g.move(E));
    corridor(l, 1, 6);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x24);
    for (int x = 3; x <= 6; ++x) put(l, x, 3, 0x00);
    l.top[3 * W + 4] = 0x4B; l.bottom[3 * W + 4] = 0x31;   // Ball in a clone machine, facing east
    l.cloneCount = 1; l.clones[0] = {2, 5, 4, 3};
    g.load(l);
    CHECK(g.creatureCount() == 1);
    ticks(g, 16); CHECK(g.creature(0).x == 4 && g.creature(0).y == 3);   // Waits inside the machine
    CHECK(g.move(E) && g.creatureCount() == 2 && g.creature(1).x == 5 && g.creature(1).y == 3);
    corridor(l, 1, 6);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x29); put(l, 6, 5, 0x29);
    g.load(l);
    CHECK(g.move(E) && g.chipX() == 6 && g.chipY() == 5);

    // Traps hold Chip until a linked button is pressed or covered.
    corridor(l, 1, 6);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x2B); put(l, 5, 5, 0x27);
    l.trapCount = 1; l.traps[0] = {5, 5, 2, 5};
    g.load(l);
    CHECK(g.move(E) && g.chipX() == 2 && !g.move(E) && g.chipX() == 2);
    put(l, 5, 5, 0x27); l.top[5 * W + 5] = 0x0A;   // A block on the button
    l.bottom[5 * W + 5] = 0x27;
    g.load(l);
    CHECK(g.move(E) && g.move(E) && g.chipX() == 3);

    // Ice: Chip slides to the end, input is locked meanwhile, and he bounces off walls.
    corridor(l, 1, 8);
    put(l, 1, 5, 0x6F); for (int x = 2; x <= 5; ++x) put(l, x, 5, 0x0C);
    g.load(l);
    CHECK(g.move(E) && g.chipX() == 2 && g.inputLocked() && !g.move(WEST));
    ticks(g, 2 * Game::SLIDE_PERIOD); CHECK(g.chipX() == 4);
    ticks(g, 2 * Game::SLIDE_PERIOD); CHECK(g.chipX() == 6 && !g.inputLocked());   // Off the ice
    put(l, 7, 5, 0x01); put(l, 6, 5, 0x0C);   // Ice against a wall: bounce
    g.load(l);
    CHECK(g.move(E)); ticks(g, 20 * Game::SLIDE_PERIOD); CHECK(g.chipX() == 1 && !g.inputLocked());   // Bounced back along the ice to the start
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x6A);   // Ice boots: no sliding
    g.load(l);
    CHECK(g.move(E) && g.move(E) && g.move(E) && g.chipX() == 4 && !g.inputLocked());

    // Ice corner (walls N and W) turns a northbound slider east.
    corridor(l, 1, 8);
    put(l, 4, 6, 0x6C); put(l, 4, 5, 0x1A); put(l, 5, 5, 0x00);
    g.load(l);
    CHECK(g.move(N) && g.chipX() == 4 && g.chipY() == 5);
    ticks(g, Game::SLIDE_PERIOD); CHECK(g.chipX() == 5 && g.chipY() == 5 && !g.inputLocked());

    // Steering: holding east on a south-bound force floor leaves it at the side opening.
    l = base();
    for (int y = 2; y <= 6; ++y) put(l, 2, y, 0x0D);
    put(l, 2, 1, 0x6E); put(l, 3, 4, 0x00); put(l, 4, 4, 0x00);
    g.load(l);
    g.move(S); g.setSteer(E);
    ticks(g, 4 * Game::SLIDE_PERIOD); CHECK(g.chipX() == 3 && g.chipY() == 4 && !g.sliding());
    g.setSteer(-1);

    // A pushed block detonates a bomb: both disappear.
    l = base();
    put(l, 2, 1, 0x6E); put(l, 3, 1, 0x0A); put(l, 4, 1, 0x2A);
    g.load(l);
    CHECK(g.move(E) && g.chipX() == 3 && !g.block(4, 1) && g.under(4, 1) == 0x00);

    // Cheat mode: water does not kill Chip.
    l = base();
    put(l, 2, 1, 0x6E); put(l, 3, 1, 0x03);
    g.load(l); g.setGod(true);
    g.move(E); CHECK(g.status() == Status::PLAYING && g.saved() == 1);
    g.setGod(false);

    // Force floor pushes Chip along; it can be steered; suction boots ignore it.
    corridor(l, 1, 8);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x13); put(l, 3, 5, 0x13);
    g.load(l);
    CHECK(g.move(E) && g.chipX() == 2 && !g.inputLocked());
    ticks(g, Game::SLIDE_PERIOD); CHECK(g.chipX() == 3);
    ticks(g, Game::SLIDE_PERIOD); CHECK(g.chipX() == 4);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x6B);   // Suction boots on the way
    g.load(l);
    CHECK(g.move(E) && g.move(E) && g.move(E) && g.chipX() == 4);

    // Thief steals boots, pass-once tile becomes a wall, gravel is walkable.
    corridor(l, 1, 8);
    put(l, 1, 5, 0x6F); put(l, 2, 5, 0x6A); put(l, 3, 5, 0x21); put(l, 4, 5, 0x2E); put(l, 5, 5, 0x2D);
    g.load(l);
    CHECK(g.move(E) && g.boots(2) && g.move(E) && !g.boots(2));
    CHECK(g.move(E) && g.move(E) && g.under(4, 5) == 0x01 && g.chipX() == 5);   // Left the pass-once tile

    // A pushed block crushes a monster.
    corridor(l, 1, 8);
    put(l, 1, 5, 0x6F); l.top[5 * W + 2] = 0x0A; l.top[5 * W + 3] = 0x48;
    l.monsterCount = 1; l.monsters[0][0] = 3; l.monsters[0][1] = 5;
    g.load(l);
    CHECK(g.creatureCount() == 1);
    CHECK(g.move(E) && g.creatureCount() == 0 && g.block(3, 5));
    CHECK_DONE();
}
