#include "cc_sets.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace Cc {
namespace {

bool hasExt(const char *name, const char *ext)
{
    const size_t n = strlen(name), e = strlen(ext);
    if (n <= e) return false;
    for (size_t i = 0; i < e; ++i)
        if (tolower((unsigned char)name[n - e + i]) != tolower((unsigned char)ext[i])) return false;
    return true;
}

bool eqNoCase(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return *a == *b;
}

void setName(char *out, size_t cap, const char *s, size_t n)
{
    if (n >= cap) n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
}

bool join(char *out, size_t cap, const char *a, const char *b)
{
    const int n = snprintf(out, cap, "%s/%s", a, b);
    return n > 0 && size_t(n) < cap;
}

// Finds the level file in a set folder: level.dat when present, otherwise the first *.dat by name.
bool findDat(const char *dir, char *out, size_t cap)
{
    DIR *d = opendir(dir);
    if (!d) return false;
    char best[96] = "";
    while (const dirent *e = readdir(d)) {
        if (!hasExt(e->d_name, ".dat") || strlen(e->d_name) >= sizeof(best)) continue;
        if (eqNoCase(e->d_name, "level.dat")) { strcpy(best, e->d_name); break; }
        if (!best[0] || strcasecmp(e->d_name, best) < 0) strcpy(best, e->d_name);
    }
    closedir(d);
    return best[0] && join(out, cap, dir, best);
}

void readPackName(const char *dir, char *out, size_t cap)
{
    char path[160];
    if (!join(path, sizeof(path), dir, "pack.txt")) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char buf[160];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    char name[40];
    if (parsePackName(buf, n, name, sizeof(name))) setName(out, cap, name, strlen(name));
}

bool addSet(SetInfo *out, unsigned &count, unsigned max, const char *name, const char *dat, const char *tiles)
{
    if (count >= max) return false;
    SetInfo &s = out[count];
    setName(s.name, sizeof(s.name), name, strlen(name));
    setName(s.dat, sizeof(s.dat), dat, strlen(dat));
    setName(s.tiles, sizeof(s.tiles), tiles, strlen(tiles));
    ++count;
    return true;
}

}  // namespace

bool parsePackName(const char *text, size_t n, char *out, size_t cap)
{
    if (!cap) return false;
    size_t i = 0;
    if (n >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) i = 3;
    while (i < n) {
        size_t e = i;
        while (e < n && text[e] != '\n' && text[e] != '\r') ++e;
        size_t b = i;
        while (b < e && isspace((unsigned char)text[b])) ++b;
        if (e - b > 5 && strncasecmp(text + b, "name:", 5) == 0) b += 5;
        else if (e - b > 5 && strncasecmp(text + b, "name=", 5) == 0) b += 5;
        while (b < e && isspace((unsigned char)text[b])) ++b;
        size_t t = e;
        while (t > b && isspace((unsigned char)text[t - 1])) --t;
        if (t > b) {
            setName(out, cap, text + b, t - b);
            return true;
        }
        i = e + 1;
    }
    out[0] = 0;
    return false;
}

unsigned scanSets(const char *root, SetInfo *out, unsigned max)
{
    unsigned count = 0;
    DIR *d = opendir(root);
    if (!d) return 0;
    char sharedTiles[160];
    if (!join(sharedTiles, sizeof(sharedTiles), root, "tiles")) sharedTiles[0] = 0;
    while (const dirent *e = readdir(d)) {
        if (e->d_name[0] == '.' || strlen(e->d_name) > 100) continue;
        char path[160];
        if (!join(path, sizeof(path), root, e->d_name)) continue;
        if (hasExt(e->d_name, ".dat")) {
            char name[40];
            setName(name, sizeof(name), e->d_name, strlen(e->d_name) - 4);
            if (!addSet(out, count, max, name, path, sharedTiles)) break;
            continue;
        }
        if (eqNoCase(e->d_name, "tiles")) continue;
        char dat[160];
        if (!findDat(path, dat, sizeof(dat))) continue;
        char name[40];
        setName(name, sizeof(name), e->d_name, strlen(e->d_name));
        readPackName(path, name, sizeof(name));
        char tiles[160];
        if (!join(tiles, sizeof(tiles), path, "tiles")) continue;
        DIR *probe = opendir(tiles);
        if (probe) closedir(probe);
        else strcpy(tiles, sharedTiles);
        if (!addSet(out, count, max, name, dat, tiles)) break;
    }
    closedir(d);
    for (unsigned i = 1; i < count; ++i) {   // Insertion sort, case-insensitive
        SetInfo cur = out[i];
        unsigned j = i;
        while (j > 0 && strcasecmp(out[j - 1].name, cur.name) > 0) { out[j] = out[j - 1]; --j; }
        out[j] = cur;
    }
    return count;
}

}  // namespace Cc
