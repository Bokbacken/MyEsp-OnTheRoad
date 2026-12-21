// Host runner for the DOS emulation: runs a DOS program headless and logs what it does.
// g++ -std=c++17 -O2 -Icomponents/otr_dos/include tools/dosrun.cpp components/otr_dos/otr_dos.cpp components/otr_dos/otr_x86.cpp -o dosrun
// Usage: dosrun <root-dir> <program.exe> [million-instructions=50] [frame.bmp] [ips=3000000]
#include "otr_dos.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static void logLine(void*, const char* line) { printf("%s\n", line); }

static unsigned g_opl = 0;
static void oplWrite(void*, uint8_t, uint8_t) { g_opl++; }
static unsigned g_spk = 0;
static void speaker(void*, uint32_t hz) { g_spk++; if (g_spk < 20) printf("speaker %u Hz\n", hz); }

static void writeBmp(const char* path, const otr_dos::Dos& d) {
    int w = d.width(), h = d.height();
    if (d.videoMode != 0x13 && !d.planar()) { w = 320; h = 200; }
    std::vector<uint8_t> row((size_t)w * 3 + 3);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    uint32_t rowBytes = ((uint32_t)w * 3 + 3) & ~3u, size = 54 + rowBytes * h;
    uint8_t hdr[54] = {'B', 'M'};
    memcpy(hdr + 2, &size, 4);
    uint32_t off = 54, dib = 40, ww = (uint32_t)w, hh = (uint32_t)h;
    memcpy(hdr + 10, &off, 4); memcpy(hdr + 14, &dib, 4); memcpy(hdr + 18, &ww, 4); memcpy(hdr + 22, &hh, 4);
    hdr[26] = 1; hdr[28] = 24;
    fwrite(hdr, 1, 54, f);
    for (int y = h - 1; y >= 0; y--) {
        for (int x = 0; x < w; x++) {
            uint8_t idx = d.planar() ? d.planarPixel(x, y) : d.vram()[y * w + x];
            const uint8_t* p = d.pal[idx];
            row[x * 3 + 0] = (uint8_t)(p[2] * 255 / 63);
            row[x * 3 + 1] = (uint8_t)(p[1] * 255 / 63);
            row[x * 3 + 2] = (uint8_t)(p[0] * 255 / 63);
        }
        fwrite(row.data(), 1, rowBytes, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 3) {
        printf("usage: dosrun <root-dir> <program.exe> [million-instructions=50] [frame.bmp] [ips=3000000]\n");
        return 2;
    }
    int mi = argc > 3 ? atoi(argv[3]) : 50;
    const char* bmp = argc > 4 ? argv[4] : "frame.bmp";
    static uint8_t mem[otr_dos::Dos::kMemSize];
    otr_dos::Dos dos;
    dos.logCb = logLine;
    dos.oplCb = oplWrite;
    dos.speakerCb = speaker;
    if (argc > 5) dos.ips = (uint32_t)atoi(argv[5]);
    dos.init(mem, argv[1]);
    if (!dos.load(argv[2])) return 1;
    printf("start CS:IP=%04X:%04X SS:SP=%04X:%04X\n", dos.cpu.s[otr_x86::CS], dos.cpu.ip, dos.cpu.s[otr_x86::SS], dos.cpu.r[otr_x86::SP]);
    auto t0 = std::chrono::steady_clock::now();
    bool alive = true;
    for (int i = 0; i < mi && alive; i++) alive = dos.run(1000000);
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("%s after %llu instructions, %.2fs host time (%.1f MIPS), CS:IP=%04X:%04X mode=%02X OPL writes=%u\n",
           alive ? "still running" : (dos.finished ? "program ended" : "stopped"),
           (unsigned long long)dos.instrCount, sec, dos.instrCount / sec / 1e6,
           dos.cpu.s[otr_x86::CS], dos.cpu.ip, dos.videoMode, g_opl);
    writeBmp(bmp, dos);
    printf("wrote %s\n", bmp);
    return 0;
}
