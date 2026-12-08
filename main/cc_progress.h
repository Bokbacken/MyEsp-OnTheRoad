// cc_progress.h - per level set progress for Chip's Challenge: highest reached level, best time and score per
// level. Stored as a small text file next to the level file (<file>.dat.progress). Pure C++, host tested.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace Cc {

struct LevelBest {
    uint16_t index = 0;       // 0-based level index in the file
    uint16_t secondsLeft = 0; // Best (highest) time left when the level was completed
    uint32_t score = 0;       // Best score
};

struct Progress {
    unsigned reached = 0;                 // Highest unlocked level index (0 = only the first level)
    std::vector<LevelBest> best;

    const LevelBest *find(unsigned index) const;
    // Records a completed level: unlocks the next one and keeps the best time and score.
    // Returns true when anything changed (so the caller knows to save).
    bool complete(unsigned index, unsigned levelNumber, unsigned secondsLeft, unsigned levelCount);
};

// Score of a completed level: 500 per level number plus 10 per second left.
uint32_t levelScore(unsigned levelNumber, unsigned secondsLeft);

// Text form; parse ignores unknown or damaged lines and returns false only for an unusable input.
size_t serialize(const Progress &p, char *out, size_t cap);
bool parse(const char *text, size_t n, Progress &out);

// File helpers (path of the progress file is "<datPath>.progress").
bool loadFile(const char *datPath, Progress &out);
bool saveFile(const char *datPath, const Progress &p);

}  // namespace Cc
