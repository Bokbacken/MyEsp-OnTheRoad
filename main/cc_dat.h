// cc_dat.h - reader for tile-based level files in the "DAT" format used by Chip's Challenge level
// sets (32x32, two layers, run-length coded). Pure C++, no ESP-IDF, host tested.
// Only the file layout is used here; the game rules live in cc_game.h.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace Cc {

constexpr int W = 32, H = 32, CELLS = W * H;
constexpr int MAX_LINKS = 64;       // Button to trap / cloning machine links per level
constexpr int MAX_MONSTERS = 128;   // The format allows at most 128 moving monsters
constexpr uint32_t DAT_MAGIC = 0x0002AAAC;      // MS ruleset file
constexpr uint32_t DAT_MAGIC_LYNX = 0x0102AAAC; // Same layout, intended for the Lynx rules

struct Link { uint8_t buttonX, buttonY, targetX, targetY; };

struct Level {
    uint16_t number = 0;
    uint16_t timeLimit = 0;     // Seconds, 0 = untimed
    uint16_t chipsNeeded = 0;
    char title[64] = "";
    char hint[128] = "";
    char password[10] = "";     // Decoded
    uint8_t top[CELLS] = {};    // Upper layer (objects and creatures, or terrain)
    uint8_t bottom[CELLS] = {};
    Link traps[MAX_LINKS] = {};
    Link clones[MAX_LINKS] = {};
    uint8_t trapCount = 0, cloneCount = 0;
    uint8_t monsters[MAX_MONSTERS][2] = {};   // x, y in movement order
    uint8_t monsterCount = 0;
};

// Index over a complete in-memory file. The buffer must outlive the Dat.
class Dat {
public:
    bool open(const uint8_t *data, size_t size);
    unsigned count() const { return unsigned(m_offsets.size()); }
    bool lynx() const { return m_lynx; }
    // Decodes level `index` (0-based). Returns false for a damaged level.
    bool level(unsigned index, Level &out) const;
    // Level number of an entry without decoding the maps (0 when out of range).
    unsigned number(unsigned index) const;
    // Index of the level whose password matches (ignoring case and surrounding spaces), or -1.
    int findPassword(const char *password) const;

private:
    const uint8_t *m_data = nullptr;
    size_t m_size = 0;
    bool m_lynx = false;
    std::vector<uint32_t> m_offsets;   // Start of each level record (the size word)
};

}  // namespace Cc
