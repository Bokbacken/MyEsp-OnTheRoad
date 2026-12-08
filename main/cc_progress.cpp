#include "cc_progress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Cc {

constexpr unsigned MAX_LEVELS = 1000;

const LevelBest *Progress::find(unsigned index) const
{
    for (const auto &b : best)
        if (b.index == index) return &b;
    return nullptr;
}

uint32_t levelScore(unsigned levelNumber, unsigned secondsLeft)
{
    return 500u * levelNumber + 10u * secondsLeft;
}

bool Progress::complete(unsigned index, unsigned levelNumber, unsigned secondsLeft, unsigned levelCount)
{
    if (index >= MAX_LEVELS) return false;
    bool changed = false;
    const unsigned next = index + 1 < levelCount ? index + 1 : index;
    if (next > reached) { reached = next; changed = true; }
    const uint32_t score = levelScore(levelNumber, secondsLeft);
    if (secondsLeft > 0xFFFF) secondsLeft = 0xFFFF;
    LevelBest *entry = nullptr;
    for (auto &b : best)
        if (b.index == index) entry = &b;
    if (!entry) {
        best.push_back(LevelBest());
        entry = &best.back();
        entry->index = uint16_t(index);
        changed = true;
    }
    if (secondsLeft > entry->secondsLeft) { entry->secondsLeft = uint16_t(secondsLeft); changed = true; }
    if (score > entry->score) { entry->score = score; changed = true; }
    return changed;
}

size_t serialize(const Progress &p, char *out, size_t cap)
{
    if (!cap) return 0;
    size_t n = size_t(snprintf(out, cap, "chips-progress 1\nreached %u\n", p.reached));
    for (const auto &b : p.best) {
        if (n >= cap) break;
        n += size_t(snprintf(out + n, cap - n, "L %u %u %lu\n", unsigned(b.index), unsigned(b.secondsLeft),
                             (unsigned long)b.score));
    }
    return n < cap ? n : cap - 1;
}

bool parse(const char *text, size_t n, Progress &out)
{
    out = Progress();
    if (n < 16 || strncmp(text, "chips-progress 1", 16) != 0) return false;
    size_t pos = 0;
    while (pos < n) {
        size_t end = pos;
        while (end < n && text[end] != '\n') ++end;
        char line[64];
        const size_t len = end - pos < sizeof(line) - 1 ? end - pos : sizeof(line) - 1;
        memcpy(line, text + pos, len);
        line[len] = 0;
        pos = end + 1;
        unsigned a = 0, b = 0;
        unsigned long c = 0;
        if (sscanf(line, "reached %u", &a) == 1) {
            if (a < MAX_LEVELS) out.reached = a;
        } else if (sscanf(line, "L %u %u %lu", &a, &b, &c) == 3) {
            if (a < MAX_LEVELS && b <= 0xFFFF && out.best.size() < MAX_LEVELS) {
                LevelBest lb;
                lb.index = uint16_t(a);
                lb.secondsLeft = uint16_t(b);
                lb.score = uint32_t(c);
                out.best.push_back(lb);
            }
        }
    }
    return true;
}

static bool progressPath(const char *datPath, char *out, size_t cap)
{
    return snprintf(out, cap, "%s.progress", datPath) < int(cap);
}

bool loadFile(const char *datPath, Progress &out)
{
    out = Progress();
    char path[200];
    if (!progressPath(datPath, path, sizeof(path))) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    std::vector<char> buf(8192);   // Heap, not stack: the UI task has only 12 KB
    const size_t n = fread(buf.data(), 1, buf.size(), f);
    fclose(f);
    return parse(buf.data(), n, out);
}

bool saveFile(const char *datPath, const Progress &p)
{
    char path[200];
    if (!progressPath(datPath, path, sizeof(path))) return false;
    std::vector<char> buf(8192);
    const size_t n = serialize(p, buf.data(), buf.size());
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    const bool ok = fwrite(buf.data(), 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

}  // namespace Cc
