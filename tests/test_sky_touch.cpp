#include <assert.h>
#include <stdio.h>
#include "sky_touch.h"

int main()
{
    using namespace SkyTouch;
    assert(viewH(480) == 300);

    int x, y;
    toGame(0, 0, 480, 300, x, y);
    assert(x == 0 && y == 0);
    toGame(479, 299, 480, 300, x, y);
    assert(x == 319 && y == 199);
    toGame(240, 150, 480, 300, x, y);
    assert(x == 160 && y == 100);
    toGame(-5, 900, 480, 300, x, y);
    assert(x == 0 && y == 199);

    Gesture g;
    g.press(1000);
    assert(g.hold(1499) == Gesture::None);
    assert(g.release() == Gesture::Left);
    assert(g.release() == Gesture::None);

    g.press(2000);
    assert(g.hold(2500) == Gesture::Right);
    assert(g.hold(2600) == Gesture::None);
    assert(g.release() == Gesture::None);

    puts("ok");
    return 0;
}
