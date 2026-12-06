#include "check.h"
#include "cc_sets.h"

#include <filesystem>
#include <fstream>
#include <string.h>

namespace fs = std::filesystem;
using namespace Cc;

static void touch(const fs::path &p, const char *text = "x")
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

int main()
{
    char n[40];
    CHECK(parsePackName("Name: Hard Levels\r\nby me", 24, n, sizeof(n)) && !strcmp(n, "Hard Levels"));
    CHECK(parsePackName("\n\n  Plain title  \n", 18, n, sizeof(n)) && !strcmp(n, "Plain title"));
    CHECK(parsePackName("name=Eq", 7, n, sizeof(n)) && !strcmp(n, "Eq"));
    CHECK(!parsePackName("  \n\n", 4, n, sizeof(n)));
    CHECK(parsePackName("0123456789012345678901234567890123456789ABC", 43, n, 8) && strlen(n) == 7);

    const fs::path root = fs::temp_directory_path() / "cc_sets_test";
    fs::remove_all(root);
    touch(root / "zeta.DAT");
    touch(root / "level.dat");
    touch(root / "readme.txt");
    touch(root / "tiles" / "02.png");
    touch(root / "Hard" / "pack.txt", "Name: Super hard\n");
    touch(root / "Hard" / "b.dat");
    touch(root / "Hard" / "a.dat");
    touch(root / "Hard" / "tiles" / "01.png");
    touch(root / "Preferred" / "level.dat");
    touch(root / "Preferred" / "aaa.dat");
    touch(root / "Empty" / "notes.txt");

    SetInfo s[MAX_SETS];
    const std::string r = root.generic_string();
    const unsigned c = scanSets(r.c_str(), s, MAX_SETS);
    CHECK(c == 4);
    if (c == 4) {
        CHECK(!strcmp(s[0].name, "level"));
        CHECK(!strcmp(s[1].name, "Preferred"));
        CHECK(!strcmp(s[2].name, "Super hard"));
        CHECK(!strcmp(s[3].name, "zeta"));
        CHECK(strstr(s[1].dat, "Preferred/level.dat") != nullptr);
        CHECK(strstr(s[2].dat, "Hard/a.dat") != nullptr);
        CHECK(strstr(s[2].tiles, "Hard/tiles") != nullptr);
        CHECK(strstr(s[1].tiles, "cc_sets_test/tiles") != nullptr);   // No own folder: shared artwork
        CHECK(strstr(s[0].tiles, "cc_sets_test/tiles") != nullptr);
    }
    CHECK(scanSets(r.c_str(), s, 2) == 2);
    CHECK(scanSets((r + "/missing").c_str(), s, MAX_SETS) == 0);
    fs::remove_all(root);
    CHECK_DONE();
}
