#pragma once

namespace UiKeen {
// Starts Commander Keen episode 1..3 from the game folder `dir` (game library entry `bootId`, e.g. "lib:keen/keen1").
void show(int episode, const char *dir, const char *bootId);
}
