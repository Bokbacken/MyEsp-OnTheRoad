// Host test: runs a Z-machine story through the Frotz-based port with scripted input.
// Usage: test_zcode <story.z8> [save_dir]; the story is not part of the repository.
#include <cstdio>
#include <cstring>
#include <string>
#include "otr_zcode.h"

struct Ctx {
    std::string out;
    std::string in;
    size_t pos = 0;
};

static void out(void *u, const char *t, size_t n) { static_cast<Ctx *>(u)->out.append(t, n); }
static int in(void *u)
{
    Ctx *c = static_cast<Ctx *>(u);
    return c->pos < c->in.size() ? (unsigned char)c->in[c->pos++] : -1;
}

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

int main(int argc, char **argv)
{
    if (argc < 2) { std::printf("usage: test_zcode story [savedir]\n"); return 2; }
    const char *dir = argc > 2 ? argv[2] : ".";
    for (int round = 0; round < 2; round++) {
        Ctx c;
        c.in = "look\ninventory\nquit\ny\n";
        zport_host_t h = {&c, out, in};
        int rc = zport_run(argv[1], dir, &h, 60, 24);
        std::printf("--- round %d rc=%d, %zu bytes\n%s\n", round, rc, c.out.size(), c.out.c_str());
        CHECK(rc == 0);
        CHECK(c.out.size() > 100);
        CHECK(c.out.find("Fatal") == std::string::npos);
    }
    std::printf("%s\n", g_fail ? "FAILED" : "OK");
    return g_fail ? 1 : 0;
}