#include "cc_game.h"

#include <string.h>
namespace Cc {

namespace {

constexpr int DX[4] = {0, -1, 0, 1};
constexpr int DY[4] = {-1, 0, 1, 0};

bool isMonster(uint8_t t) { return t >= 0x40 && t <= 0x63; }
bool isChipTile(uint8_t t) { return (t >= 0x6C && t <= 0x6F) || t == 0x33 || t == 0x34 || t == 0x35 || t == 0x39 || (t >= 0x3C && t <= 0x3F); }
bool isWater(uint8_t t) { return t == 0x03; }
bool isFire(uint8_t t) { return t == 0x04; }
bool isIce(uint8_t t) { return t == 0x0C || (t >= 0x1A && t <= 0x1D); }
bool isForce(uint8_t t) { return t == 0x0D || t == 0x12 || t == 0x13 || t == 0x14 || t == 0x32; }

// Ice corners 1A-1D have walls on N+W, N+E, S+E and S+W; sliding in turns between the two open sides.
bool iceTurn(uint8_t t, Dir d, Dir &out) {
    switch (t) {
    case 0x1A: if (d == N) { out = E; return true; } if (d == WEST) { out = S; return true; } break;
    case 0x1B: if (d == N) { out = WEST; return true; } if (d == E) { out = S; return true; } break;
    case 0x1C: if (d == S) { out = WEST; return true; } if (d == E) { out = N; return true; } break;
    case 0x1D: if (d == S) { out = E; return true; } if (d == WEST) { out = N; return true; } break;
    default: break;
    }
    return false;
}

}  // namespace

void Game::load(const Level &lv) {
    m_level = lv;
    m_nCreatures = 0;
    m_status = Status::PLAYING;
    m_death = Death::NONE;
    m_hint = false;
    for (auto &k : m_keys) k = 0;
    for (auto &b : m_boots) b = false;
    m_chipsLeft = lv.chipsNeeded;
    m_ticksLeft = unsigned(lv.timeLimit) * TICKS_PER_SECOND;
    m_cx = m_cy = 0;
    m_face = S;
    m_phase = 0;
    m_slidePhase = 0;
    m_sliding = false;
    m_events = 0;
    m_slowTurn = false;
    m_rng = 0x2545F491u + lv.number;
    bool foundChip = false;
    for (int i = 0; i < CELLS; ++i) {
        uint8_t top = lv.top[i], bot = lv.bottom[i];
        bool movable = isMonster(top) || isChipTile(top) || top == 0x0A;
        m_block[i] = false;
        m_under[i] = movable ? bot : (top ? top : bot);
        if (top == 0x0A) m_block[i] = true;
        else if (top >= 0x6C && top <= 0x6F && !foundChip) {
            foundChip = true;
            m_cx = i % W; m_cy = i / W; m_face = Dir(top - 0x6C);
        }
    }
    // Monsters move in the order of the level's monster list; any others (e.g. in clone machines) follow.
    static bool added[CELLS];
    memset(added, 0, sizeof(added));
    auto add = [&](int x, int y) {
        const int i = y * W + x;
        if (x < 0 || y < 0 || x >= W || y >= H || added[i] || !isMonster(lv.top[i]) || m_nCreatures >= MAX_MONSTERS) return;
        added[i] = true;
        m_creatures[m_nCreatures++] = {uint8_t(x), uint8_t(y), lv.top[i]};
    };
    for (unsigned k = 0; k < lv.monsterCount; ++k) add(lv.monsters[k][0], lv.monsters[k][1]);
    for (int i = 0; i < CELLS; ++i) add(i % W, i / W);
}

unsigned Game::rnd() {
    m_rng ^= m_rng << 13; m_rng ^= m_rng >> 17; m_rng ^= m_rng << 5;
    return m_rng >> 8;
}

bool Game::occupied(int x, int y) const {
    return (x == m_cx && y == m_cy) || m_block[y * W + x] || creatureAt(x, y);
}

// A trap is open while any button linked to it is held down.
bool Game::trapOpen(int x, int y) const {
    for (unsigned i = 0; i < m_level.trapCount; ++i) {
        const Link &l = m_level.traps[i];
        if (l.targetX == x && l.targetY == y && occupied(l.buttonX, l.buttonY)) return true;
    }
    return false;
}

// The next teleport backwards in reading order that is free; false if there is none.
bool Game::teleportTarget(int x, int y, int &tx, int &ty) const {
    const int start = y * W + x;
    for (int n = 1; n < CELLS; ++n) {
        const int i = (start - n + CELLS) % CELLS;
        if (m_under[i] != 0x29 || m_block[i] || creatureAt(i % W, i / W)) continue;
        tx = i % W; ty = i / W;
        return true;
    }
    return false;
}

// Something stepped on (x, y): buttons act.
void Game::press(int x, int y) {
    const uint8_t t = m_under[y * W + x];
    if (t == 0x23 || t == 0x24 || t == 0x27 || t == 0x28) m_events |= EV_BUTTON;
    if (t == 0x23) {   // Green: toggle walls flip
        for (int i = 0; i < CELLS; ++i) {
            if (m_under[i] == 0x25) m_under[i] = 0x26;
            else if (m_under[i] == 0x26) m_under[i] = 0x25;
        }
    } else if (t == 0x28) {   // Blue: tanks turn around
        for (unsigned i = 0; i < m_nCreatures; ++i)
            if ((m_creatures[i].tile & ~3) == 0x4C) m_creatures[i].tile = uint8_t(0x4C | ((m_creatures[i].tile + 2) & 3));
    } else if (t == 0x24) {   // Red: clone machines release a copy
        for (unsigned k = 0; k < m_level.cloneCount; ++k) {
            const Link &l = m_level.clones[k];
            if (l.buttonX != x || l.buttonY != y || m_nCreatures >= MAX_MONSTERS) continue;
            for (unsigned i = 0; i < m_nCreatures; ++i) {
                const Creature c = m_creatures[i];
                if (c.x != l.targetX || c.y != l.targetY) continue;
                const Dir d = Dir(c.tile & 3);
                if (!creatureCanEnter(c, d)) break;
                m_creatures[m_nCreatures++] = {uint8_t(c.x + DX[d]), uint8_t(c.y + DY[d]), c.tile};
                if (c.x + DX[d] == m_cx && c.y + DY[d] == m_cy) { m_status = Status::DEAD; m_death = Death::MONSTER; }
                break;
            }
        }
    }
}

bool Game::creatureAt(int x, int y) const {
    for (unsigned i = 0; i < m_nCreatures; ++i)
        if (m_creatures[i].x == x && m_creatures[i].y == y) return true;
    return false;
}

// Thin walls 06-09 block the N, W, S, E side; 0x30 blocks S and E.
bool Game::thinBlocks(uint8_t t, Dir side) const {
    if (t >= 0x06 && t <= 0x09) return Dir(t - 0x06) == side;
    if (t == 0x30) return side == S || side == E;
    if (t == 0x1A) return side == N || side == WEST;
    if (t == 0x1B) return side == N || side == E;
    if (t == 0x1C) return side == S || side == E;
    if (t == 0x1D) return side == S || side == WEST;
    return false;
}

bool Game::blockCanEnter(uint8_t t) const {
    switch (t) {
    case 0x00: case 0x03: case 0x04:
    case 0x0C: case 0x1A: case 0x1B: case 0x1C: case 0x1D:
    case 0x0D: case 0x12: case 0x13: case 0x14: case 0x32:
    case 0x23: case 0x24: case 0x27: case 0x28:
        return true;
    default:
        return false;
    }
}

bool Game::canStep(int x, int y, Dir d) const {
    const Dir back = Dir((d + 2) & 3);
    const int nx = x + DX[d], ny = y + DY[d];
    if (nx < 0 || ny < 0 || nx >= W || ny >= H) return false;
    const int cur = y * W + x, ni = ny * W + nx;
    if (thinBlocks(m_under[cur], d) || thinBlocks(m_under[ni], back)) return false;
    if (m_under[cur] == 0x2B && !trapOpen(x, y)) return false;
    if (m_block[ni] || creatureAt(nx, ny)) return false;
    const uint8_t t = m_under[ni];
    switch (t) {
    case 0x01: case 0x05: case 0x36: case 0x37: case 0x38: case 0x1F: case 0x25: case 0x2C: case 0x31:
        return false;
    case 0x16: case 0x17: case 0x18: case 0x19:
        return m_keys[t - 0x16] != 0;
    case 0x22:
        return m_chipsLeft == 0;
    case 0x03: return m_boots[0];
    case 0x04: return m_boots[1];
    case 0x2A: return false;
    default:
        return true;
    }
}

bool Game::nextStep(int tx, int ty, Dir &first) const {
    if (tx < 0 || ty < 0 || tx >= W || ty >= H || (tx == m_cx && ty == m_cy)) return false;
    static uint8_t from[CELLS];   // Direction taken to reach each cell + 1 (0 = unvisited)
    static uint16_t queue[CELLS];
    memset(from, 0, sizeof(from));
    const int start = m_cy * W + m_cx, goal = ty * W + tx;
    unsigned head = 0, tail = 0;
    queue[tail++] = uint16_t(start);
    from[start] = 5;
    while (head < tail && !from[goal]) {
        const int c = queue[head++];
        for (int d = 0; d < 4; ++d) {
            if (!canStep(c % W, c / W, Dir(d))) continue;
            const int n = (c / W + DY[d]) * W + (c % W + DX[d]);
            if (from[n]) continue;
            from[n] = uint8_t(d + 1);
            queue[tail++] = uint16_t(n);
        }
    }
    if (!from[goal]) return false;
    int c = goal;
    while (from[c] != 5) {
        const int d = from[c] - 1;
        const int prev = (c / W - DY[d]) * W + (c % W - DX[d]);
        if (prev == start) { first = Dir(d); return true; }
        c = prev;
    }
    return false;
}

bool Game::creatureCanEnter(const Creature &c, Dir d) const {
    const Dir back = Dir((d + 2) & 3);
    const int nx = c.x + DX[d], ny = c.y + DY[d];
    if (nx < 0 || ny < 0 || nx >= W || ny >= H) return false;
    const int cur = c.y * W + c.x, ni = ny * W + nx;
    if (thinBlocks(m_under[cur], d) || thinBlocks(m_under[ni], back)) return false;
    if (m_block[ni] || creatureAt(nx, ny)) return false;
    const uint8_t kind = c.tile & ~3;
    switch (m_under[ni]) {
    case 0x00: case 0x0C: case 0x1A: case 0x1B: case 0x1C: case 0x1D:
    case 0x0D: case 0x12: case 0x13: case 0x14: case 0x32:
    case 0x23: case 0x24: case 0x26: case 0x27: case 0x28:
    case 0x2A:   // Bomb: monster and bomb go off together
    case 0x29: case 0x2B: case 0x2F:
        return true;
    case 0x03: return kind == 0x50 || kind == 0x44;   // Gliders swim; fireballs may enter but are put out
    case 0x04: return kind == 0x44;   // Fireballs burn on
    default:
        return false;
    }
}

void Game::moveCreature(unsigned i, Dir d) {
    Creature &c = m_creatures[i];
    c.x = uint8_t(c.x + DX[d]);
    c.y = uint8_t(c.y + DY[d]);
    c.tile = uint8_t((c.tile & ~3) | d);
    if (c.x == m_cx && c.y == m_cy) { m_status = Status::DEAD; m_death = Death::MONSTER; }
    if (c.tile >= 0x44 && c.tile <= 0x47 && isWater(m_under[c.y * W + c.x])) { removeCreature(i); return; }   // Water puts a fireball out
    if (m_under[c.y * W + c.x] == 0x2A) { m_under[c.y * W + c.x] = 0x00; removeCreature(i); return; }
    press(c.x, c.y);
    int tx, ty;
    if (m_under[c.y * W + c.x] == 0x29 && teleportTarget(c.x, c.y, tx, ty)) {
        c.x = uint8_t(tx); c.y = uint8_t(ty);
        if (c.x == m_cx && c.y == m_cy) { m_status = Status::DEAD; m_death = Death::MONSTER; }
    }
}

void Game::stepMonsters() {
    m_slowTurn = !m_slowTurn;
    for (unsigned i = 0; i < m_nCreatures && m_status == Status::PLAYING; ++i) {
        const Creature c = m_creatures[i];
        const int cell = c.y * W + c.x;
        if (m_under[cell] == 0x31) continue;                                   // Waiting in a clone machine
        if (m_under[cell] == 0x2B && !trapOpen(c.x, c.y)) continue;            // Held by a trap
        const uint8_t kind = c.tile & ~3;
        const Dir d = Dir(c.tile & 3);
        const Dir left = Dir((d + 1) & 3), right = Dir((d + 3) & 3), back = Dir((d + 2) & 3);
        Dir order[4];
        unsigned n = 0;
        switch (kind) {
        case 0x40: order[0] = left; order[1] = d; order[2] = right; order[3] = back; n = 4; break;       // Bug
        case 0x60: order[0] = right; order[1] = d; order[2] = left; order[3] = back; n = 4; break;       // Paramecium
        case 0x50: order[0] = d; order[1] = left; order[2] = right; order[3] = back; n = 4; break;       // Glider
        case 0x44: order[0] = d; order[1] = right; order[2] = left; order[3] = back; n = 4; break;       // Fireball
        case 0x48: order[0] = d; order[1] = back; n = 2; break;                                          // Ball
        case 0x4C: order[0] = d; n = 1; break;                                                           // Tank
        case 0x54: {   // Teeth chase Chip, every other step
            if (m_slowTurn) continue;
            const int dx = m_cx - c.x, dy = m_cy - c.y;
            const Dir h = dx < 0 ? WEST : E, v = dy < 0 ? N : S;
            const bool vertFirst = (dy < 0 ? -dy : dy) > (dx < 0 ? -dx : dx);
            if (vertFirst) { order[0] = v; order[1] = h; } else { order[0] = h; order[1] = v; }
            if (!dx) { order[0] = v; n = 1; } else if (!dy) { order[0] = h; n = 1; } else n = 2;
            break;
        }
        case 0x58: {   // Walker: straight on, otherwise a random way
            order[0] = d; n = 1;
            if (!creatureCanEnter(c, d)) {
                const unsigned r = rnd();
                for (unsigned k = 0; k < 3; ++k) order[n++] = Dir((d + 1 + (r + k) % 3) & 3);
            }
            break;
        }
        case 0x5C: {   // Blob: random, every other step
            if (m_slowTurn) continue;
            const unsigned r = rnd();
            for (unsigned k = 0; k < 4; ++k) order[n++] = Dir((r + k) & 3);
            break;
        }
        default: continue;
        }
        for (unsigned k = 0; k < n; ++k) {
            if (creatureCanEnter(c, order[k])) {
                const unsigned before = m_nCreatures;
                moveCreature(i, order[k]);
                if (m_nCreatures < before) --i;   // Slot i now holds the last creature
                break;
            }
        }
    }
}

bool Game::inputLocked() const {
    return m_sliding && m_status == Status::PLAYING && isIce(m_under[m_cy * W + m_cx]);
}

void Game::removeCreature(unsigned i) {
    m_creatures[i] = m_creatures[--m_nCreatures];
}

// Decides after a step whether Chip keeps sliding: on ice in the same direction (turning at corners), on a
// force floor in its direction. Boots of the matching kind make the tile ordinary floor.
void Game::updateSlide(Dir moved) {
    const uint8_t t = m_under[m_cy * W + m_cx];
    m_sliding = false;
    if (isIce(t) && !m_boots[2]) {
        m_sliding = true;
        m_slideDir = moved;
        iceTurn(t, moved, m_slideDir);
    } else if (isForce(t) && !m_boots[3]) {
        m_sliding = true;
        switch (t) {
        case 0x0D: m_slideDir = S; break;
        case 0x12: m_slideDir = N; break;
        case 0x13: m_slideDir = E; break;
        case 0x14: m_slideDir = WEST; break;
        default: m_slideDir = Dir(rnd() & 3); break;
        }
    }
}

void Game::slideStep() {
    const Dir d = m_slideDir;
    const bool onIce = isIce(m_under[m_cy * W + m_cx]);
    if (!onIce && m_steer >= 0 && tryMove(Dir(m_steer))) return;
    if (!tryMove(d) && onIce && m_status == Status::PLAYING) m_slideDir = Dir((d + 2) & 3);   // Bounce off the wall
}

bool Game::tick() {
    if (m_status != Status::PLAYING) return false;
    bool moved = false;
    if (m_sliding && ++m_slidePhase >= SLIDE_PERIOD) {
        m_slidePhase = 0;
        slideStep();
        moved = true;
        if (m_status != Status::PLAYING) return moved;
    }
    if (++m_phase >= MONSTER_PERIOD) {
        m_phase = 0;
        if (m_nCreatures) { stepMonsters(); moved = true; }
        if (m_status != Status::PLAYING) return moved;
    }
    if (!timed()) return moved;
    if (m_ticksLeft) --m_ticksLeft;
    if (!m_ticksLeft) { m_status = Status::DEAD; m_death = Death::TIME; }
    return moved;
}

bool Game::move(Dir d) {
    if (inputLocked()) return false;
    const bool ok = tryMove(d);
    if (!ok && m_status == Status::PLAYING) m_events |= EV_BUMP;
    return ok;
}

bool Game::tryMove(Dir d) {
    m_face = d;
    if (m_status != Status::PLAYING) return false;
    Dir back = Dir((d + 2) & 3);
    int nx = m_cx + DX[d], ny = m_cy + DY[d];
    if (nx < 0 || ny < 0 || nx >= W || ny >= H) return false;
    int cur = m_cy * W + m_cx, ni = ny * W + nx;
    if (thinBlocks(m_under[cur], d) || thinBlocks(m_under[ni], back)) return false;
    if (m_under[cur] == 0x2B && !trapOpen(m_cx, m_cy)) return false;   // Held by a trap

    uint8_t t = m_under[ni];
    // Pushing a block first: it must be able to move on, or Chip stays put.
    if (m_block[ni]) {
        int bx = nx + DX[d], by = ny + DY[d];
        if (bx < 0 || by < 0 || bx >= W || by >= H) return false;
        int bi = by * W + bx;
        if (m_block[bi] || thinBlocks(m_under[ni], d) || thinBlocks(m_under[bi], back)) return false;
        uint8_t bt = m_under[bi];
        if (!blockCanEnter(bt)) return false;
        for (unsigned k = 0; k < m_nCreatures; ++k)   // A pushed block crushes a monster
            if (m_creatures[k].x == bx && m_creatures[k].y == by) { removeCreature(k); break; }
        if (isWater(bt)) m_under[bi] = 0x0B;           // The block sinks and leaves dirt (unverified against the original)
        else if (isFire(bt)) m_under[bi] = 0x00;       // The block puts the fire out (unverified against the original)
        else m_block[bi] = true;
        m_block[ni] = false;
        m_events |= EV_PUSH;
    }

    switch (t) {
    case 0x01: case 0x05: case 0x36: case 0x37: case 0x38: case 0x1F: case 0x25: case 0x31:
        return false;
    case 0x2C:   // Invisible wall that appears when touched
        m_under[ni] = 0x01;
        return false;
    case 0x16: case 0x17: case 0x18: case 0x19: {
        unsigned c = t - 0x16;
        if (!m_keys[c]) return false;
        if (c != 2) --m_keys[c];   // The green key is not used up
        m_under[ni] = 0x00;
        m_events |= EV_DOOR;
        break;
    }
    case 0x22:   // Socket
        if (m_chipsLeft) return false;
        m_under[ni] = 0x00;
        m_events |= EV_SOCKET;
        break;
    case 0x02:
        if (m_chipsLeft) --m_chipsLeft;
        m_under[ni] = 0x00;
        m_events |= EV_CHIP;
        break;
    case 0x0B:
        m_under[ni] = 0x00;
        break;
    case 0x1E:   // Fake blue wall disappears
        m_under[ni] = 0x00;
        break;
    case 0x64: case 0x65: case 0x66: case 0x67:
        if (m_keys[t - 0x64] < 255) ++m_keys[t - 0x64];
        m_under[ni] = 0x00;
        m_events |= EV_ITEM;
        break;
    case 0x68: case 0x69: case 0x6A: case 0x6B:
        m_boots[t - 0x68] = true;
        m_under[ni] = 0x00;
        m_events |= EV_ITEM;
        break;
    default:
        break;
    }

    if (m_under[cur] == 0x2E) m_under[cur] = 0x01;   // A pass-once tile turns into a wall behind Chip
    m_cx = nx; m_cy = ny;
    m_hint = (t == 0x2F);
    press(nx, ny);
    t = m_under[ni];
    if (creatureAt(nx, ny)) { m_status = Status::DEAD; m_death = Death::MONSTER; }
    else if (isWater(t) && !m_boots[0]) { m_status = Status::DEAD; m_death = Death::DROWNED; }
    else if (isFire(t) && !m_boots[1]) { m_status = Status::DEAD; m_death = Death::BURNED; }
    else if (t == 0x2A) { m_status = Status::DEAD; m_death = Death::BOMB; }
    else if (t == 0x15 || t == 0x3A || t == 0x3B) m_status = Status::WON;
    else if (t == 0x21) {   // Thief steals all boots
        for (auto &b : m_boots) b = false;
    } else if (t == 0x29) {   // Teleport: jump to the previous free teleport
        int tx, ty;
        if (teleportTarget(nx, ny, tx, ty)) { m_cx = tx; m_cy = ty; m_events |= EV_TELEPORT; }
    }
    if (m_status == Status::PLAYING) updateSlide(d);
    return true;
}

}  // namespace Cc
