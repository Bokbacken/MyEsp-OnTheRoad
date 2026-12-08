#include "check.h"
#include "cc_progress.h"

#include <filesystem>
#include <string.h>

using namespace Cc;

int main()
{
    Progress p;
    CHECK(p.complete(0, 1, 120, 5) && p.reached == 1);
    CHECK(p.find(0) && p.find(0)->secondsLeft == 120 && p.find(0)->score == levelScore(1, 120));
    CHECK(!p.complete(0, 1, 50, 5));                         // Worse result changes nothing
    CHECK(p.complete(0, 1, 200, 5) && p.find(0)->secondsLeft == 200);
    CHECK(p.complete(3, 4, 0, 5) && p.reached == 4);
    p.complete(4, 5, 0, 5);                                  // Last level never unlocks past the end
    CHECK(p.reached == 4);
    CHECK(levelScore(10, 30) == 5300);

    char buf[512];
    const size_t n = serialize(p, buf, sizeof(buf));
    Progress q;
    CHECK(parse(buf, n, q) && q.reached == p.reached && q.best.size() == p.best.size());
    CHECK(q.find(3) && q.find(3)->score == levelScore(4, 0));

    CHECK(!parse("nonsense", 8, q));
    const char *bad = "chips-progress 1\nreached 2\nL x y\nL 5 7 900\nL 2000 1 1\n";
    CHECK(parse(bad, strlen(bad), q) && q.reached == 2 && q.best.size() == 1 && q.find(5)->score == 900);

    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "cc_progress_test";
    std::filesystem::create_directories(dir);
    const std::string dat = (dir / "level.dat").string();
    Progress r;
    CHECK(!loadFile(dat.c_str(), r) && r.reached == 0);
    CHECK(saveFile(dat.c_str(), p) && loadFile(dat.c_str(), r) && r.reached == 4 && r.best.size() == 3);
    std::filesystem::remove_all(dir);
    CHECK_DONE();
}
