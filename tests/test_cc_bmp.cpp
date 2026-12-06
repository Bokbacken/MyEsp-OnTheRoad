#include "check.h"
#include "cc_bmp.h"

#include <string.h>
#include <vector>

using namespace Cc;

static void put32(std::vector<uint8_t> &v, size_t at, uint32_t x) { for (int i = 0; i < 4; ++i) v[at + i] = uint8_t(x >> (8 * i)); }

// 24-bit bottom-up sheet of 2x1 tiles of 2x2 pixels: tile 0 red, tile 1 magenta (transparent).
static std::vector<uint8_t> sheet24(bool topDown) {
    const int w = 4, h = 2, stride = 12;
    std::vector<uint8_t> v(54 + stride * h, 0);
    v[0] = 'B'; v[1] = 'M';
    put32(v, 10, 54); put32(v, 14, 40); put32(v, 18, w); put32(v, 22, uint32_t(topDown ? -h : h));
    v[26] = 1; v[28] = 24;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = &v[54 + stride * y + x * 3];
            if (x < 2) { p[0] = 0; p[1] = 0; p[2] = 255; }   // Red (BGR)
            else { p[0] = 255; p[1] = 0; p[2] = 255; }
        }
    return v;
}

int main() {
    for (int td = 0; td < 2; ++td) {
        auto v = sheet24(td);
        Bmp b;
        CHECK(b.open(v.data(), v.size()) && b.w == 4 && b.h == 2 && b.topDown == bool(td));
        uint8_t out[32 * 32 * 4];
        CHECK(b.tile(0, 2, 2, out) && out[2] == 255 && out[3] == 255 && out[(31 * 32 + 31) * 4 + 3] == 255);
        CHECK(b.tile(1, 2, 2, out) && out[3] == 0);
        CHECK(!b.tile(2, 2, 2, out));
    }
    auto v = sheet24(false);
    Bmp b;
    CHECK(!b.open(v.data(), v.size() - 1));   // Truncated
    v[28] = 16;
    CHECK(!b.open(v.data(), v.size()));        // Unsupported depth
    CHECK(!b.open(nullptr, 0));
    CHECK_DONE();
}
