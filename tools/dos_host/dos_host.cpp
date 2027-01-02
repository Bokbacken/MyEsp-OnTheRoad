#include <map>
#include <algorithm>
// Host runner for the DOS emulator (components/otr_dos): runs a game on the PC with scripted input and saves screenshots as PPM.
// Build: see tools/dos_host/README.md. Usage:
//   dos_host <gameDir> <exe> "<args>" <outDir> [--ega64] [--log] [--ips N] <t:step>...
// Steps (emulated seconds): <t>:enter  <t>:f1  <t>:key=<scancode>  <t>:click=<x>,<y>  <t>:release  <t>:shot=<name>  <t>:dump  <t>:end
#include "otr_dos.h"

#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>

struct Step { double t; std::string what; };

static void logLine(void*, const char* line) { printf("LOG %s\n", line); }

static void saveShot(otr_dos::Dos& d, const std::string& path) {
    const int w = 640;
    std::vector<uint8_t> idx;
    int h = d.height();
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    if (d.planar()) {
        idx.assign((size_t)w * h, 0);
        d.renderPlanar(idx.data(), w);
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (size_t i = 0; i < idx.size(); i++) {
            const uint8_t* c = d.pal[idx[i] & 0xFF];
            const uint8_t rgb[3] = {(uint8_t)(c[0] * 255 / 63), (uint8_t)(c[1] * 255 / 63), (uint8_t)(c[2] * 255 / 63)};
            fwrite(rgb, 1, 3, f);
        }
    } else if (d.textMode()) {
        idx.assign((size_t)w * 400, 0);
        d.renderText(idx.data(), w);
        fprintf(f, "P6\n%d %d\n255\n", w, 400);
        static const uint8_t ega[16][3] = {{0,0,0},{0,0,170},{0,170,0},{0,170,170},{170,0,0},{170,0,170},{170,85,0},{170,170,170},{85,85,85},{85,85,255},{85,255,85},{85,255,255},{255,85,85},{255,85,255},{255,255,85},{255,255,255}};
        for (size_t i = 0; i < idx.size(); i++) fwrite(ega[idx[i] & 15], 1, 3, f);
    }
    fclose(f);
    printf("SHOT %s mode=%02X %dx%d\n", path.c_str(), d.videoMode, w, h);
}

std::map<unsigned,unsigned> heat;
bool dos_idle = false;
std::string optFile;
int logLvl = 2;
int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: dos_host <gameDir> <exe> \"<args>\" <outDir> [--ega64] [--noblaster] [--log] [--ips N] <t:step>...\n"); return 2; }
    const std::string dir = argv[1], exe = argv[2], args = argv[3], out = argv[4];
    bool noBlaster = false, ega64 = false, log = false, trace = false;
    uint32_t ips = 4000000;
    std::vector<Step> steps;
    for (int i = 5; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--ega64") ega64 = true;
        else if (a == "--noblaster") noBlaster = true;
        else if (a == "--idle") dos_idle = true;
        else if (a == "--opt" && i + 1 < argc) optFile = argv[++i];
        else if (a == "--log") log = true;
        else if (a == "--log3") { log = true; logLvl = 3; }
        else if (a == "--trace") trace = true;
        else if (a == "--ips" && i + 1 < argc) ips = (uint32_t)strtoul(argv[++i], nullptr, 10);
        else {
            const size_t c = a.find(':');
            if (c == std::string::npos) continue;
            steps.push_back({atof(a.substr(0, c).c_str()), a.substr(c + 1)});
        }
    }
    uint8_t* mem = (uint8_t*)calloc(otr_dos::Dos::kTotalSize, 1);
    otr_dos::Dos* dos = new otr_dos::Dos();
    if (log) { dos->logCb = logLine; dos->logLevel = logLvl; }
    dos->egaFull64 = ega64;
    dos->blasterEnv = !noBlaster;
    if (dos_idle) dos->waitLoops.push_back(otr_dos::lemmingsWaitLoop());
    if (!optFile.empty()) { FILE* f = fopen(optFile.c_str(), "rb"); std::string s; if (f) { char b[512]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); } otr_dos::OptFile of; if (otr_dos::parseOpt(s.data(), s.size(), of)) { for (auto& w : of.loops) dos->waitLoops.push_back(w); for (auto& w : of.tickLoops) dos->tickLoops.push_back(w); for (auto& w : of.counterLoops) dos->counterLoops.push_back(w); printf("opt: %d loops, %d ignored\n", (int)of.loops.size(), of.ignored); } else printf("opt: %s\n", of.error.c_str()); }
    dos->init(mem, dir.c_str());
    dos->ips = ips;
    if (!dos->load(exe.c_str(), args.c_str())) { fprintf(stderr, "cannot load %s\n", exe.c_str()); return 1; }
    double endT = 0;
    for (auto& s : steps) if (s.t > endT) endT = s.t;
    size_t next = 0;
    uint32_t ring[256] = {0}; unsigned rp = 0; bool tripped = false;
    int mx = 160, my = 100;
    while (!dos->finished && !dos->cpu.fault) {
        const double now = (double)dos->instrCount / dos->ips;
        while (next < steps.size() && steps[next].t <= now) {
            const std::string& w = steps[next++].what;
            if (w == "enter") { dos->key(0x1C, 13, true); dos->key(0x1C, 13, false); }
            else if (w == "f1") { dos->key(0x3B, 0, true); dos->key(0x3B, 0, false); }
            else if (w.rfind("key=", 0) == 0) { const uint8_t sc = (uint8_t)strtoul(w.c_str() + 4, nullptr, 0); dos->key(sc, 0, true); dos->key(sc, 0, false); }
            else if (w.rfind("type=", 0) == 0) {
                static const char* rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
                static const uint8_t base[] = {0x02, 0x10, 0x1E, 0x2C};
                for (char ch : w.substr(5)) {
                    uint8_t sc = ch == ' ' ? 0x39 : 0;
                    for (int r = 0; r < 4 && !sc; r++) for (int q = 0; rows[r][q]; q++) if (rows[r][q] == ch) sc = (uint8_t)(base[r] + q);
                    if (sc) { dos->key(sc, (uint8_t)ch, true); dos->key(sc, (uint8_t)ch, false); }
                }
            }
            else if (w.rfind("click=", 0) == 0) { sscanf(w.c_str() + 6, "%d,%d", &mx, &my); dos->mouse(mx, my, 1); }
            else if (w.rfind("release", 0) == 0) dos->mouse(mx, my, 0);
            else if (w.rfind("shot=", 0) == 0) saveShot(*dos, out + "\\" + w.substr(5) + ".ppm");
            else if (w == "dump") dos->dumpPanel();
            else if (w.rfind("mem=", 0) == 0) { unsigned sg = 0, of = 0; sscanf(w.c_str() + 4, "%x:%x", &sg, &of); printf("mem %04X:%04X:", sg, of); for (int q = 0; q < 48; q++) printf(" %02X", dos->cpu.mem[(sg << 4) + of + q]); printf("\n"); }
            else if (w == "end") goto done;
        }
        if (now > endT + 1) break;
        if (trace) {
            // Single-step with a ring of recent CS:IP; report the instructions before control reaches the zero page.
            for (int k = 0; k < 2000 && !dos->cpu.fault; k++) {
                ring[rp++ & 255] = ((uint32_t)dos->cpu.s[otr_x86::CS] << 16) | dos->cpu.ip;
                dos->run(1);
                if (dos->cpu.s[otr_x86::CS] == 0 && dos->cpu.ip < 0x400 && !tripped) {
                    tripped = true;
                    printf("JUMP TO ZERO PAGE, last CS:IP:\n");
                    for (int j = 40; j >= 1; j--) { const uint32_t v = ring[(rp - j) & 255]; printf("  %04X:%04X\n", v >> 16, v & 0xFFFF); }
                    for (int j = 6; j >= 3; j--) { const uint32_t v = ring[(rp - j) & 255]; const uint32_t la = ((v >> 16) << 4) + (v & 0xFFFF); printf("bytes %04X:%04X:", v >> 16, v & 0xFFFF); for (int q = 0; q < 8; q++) printf(" %02X", dos->cpu.mem[la + q]); printf("\n"); }
                    printf("regs AX=%04X BX=%04X CX=%04X DX=%04X SI=%04X DI=%04X DS=%04X ES=%04X SS=%04X SP=%04X\n", dos->cpu.r[0], dos->cpu.r[3], dos->cpu.r[1], dos->cpu.r[2], dos->cpu.r[6], dos->cpu.r[7], dos->cpu.s[3], dos->cpu.s[0], dos->cpu.s[2], dos->cpu.r[4]);
                    goto done;
                    goto done;
                }
            }
        } else { dos->run(997); if (dos->instrCount > 30ull * dos->ips) ++heat[(dos->cpu.s[1] << 16 | dos->cpu.ip) >> 4]; }
    }
done:
    { std::vector<std::pair<unsigned,unsigned>> v; for (auto& kv : heat) v.push_back({kv.second, kv.first}); std::sort(v.rbegin(), v.rend()); for (size_t i = 0; i < v.size() && i < 12; i++) printf("pc %04X:%03Xx %u\n", v[i].second >> 12, (v[i].second & 0xFFF) << 4, v[i].first); }
    const auto& c = dos->cpu;
    printf("steps %llu repOps %llu bails %llu\n", (unsigned long long)c.steps, (unsigned long long)c.repOps, (unsigned long long)c.bails);
    for (int k = 0; k < 8; k++) { int b = -1; for (int o = 0; o < 257; o++) if (c.fOpCyc[o] > (b < 0 ? 0u : c.fOpCyc[b])) b = o; if (b < 0) break; printf("  op %02X cnt %u cyc %u\n", b, (unsigned)c.fOpCnt[b], (unsigned)c.fOpCyc[b]); const_cast<uint32_t&>(c.fOpCyc[b]) = 0; }
    printf("END t=%.1f mode=%02X finished=%d fault=%d op=%02X\n", (double)dos->instrCount / dos->ips, dos->videoMode, (int)dos->finished, (int)dos->cpu.fault, (unsigned)dos->cpu.faultOp);
    return 0;
}
