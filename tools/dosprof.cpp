// Host profiler for finding wait loops: runs a DOS program headless in Tim, samples CS:IP and prints the
// hottest code windows with their bytes, so `.opt` patterns can be written for them.
// g++ -std=c++17 -O2 -Icomponents/otr_dos/include tools/dosprof.cpp components/otr_dos/otr_dos.cpp components/otr_dos/otr_x86.cpp -o dosprof
// Usage: dosprof <root-dir> <program.exe> [million-instructions=40] [ips=2700000] [args]
// Enter/space/Esc are pressed in turn every 3 million instructions to get past menus.
#include "otr_dos.h"
#include "otr_opt.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 3) { printf("usage: dosprof <root-dir> <program.exe> [million-instructions=40] [ips] [args] [file.opt]\n"); return 2; }
    int mi = argc > 3 ? atoi(argv[3]) : 40;
    static uint8_t mem[otr_dos::Dos::kTotalSize];
    otr_dos::Dos dos;
    if (argc > 4) dos.ips = (uint32_t)atoi(argv[4]);
    dos.init(mem, argv[1]);
    // Any argument ending in .opt is the optimisation file; the rest is the command tail.
    const char* optPath = nullptr; const char* tail = "";
    for (int i = 5; i < argc; i++) { std::string a = argv[i]; if (a.size() > 4 && a.substr(a.size() - 4) == ".opt") optPath = argv[i]; else tail = argv[i]; }
    if (optPath) {
        FILE* f = fopen(optPath, "rb"); std::string s; char b[512]; size_t n;
        while (f && (n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        if (f) fclose(f);
        otr_dos::OptFile of;
        if (parseOpt(s.data(), s.size(), of)) { for (auto& w : of.loops) dos.waitLoops.push_back(w); for (auto& w : of.tickLoops) dos.tickLoops.push_back(w); for (auto& w : of.counterLoops) dos.counterLoops.push_back(w); printf("opt: %d counter, %d ignored\n", (int)of.counterLoops.size(), of.ignored); }
        else printf("opt: %s\n", of.error.c_str());
    }
    if (!dos.load(argv[2], tail)) { printf("load failed\n"); return 1; }
    std::map<uint32_t, uint32_t> hist;   // physical address / 8
    std::map<uint32_t, std::pair<uint16_t, uint16_t>> where;
    uint64_t total = 0;
    static const uint8_t keys[][2] = {{0x1C, 0x0D}, {0x39, 0x20}, {0x01, 0x1B}, {0x1C, 0x0D}};
    int nk = 0;
    bool alive = true;
    for (int chunk = 0; alive && dos.instrCount < (uint64_t)mi * 1000000ull; chunk++) {
        alive = dos.run(400);
        uint16_t cs = dos.cpu.s[otr_x86::CS], ip = dos.cpu.ip;
        uint32_t key = (((uint32_t)cs << 4) + ip) >> 6;
        hist[key]++; where[key] = {cs, ip};
        total++;
        if (chunk % 7500 == 7499) {
            const uint8_t* k = keys[nk++ % 4];
            dos.key(k[0], k[1], true); dos.run(20000); dos.key(k[0], k[1], false);
        }
    }
    printf("# %s: %llu instr, %llu samples, %s\n", argv[2], (unsigned long long)dos.instrCount, (unsigned long long)total,
           alive ? "still running" : "ended");
    printf("skipped %u spins, %.1f%% of instructions\n", dos.spinSkips, 100.0 * dos.spinInstr / (double)dos.instrCount);
    std::vector<std::pair<uint32_t, uint32_t>> v(hist.begin(), hist.end());
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
    for (size_t i = 0; i < v.size() && i < 3; i++) {
        auto w = where[v[i].first];
        printf("%5.1f%%  %04X:%04X  ", 100.0 * v[i].second / total, w.first, w.second);
        for (int b = -32; b < 64; b++) printf("%02X ", dos.cpu.rd8(w.first, (uint16_t)(w.second + b)));
        printf("\n");
    }
    return 0;
}
