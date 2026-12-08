// cc_game.h - Chip's Challenge game core on top of Cc::Level (see cc_dat.h). Pure C++, host tested.
// Implemented: Chip's movement, static tiles, the clock, monsters (all nine kinds), buttons (green toggle
// walls, red clone machines, brown traps, blue tank reversal), traps, clone machines and teleports.
// Ice (with corners), force floors (incl. random), thief, gravel, pass-once tiles and blocks crushing monsters.
// Chip slides on ice/force floors unless he has the matching boots; a slide step takes SLIDE_PERIOD ticks.
#pragma once
#include "cc_dat.h"

namespace Cc {

enum Dir : uint8_t { N = 0, WEST = 1, S = 2, E = 3 };   // Same order as the N,W,S,E tile groups

enum class Status : uint8_t { PLAYING, WON, DEAD };
enum class Death : uint8_t { NONE, DROWNED, BURNED, BOMB, MONSTER, TIME };

struct Creature { uint8_t x, y, tile; };   // Monster tile code (0x40-0x63), direction in the low two bits

class Game {
public:
    void load(const Level &lv);

    // Chip tries to step one tile. Always turns to face `d`. Returns true if Chip moved.
    bool move(Dir d);

    // Things that happened since the last call (for sound): bit flags of Event.
    enum Event : unsigned { EV_CHIP = 1, EV_ITEM = 2, EV_BUTTON = 4, EV_DOOR = 8, EV_SOCKET = 16, EV_BUMP = 32, EV_PUSH = 64, EV_TELEPORT = 128 };
    unsigned takeEvents() { const unsigned e = m_events; m_events = 0; return e; }

    // Advances the game by one tick (1/20 s): monsters move every MONSTER_PERIOD ticks, and timed levels end in
    // Death::TIME when the time runs out. Returns true when monsters moved (the board needs redrawing).
    bool tick();
    static constexpr unsigned MONSTER_PERIOD = 4;
    bool timed() const { return m_level.timeLimit != 0; }
    unsigned secondsLeft() const { return (m_ticksLeft + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND; }
    static constexpr unsigned TICKS_PER_SECOND = 20;
    static constexpr unsigned SLIDE_PERIOD = 2;
    // True while Chip slides on ice: his own steps are ignored (force floors can be steered).
    bool inputLocked() const;
    bool sliding() const { return m_sliding; }
    // Held direction (-1 = none): on a force floor Chip steps that way instead of sliding on, as in the original.
    void setSteer(int d) { m_steer = d; }
    void setGod(bool on) { m_god = on; m_saved = 0; }
    unsigned saved() const { return m_saved; }   // Deaths avoided by cheat mode   // Cheat mode: Chip cannot die
    // Tap-to-walk planning. canStep() says whether Chip could safely step from (x, y) one tile in `d`
    // with his current keys/chips: it avoids blocks, monsters, walls, locked doors and deadly tiles.
    // nextStep() finds the shortest such route to (tx, ty) and returns its first direction; the caller
    // replans after each step, so picked-up keys and opened doors are taken into account.
    bool canStep(int x, int y, Dir d) const;
    bool nextStep(int tx, int ty, Dir &first) const;

    Status status() const { return m_status; }
    Death death() const { return m_death; }
    int chipX() const { return m_cx; }
    int chipY() const { return m_cy; }
    Dir facing() const { return m_face; }
    unsigned chipsLeft() const { return m_chipsLeft; }
    unsigned key(unsigned color) const { return color < 4 ? m_keys[color] : 0; }   // Blue, red, green, yellow
    bool boots(unsigned kind) const { return kind < 4 && m_boots[kind]; }          // Flippers, fire, ice, suction
    bool showingHint() const { return m_hint; }
    const char *hint() const { return m_level.hint; }
    const Level &level() const { return m_level; }

    // For drawing: the terrain/item at a cell, a pushed block (0x0A or 0), and the creatures.
    uint8_t under(int x, int y) const { return m_under[y * W + x]; }
    bool block(int x, int y) const { return m_block[y * W + x]; }
    unsigned creatureCount() const { return m_nCreatures; }
    const Creature &creature(unsigned i) const { return m_creatures[i]; }

private:
    bool creatureAt(int x, int y) const;
    bool thinBlocks(uint8_t tile, Dir side) const;
    bool blockCanEnter(uint8_t t) const;
    bool tryMove(Dir d);
    bool trapOpen(int x, int y) const;
    bool occupied(int x, int y) const;
    bool creatureCanEnter(const Creature &c, Dir d) const;
    bool teleportTarget(int x, int y, int &tx, int &ty) const;
    unsigned rnd();
    void press(int x, int y);
    void stepMonsters();
    void moveCreature(unsigned i, Dir d);
    void updateSlide(Dir moved);
    void slideStep();
    void removeCreature(unsigned i);

    Level m_level;
    uint8_t m_under[CELLS] = {};
    bool m_block[CELLS] = {};
    Creature m_creatures[MAX_MONSTERS] = {};
    unsigned m_nCreatures = 0;
    int m_cx = 0, m_cy = 0;
    Dir m_face = S;
    unsigned m_chipsLeft = 0;
    unsigned m_ticksLeft = 0;
    uint8_t m_keys[4] = {};
    bool m_boots[4] = {};
    bool m_hint = false;
    unsigned m_phase = 0;
    unsigned m_slidePhase = 0;
    bool m_sliding = false;
    int m_steer = -1;
    bool m_god = false;
    unsigned m_saved = 0;
    void kill(Death d) { if (m_god) ++m_saved; else { m_status = Status::DEAD; m_death = d; } }
    Dir m_slideDir = S;
    unsigned m_events = 0;
    bool m_slowTurn = false;   // Teeth and blobs move every other monster step
    uint32_t m_rng = 1;
    Status m_status = Status::PLAYING;
    Death m_death = Death::NONE;
};

}  // namespace Cc
