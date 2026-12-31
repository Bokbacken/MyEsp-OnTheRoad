#include "otr_opt.h"
#include <cstdio>
#include <cstring>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    using namespace otr_dos;
    OptFile o;
    const char *good = "{\"format\":1,\"patterns\":[{\"type\":\"wait-flag-loop\",\"match\":\"49 75 ???? FF\",\"flagAt\":2,\"ipAt\":[0,1]},{\"type\":\"future\"}]}";
    CHECK(parseOpt(good, strlen(good), o) && o.error.empty() && o.loops.size() == 1 && o.ignored == 1);
    CHECK(o.loops[0].bytes.size() == 5 && o.loops[0].mask[2] == 0 && o.loops[0].mask[0] == 1 && o.loops[0].value == 0xFF && o.loops[0].perRound == 4);
    const char *newer = "{\"format\":2,\"patterns\":[]}";
    CHECK(!parseOpt(newer, strlen(newer), o) && !o.error.empty() && o.loops.empty());
    const char *bad = "{\"format\":1,\"patterns\":[{\"type\":\"wait-flag-loop\",\"match\":\"4\",\"flagAt\":0,\"ipAt\":[0]}]}";
    CHECK(parseOpt(bad, strlen(bad), o) && o.loops.empty() && o.ignored == 1);
    const char *oob = "{\"format\":1,\"patterns\":[{\"type\":\"wait-flag-loop\",\"match\":\"4975\",\"flagAt\":1,\"ipAt\":[0]}]}";
    CHECK(parseOpt(oob, strlen(oob), o) && o.loops.empty());
    CHECK(!parseOpt("{\"format\":", 10, o) && !parseOpt("[]", 2, o));
    const char *tick = "{\"format\":1,\"patterns\":[{\"type\":\"tick-wait-loop\",\"match\":\"2B 06 ???? 3A 06 ????\",\"lastAt\":2,\"limitAt\":6,\"ipAt\":[0,4]}]}";
    CHECK(parseOpt(tick, strlen(tick), o) && o.tickLoops.size() == 1 && o.tickLoops[0].lastAt == 2 && o.tickLoops[0].limitAt == 6 && o.ignored == 0);
    const char *tickBad = "{\"format\":1,\"patterns\":[{\"type\":\"tick-wait-loop\",\"match\":\"2B 06\",\"lastAt\":2,\"limitAt\":0,\"ipAt\":[0]}]}";
    CHECK(parseOpt(tickBad, strlen(tickBad), o) && o.tickLoops.empty() && o.ignored == 1);
    const WaitFlagLoop l = lemmingsWaitLoop();
    CHECK(l.bytes.size() == 15 && l.mask.size() == 15);
    printf(fails ? "%d failed\n" : "opt tests passed\n", fails);
    return fails != 0;
}
