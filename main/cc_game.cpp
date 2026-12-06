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
    bool foundChip = false;
    for (int i = 0; i < CELLS; ++i) {
        uint8_t top = lv.top[i], bot = lv.bottom[i];
        bool movable = isMonster(top) || isChipTile(top) || top == 0x0A;
        m_block[i] = false;
        m_under[i] = movable ? bot : (top ? top : bot);
        if (top == 0x0A) m_block[i] = true;
        else if (isMonster(top) && m_nCreatures < MAX_MONSTERS) m_creatures[m_nCreatures++] = {uint8_t(i % W), uint8_t(i / W), top};
        else if (top >= 0x6C && top <= 0x6F && !foundChip) {
            foundChip = true;
            m_cx = i % W; m_cy = i / W; m_face = Dir(top - 0x6C);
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
    if (m_block[ni] || creatureAt(nx, ny)) return false;
    const uint8_t t = m_under[ni];
    switch (t) {
    case 0x01: case 0x05: case 0x36: case 0x37: case 0x38: case 0x1F: case 0x25: case 0x2C:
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

void Game::tick() {
    if (m_status != Status::PLAYING || !timed()) return;
    if (m_ticksLeft) --m_ticksLeft;
    if (!m_ticksLeft) { m_status = Status::DEAD; m_death = Death::TIME; }
}

bool Game::move(Dir d) {
    m_face = d;
    if (m_status != Status::PLAYING) return false;
    Dir back = Dir((d + 2) & 3);
    int nx = m_cx + DX[d], ny = m_cy + DY[d];
    if (nx < 0 || ny < 0 || nx >= W || ny >= H) return false;
    int cur = m_cy * W + m_cx, ni = ny * W + nx;
    if (thinBlocks(m_under[cur], d) || thinBlocks(m_under[ni], back)) return false;

    uint8_t t = m_under[ni];
    // Pushing a block first: it must be able to move on, or Chip stays put.
    if (m_block[ni]) {
        int bx = nx + DX[d], by = ny + DY[d];
        if (bx < 0 || by < 0 || bx >= W || by >= H) return false;
        int bi = by * W + bx;
        if (m_block[bi] || creatureAt(bx, by) || thinBlocks(m_under[ni], d) || thinBlocks(m_under[bi], back)) return false;
        uint8_t bt = m_under[bi];
        if (!blockCanEnter(bt)) return false;
        if (isWater(bt)) m_under[bi] = 0x0B;           // The block sinks and leaves dirt (unverified against the original)
        else if (isFire(bt)) m_under[bi] = 0x00;       // The block puts the fire out (unverified against the original)
        else m_block[bi] = true;
        m_block[ni] = false;
    }

    switch (t) {
    case 0x01: case 0x05: case 0x36: case 0x37: case 0x38: case 0x1F: case 0x25:
        return false;
    case 0x2C:   // Invisible wall that appears when touched
        m_under[ni] = 0x01;
        return false;
    case 0x16: case 0x17: case 0x18: case 0x19: {
        unsigned c = t - 0x16;
        if (!m_keys[c]) return false;
        if (c != 2) --m_keys[c];   // The green key is not used up
        m_under[ni] = 0x00;
        break;
    }
    case 0x22:   // Socket
        if (m_chipsLeft) return false;
        m_under[ni] = 0x00;
        break;
    case 0x02:
        if (m_chipsLeft) --m_chipsLeft;
        m_under[ni] = 0x00;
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
        break;
    case 0x68: case 0x69: case 0x6A: case 0x6B:
        m_boots[t - 0x68] = true;
        m_under[ni] = 0x00;
        break;
    default:
        break;
    }

    m_cx = nx; m_cy = ny;
    m_hint = (t == 0x2F);
    t = m_under[ni];
    if (creatureAt(nx, ny)) { m_status = Status::DEAD; m_death = Death::MONSTER; }
    else if (isWater(t) && !m_boots[0]) { m_status = Status::DEAD; m_death = Death::DROWNED; }
    else if (isFire(t) && !m_boots[1]) { m_status = Status::DEAD; m_death = Death::BURNED; }
    else if (t == 0x2A) { m_status = Status::DEAD; m_death = Death::BOMB; }
    else if (t == 0x15 || t == 0x3A || t == 0x3B) m_status = Status::WON;
    return true;
}

}  // namespace Cc
