#include "check.h"
#include "cc_dat.h"

#include <string.h>
#include <vector>

using namespace Cc;

static void w16(std::vector<uint8_t> &v, unsigned x) { v.push_back(x & 255); v.push_back((x >> 8) & 255); }

// Builds a layer: all `fill`, with RLE for the run and a few literal cells.
static std::vector<uint8_t> layer(uint8_t fill, bool literalTail) {
    std::vector<uint8_t> v;
    unsigned run = literalTail ? CELLS - 3 : CELLS;
    while (run) { unsigned c = run > 255 ? 255 : run; v.push_back(0xFF); v.push_back(c); v.push_back(fill); run -= c; }
    if (literalTail) { v.push_back(0x02); v.push_back(0x6E); v.push_back(0x15); }
    return v;
}

static std::vector<uint8_t> makeFile(bool lynx) {
    std::vector<uint8_t> f;
    w16(f, 0xAAAC); w16(f, lynx ? 0x0102 : 0x0002); w16(f, 2);
    for (int n = 1; n <= 2; ++n) {
        std::vector<uint8_t> r;
        w16(r, n); w16(r, n == 1 ? 120 : 0); w16(r, 5); w16(r, 1);
        auto top = layer(0x01, true), bot = layer(0x00, false);
        w16(r, unsigned(top.size())); r.insert(r.end(), top.begin(), top.end());
        w16(r, unsigned(bot.size())); r.insert(r.end(), bot.begin(), bot.end());
        std::vector<uint8_t> o;
        const char *t = "Test";
        o.push_back(3); o.push_back(5); o.insert(o.end(), t, t + 5);
        o.push_back(6); o.push_back(5);
        for (char c : {'A', 'B', 'C', 'D'}) o.push_back(uint8_t(c ^ 0x99));
        o.push_back(0);
        o.push_back(7); o.push_back(3); o.push_back('H'); o.push_back('i'); o.push_back(0);
        o.push_back(4); o.push_back(10); for (int x : {3, 4, 5, 6, 0}) w16(o, x);
        o.push_back(5); o.push_back(8); for (int x : {1, 2, 7, 8}) w16(o, x);
        o.push_back(10); o.push_back(4); for (int x : {9, 10, 11, 12}) o.push_back(uint8_t(x));
        o.push_back(99); o.push_back(2); o.push_back(1); o.push_back(1);   // Unknown field is skipped
        w16(r, unsigned(o.size())); r.insert(r.end(), o.begin(), o.end());
        w16(f, unsigned(r.size())); f.insert(f.end(), r.begin(), r.end());
    }
    return f;
}

int main() {
    auto f = makeFile(false);
    Dat d;
    CHECK(d.open(f.data(), f.size()));
    CHECK(d.count() == 2 && !d.lynx());
    CHECK(d.number(1) == 2 && d.number(5) == 0);
    CHECK(d.findPassword("abcd") == 0 && d.findPassword("  ABCD ") == 0);
    CHECK(d.findPassword("ZZZZ") == -1 && d.findPassword("") == -1 && d.findPassword(nullptr) == -1);
    Level l;
    CHECK(d.level(0, l));
    CHECK(l.timeLimit == 120 && l.chipsNeeded == 5);
    CHECK(strcmp(l.title, "Test") == 0 && strcmp(l.hint, "Hi") == 0 && strcmp(l.password, "ABCD") == 0);
    CHECK(l.top[0] == 0x01 && l.top[CELLS - 4] == 0x01 && l.top[CELLS - 3] == 0x02 && l.top[CELLS - 1] == 0x15);
    CHECK(l.bottom[100] == 0x00);
    CHECK(l.trapCount == 1 && l.traps[0].buttonX == 3 && l.traps[0].targetY == 6);
    CHECK(l.cloneCount == 1 && l.clones[0].targetX == 7 && l.clones[0].targetY == 8);
    CHECK(l.monsterCount == 2 && l.monsters[1][0] == 11 && l.monsters[1][1] == 12);
    CHECK(d.level(1, l) && l.timeLimit == 0);
    CHECK(!d.level(2, l));

    auto g = makeFile(true);
    CHECK(d.open(g.data(), g.size()) && d.lynx());

    // Damaged input is rejected without crashing.
    auto bad = f;
    bad[0] = 0;
    CHECK(!d.open(bad.data(), bad.size()));
    CHECK(!d.open(f.data(), 4));
    auto cut = f;
    cut.resize(cut.size() - 10);
    CHECK(d.open(cut.data(), cut.size()) && d.count() == 1);
    auto rle = f;
    rle[6 + 2 + 8 + 2 + 2] = 0xFF;   // Corrupt the first run so the layer overflows
    Dat d2;
    if (d2.open(rle.data(), rle.size())) { Level x; (void)d2.level(0, x); }
    CHECK_DONE();
}
