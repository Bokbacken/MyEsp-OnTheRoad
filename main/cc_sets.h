// cc_sets.h - finds the Chip's Challenge level sets on the SD card. Pure C++ (dirent/stdio), host tested.
// Layout under the root (normally /sdcard/otr/games/chips):
//   <set>/pack.txt      optional; the first non-empty line (or "name: ...") is the display name
//   <set>/<any>.dat     the level file (level.dat is preferred when there are several)
//   <set>/tiles/XX.png  optional 32x32 artwork overriding tile XX (two hex digits)
//   <name>.dat          a loose level file; its name (without .dat) is the display name
//   tiles/XX.png        optional artwork shared by all sets without their own tiles folder
#pragma once
#include <stddef.h>

namespace Cc {

struct SetInfo {
    char name[40];
    char dat[160];     // Full path of the level file
    char tiles[160];   // Full path of the artwork folder (may not exist)
};

constexpr unsigned MAX_SETS = 24;

// Extracts the display name from pack.txt contents. False when there is no usable name.
bool parsePackName(const char *text, size_t n, char *out, size_t cap);

// Lists the sets under `root`, sorted by name (case-insensitive). Returns the number found.
unsigned scanSets(const char *root, SetInfo *out, unsigned max);

}  // namespace Cc
