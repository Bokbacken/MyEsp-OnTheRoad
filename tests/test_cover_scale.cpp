// Host test of the cover downscaler: g++ -std=c++17 -Wall -Wextra -Werror -Imain tests/test_cover_scale.cpp -o test_cover_scale
#include <stdio.h>
#include <vector>

#include "cover_scale.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main()
{
    // 8x4 opaque red image into a 4x4 box: scaled to 4x2, centred vertically, border transparent.
    std::vector<uint8_t> src(8 * 4 * 4);
    for (size_t i = 0; i < src.size(); i += 4) { src[i] = 0; src[i + 1] = 0; src[i + 2] = 255; src[i + 3] = 255; }
    uint8_t dst[4 * 4 * 4];
    CoverScale::fitBox(src.data(), 8, 4, 32, dst, 4);
    CHECK(dst[3] == 0);                      // row 0 is border
    CHECK(dst[(1 * 4 + 0) * 4 + 2] == 255);  // row 1 is picture
    CHECK(dst[(1 * 4 + 0) * 4 + 3] == 255);
    CHECK(dst[(3 * 4 + 3) * 4 + 3] == 0);    // row 3 is border

    // A small image is not enlarged: 2x2 in an 8 box sits in the middle.
    CoverScale::fitBox(src.data(), 2, 2, 32, dst, 4);
    CHECK(dst[(1 * 4 + 1) * 4 + 3] == 255);
    CHECK(dst[3] == 0);

    // Half-transparent pixels average without darkening the colour.
    uint8_t px[2 * 4] = {0, 0, 200, 255, 0, 0, 200, 0};
    uint8_t one[1 * 1 * 4];
    CoverScale::fitBox(px, 2, 1, 8, one, 1);
    CHECK(one[2] == 200 && one[3] == 127);

    printf(fails ? "%d failures\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
