#include "otr_tim.h"

#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <strings.h>
#include <cstring>
#include <new>
#include <algorithm>
#include <ctime>
#include <sys/stat.h>

#include "esp_heap_caps.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "otr_dos.h"
#include "otr_opl.h"

namespace {
const char *TAG = "tim";

char s_dir[200];
uint32_t s_fixes = 0;
int s_logLevel = 0;   // game.ini log=: 0 off (nothing written), 1 basic, 2 debug
uint32_t s_clockIps = 0;   // from game.ini; 0 = default
char s_exe[64];
char s_args[72];
char s_opt[64] = "";
char s_msg[300];
volatile OtrTim::State s_state = OtrTim::State::Idle;
volatile bool s_stopReq = false;
TaskHandle_t s_task = nullptr;
SemaphoreHandle_t s_lock = nullptr;
QueueHandle_t s_keys = nullptr;
uint8_t *s_mem = nullptr;    // DOS memory + VGA planes
uint8_t *s_work = nullptr;   // frame being rendered by the task
uint8_t *s_pix = nullptr;    // published frame
uint32_t *s_seen = nullptr;   // plane bytes behind each 8-pixel group of s_work, for incremental planar redraw
uint32_t s_seenKey = 0;
uint32_t s_seenStart = 0;
bool s_seenValid = false;
// s_work and s_pix swap on publish (no copy); each keeps the plane snapshot that matches its own pixels.
uint32_t s_carry[32] = {};   // changes the other buffer has already consumed
uint32_t *s_seenPix = nullptr;
uint32_t s_seenKeyPix = 0;
uint32_t s_seenStartPix = 0;
bool s_seenValidPix = false;
uint8_t s_pal[768];
int s_rows = 400;
uint32_t s_seq = 0;
volatile int s_mx = 0, s_my = 0, s_mb = 0;
volatile uint32_t s_hz = 0;
volatile int s_mips10 = 0;
uint32_t s_phase = 0;
void *s_opl = nullptr;   // AdLib OPL2 core; created per run, guarded by s_oplLock
SemaphoreHandle_t s_oplLock = nullptr;
volatile uint32_t s_oplWrites = 0;
uint32_t s_oplCyc = 0, s_oplBlocks = 0, s_pcmCyc = 0;   // mixer-side cost, measured in audioRender
// Sound Blaster PCM: single producer (emulation task) and single consumer (audio task).
constexpr uint32_t kPcmRing = 8192;
int16_t *s_pcm = nullptr;   // PSRAM; a static array cost 16 KB of internal RAM
volatile uint32_t s_pcmHead = 0, s_pcmTail = 0;
volatile uint32_t s_pcmRate = 0;
uint32_t s_pcmFrac = 0;
int32_t s_pcmLast = 0;

// Per-run performance log on the SD card: header, one line per second, summary footer.
FILE *s_perf = nullptr;
SemaphoreHandle_t s_perfLock = nullptr;
constexpr int kPerfMax = 1800;
uint16_t s_perfMips[kPerfMax], s_perfPub[kPerfMax];
int s_perfN = 0;
int64_t s_perfStart = 0;

void perfWrite(const char *line)
{
    if (!s_perf || !s_perfLock) return;
    xSemaphoreTake(s_perfLock, portMAX_DELAY);
    if (s_perf) fprintf(s_perf, "%s\n", line);
    xSemaphoreGive(s_perfLock);
}

// game.ini optimize=<file>: patterns from the .opt file in the game folder. Any problem leaves the game unoptimised.
void loadOpt(otr_dos::Dos &dos)
{
    if (!s_opt[0]) return;
    char path[272];
    snprintf(path, sizeof(path), "%s/%s", s_dir, s_opt);
    FILE *f = fopen(path, "rb");
    if (!f) { ESP_LOGW(TAG, "optimize: cannot open %s", path); return; }
    char *buf = static_cast<char *>(malloc(8193));
    const size_t n = buf ? fread(buf, 1, 8192, f) : 0;
    fclose(f);
    otr_dos::OptFile of;
    if (buf && otr_dos::parseOpt(buf, n, of)) {
        for (auto &w : of.loops) dos.waitLoops.push_back(w);
        for (auto &w : of.tickLoops) dos.tickLoops.push_back(w);
        for (auto &w : of.counterLoops) dos.counterLoops.push_back(w);
        ESP_LOGI(TAG, "optimize: %s, %d wait loops, %d patterns ignored", s_opt, (int)of.loops.size(), of.ignored);
    } else {
        ESP_LOGW(TAG, "optimize: %s ignored (%s)", s_opt, buf ? of.error.c_str() : "no memory");
    }
    free(buf);
}

void perfOpen()
{
    s_perfN = 0;
    s_perfStart = esp_timer_get_time();
    if (!s_perfLock) s_perfLock = xSemaphoreCreateMutex();
    const char *slash = strrchr(s_dir, '/');
    char game[40];
    strlcpy(game, slash && slash[1] ? slash + 1 : "game", sizeof(game));
    for (char *c = game; *c; ++c) if (*c == ' ' || *c == '\\') *c = '_';
    char path[160];
    mkdir("/sdcard/otr", 0775);
    mkdir("/sdcard/otr/perf", 0775);
    const esp_app_desc_t *app = esp_app_get_description();
    const char *ver = app ? app->version : "unknown";
    char stamp[32];
    const time_t now = time(nullptr);
    struct tm tmv;
    if (now > 1700000000 && localtime_r(&now, &tmv)) strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tmv);
    else snprintf(stamp, sizeof(stamp), "up%07u", (unsigned)(esp_timer_get_time() / 1000000));
    snprintf(path, sizeof(path), "/sdcard/otr/perf/%s_%s_%s.log", game, ver, stamp);
    FILE *f = fopen(path, "w");
    if (!f) { ESP_LOGW(TAG, "perf log: cannot create %s", path); return; }
    ESP_LOGI(TAG, "perf log: %s", path);
    fprintf(f, "# perf log\n# firmware %s\n# game %s (%s)\n# started %s\n", ver, game, s_exe, stamp);
    fflush(f);
    s_perf = f;
}

void perfClose()
{
    if (!s_perf) return;
    const int n = s_perfN < kPerfMax ? s_perfN : kPerfMax;
    auto pct = [&](uint16_t *a, int pc) {
        if (n <= 0) return 0;
        std::sort(a, a + n);
        return int(a[(n - 1) * pc / 100]);
    };
    const int mm = pct(s_perfMips, 50), m90 = pct(s_perfMips, 90), pm = pct(s_perfPub, 50);
    char line[200];
    snprintf(line, sizeof(line), "# summary: %d s, MIPS median %d.%d p90 %d.%d, publish median %d ms/s", int((esp_timer_get_time() - s_perfStart) / 1000000), mm / 10, mm % 10, m90 / 10, m90 % 10, pm);
    xSemaphoreTake(s_perfLock, portMAX_DELAY);
    fprintf(s_perf, "%s\n", line);
    fclose(s_perf);
    s_perf = nullptr;
    xSemaphoreGive(s_perfLock);
    ESP_LOGI(TAG, "%s", line);
}

void logLine(void *, const char *line)
{
    ESP_LOGI(TAG, "%s", line);
    perfWrite(line);
}
void speaker(void *, uint32_t hz) { s_hz = hz; }
void pcmPush(void *, const int16_t *s, int n, uint32_t rate)
{
    if (!s_pcm) return;
    s_pcmRate = rate;
    uint32_t h = s_pcmHead;
    for (int i = 0; i < n; ++i) {
        if (h - s_pcmTail >= kPcmRing) break;
        s_pcm[h % kPcmRing] = s[i];
        h = h + 1;
    }
    s_pcmHead = h;
}
void oplWrite(void *, uint8_t reg, uint8_t val)
{
    s_oplWrites = s_oplWrites + 1;
    if (s_oplLock && xSemaphoreTake(s_oplLock, pdMS_TO_TICKS(5)) == pdTRUE) {
        otrOplWrite(s_opl, reg, val);
        xSemaphoreGive(s_oplLock);
    }
}

// Prints where the CPU cycles go: per-instruction average and the opcodes that cost the most (sampled every 64th step).
void logTop(const char *tag, const uint64_t *cyc, const uint32_t *cnt, uint64_t total)
{
    if (!total) return;
    uint64_t tmp[256];
    memcpy(tmp, cyc, sizeof(tmp));
    char line[200];
    int len = snprintf(line, sizeof(line), "%s:", tag);
    for (int r = 0; r < 5; ++r) {
        int best = 0;
        for (int i = 1; i < 256; ++i) if (tmp[i] > tmp[best]) best = i;
        if (!tmp[best]) break;
        len += snprintf(line + len, sizeof(line) - len, " %02X=%d%%(%uk cyc/call, n%u)", best, int(tmp[best] * 100 / total), (unsigned)(tmp[best] / cnt[best] / 1000), (unsigned)cnt[best]);
        tmp[best] = 0;
    }
    ESP_LOGI(TAG, "%s", line);
}

// Program-counter sampling: one sample per short run slice, bucketed by 128-byte code block.
constexpr int kPcSlots = 1024;
// The tables live in PSRAM (allocated on first use) so the profiler costs no internal RAM.
uint32_t *s_pcKey = nullptr;
uint32_t *s_pcCnt = nullptr;
uint64_t *s_pcCyc = nullptr;   // CPU cycles of the slices that ended in each block
uint32_t s_pcTotal = 0;
// Which 64 KB blocks of guest memory the sampled registers point into: code, stack, data (DS:SI and ES:DI).
uint32_t s_blk[4][16] = {};

void pcSample(const otr_x86::Cpu &cpu, uint32_t sliceCyc)
{
    if (!s_pcKey) {
        s_pcKey = static_cast<uint32_t *>(heap_caps_calloc(kPcSlots, sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        s_pcCnt = static_cast<uint32_t *>(heap_caps_calloc(kPcSlots, sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        s_pcCyc = static_cast<uint64_t *>(heap_caps_calloc(kPcSlots, sizeof(uint64_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!s_pcKey || !s_pcCnt || !s_pcCyc) { s_pcTotal = 0; return; }
    }
    ++s_blk[0][cpu.lin(cpu.s[otr_x86::CS], cpu.ip) >> 16];
    ++s_blk[1][cpu.lin(cpu.s[otr_x86::SS], cpu.r[otr_x86::SP]) >> 16];
    ++s_blk[2][cpu.lin(cpu.s[otr_x86::DS], cpu.r[otr_x86::SI]) >> 16];
    ++s_blk[3][cpu.lin(cpu.s[otr_x86::ES], cpu.r[otr_x86::DI]) >> 16];
    const uint32_t key = (((uint32_t(cpu.s[otr_x86::CS]) << 4) + cpu.ip) >> 7) + 1;
    uint32_t i = (key * 2654435761u) >> 22;
    for (int n = 0; n < kPcSlots; ++n, i = (i + 1) & (kPcSlots - 1)) {
        if (s_pcKey[i] == key || !s_pcKey[i]) { s_pcKey[i] = key; ++s_pcCnt[i]; s_pcCyc[i] += sliceCyc; ++s_pcTotal; return; }
    }
}

void logPc()
{
    if (!s_pcTotal || !s_pcKey) return;
    char line[240];
    int len = snprintf(line, sizeof(line), "prof pc (%u samples):", (unsigned)s_pcTotal);
    static int dumps = 0;
    uint32_t hot[3] = {0, 0, 0};
    for (int r = 0; r < 8; ++r) {
        int b = -1;
        for (int i = 0; i < kPcSlots; ++i) if (s_pcKey[i] && (b < 0 || s_pcCnt[i] > s_pcCnt[b])) b = i;
        if (b < 0 || !s_pcCnt[b]) break;
        if (r < 3) hot[r] = (s_pcKey[b] - 1) << 7;
        len += snprintf(line + len, sizeof(line) - len, " %05X=%u%%", (unsigned)((s_pcKey[b] - 1) << 7), (unsigned)(s_pcCnt[b] * 100ull / s_pcTotal));
        len += snprintf(line + len, sizeof(line) - len, "(%uc)", (unsigned)(s_pcCyc[b] / s_pcCnt[b] / 2000));
        s_pcCnt[b] = 0;
    }
    ESP_LOGI(TAG, "%s", line);
    perfWrite(line);
    static const char *const kBlkName[4] = {"code", "stack", "ds:si", "es:di"};
    for (int c = 0; c < 4; ++c) {
        char bl[200];
        int bn = snprintf(bl, sizeof(bl), "prof blk %s (64K blocks %%):", kBlkName[c]);
        for (int k = 0; k < 16; ++k) {
            if (s_blk[c][k] * 100ull / s_pcTotal) bn += snprintf(bl + bn, sizeof(bl) - bn, " %X=%u", k, (unsigned)(s_blk[c][k] * 100ull / s_pcTotal));
        }
        ESP_LOGI(TAG, "%s", bl);
        perfWrite(bl);
    }
    memset(s_blk, 0, sizeof(s_blk));
    // Raw bytes of the three hottest blocks (plus the following block) for offline disassembly.
    static uint32_t dumped[12] = {};
    if (dumps < 12 && s_mem) {
        for (int r = 0; r < 3 && hot[r]; ++r) {
            bool done = false;
            for (int k = 0; k < dumps; ++k) done |= dumped[k] == hot[r];
            if (done || dumps >= 12) continue;
            dumped[dumps++] = hot[r];
            for (uint32_t o = 0; o < 256; o += 32) {
                char hx[100];
                int n = snprintf(hx, sizeof(hx), "code %05X:", (unsigned)(hot[r] + o));
                for (int k = 0; k < 32; ++k) n += snprintf(hx + n, sizeof(hx) - n, "%02X", s_mem[hot[r] + o + k]);
                ESP_LOGI(TAG, "%s", hx);
                perfWrite(hx);
            }
        }
    }
    memset(s_pcKey, 0, kPcSlots * sizeof(uint32_t));
    memset(s_pcCnt, 0, kPcSlots * sizeof(uint32_t));
    memset(s_pcCyc, 0, kPcSlots * sizeof(uint64_t));
    s_pcTotal = 0;
}

void logHeat(otr_dos::Dos &dos)
{
    logPc();
    {
        char st[240];
        dos.stateLine(st, sizeof st);
        perfWrite(st);
        dos.dumpPanel();
    }
    {
        uint32_t rd[64], wr[64];
        dos.heatTake(rd, wr);
        uint64_t tot = 0, tw = 0, tr = 0;
        for (int i = 0; i < 64; ++i) { tot += (uint64_t)rd[i] + wr[i]; tw += wr[i]; tr += rd[i]; }
        if (tot) {
            // Blocks are 1K plane offsets = 4 KB of interleaved data; list the hottest with their share of all VGA accesses.
            uint32_t acc[64];
            for (int i = 0; i < 64; ++i) acc[i] = rd[i] + wr[i];
            char hl[220]; int hn = snprintf(hl, sizeof(hl), "heat vga: %u rd %u wr; top 4K blocks:", (unsigned)tr, (unsigned)tw);
            uint64_t cum = 0;
            for (int r = 0; r < 12; ++r) {
                int b = 0;
                for (int i = 1; i < 64; ++i) if (acc[i] > acc[b]) b = i;
                if (!acc[b]) break;
                cum += acc[b];
                if (r < 8) hn += snprintf(hl + hn, sizeof(hl) - hn, " %02X=%d%%", b, int(acc[b] * 100ull / tot));
                acc[b] = 0;
            }
            snprintf(hl + hn, sizeof(hl) - hn, " | top12 (48 KB)=%d%%", int(cum * 100 / tot));
            ESP_LOGI(TAG, "%s", hl);
            perfWrite(hl);
        }
    }
    {
        char ol[300];
        snprintf(ol, sizeof(ol), "prof ops: %u port accesses (%u cyc, %u/access), %u far calls in ~%u M instr; mixer opl %u cyc/block, pcm %u cyc/block (%u blocks); unpack hook %u hits, %u instr, %u cyc; idle skip %u times, %u instr", (unsigned)dos.cpu.ioOps, (unsigned)dos.cpu.ioCyc, (unsigned)(dos.cpu.ioOps ? dos.cpu.ioCyc / dos.cpu.ioOps : 0), (unsigned)dos.cpu.farCalls, (unsigned)(dos.cpu.steps / 1000000), (unsigned)(s_oplBlocks ? s_oplCyc / s_oplBlocks : 0), (unsigned)(s_oplBlocks ? s_pcmCyc / s_oplBlocks : 0), (unsigned)s_oplBlocks, (unsigned)dos.cpu.nibHits, (unsigned)dos.cpu.nibInstr, (unsigned)dos.cpu.nibCyc, (unsigned)dos.spinSkips, (unsigned)dos.spinInstr);
        s_oplCyc = 0; s_pcmCyc = 0; s_oplBlocks = 0;
        ESP_LOGI(TAG, "%s", ol);
        perfWrite(ol);
        uint64_t tot = 0;
        for (int i = 0; i < 257; ++i) tot += dos.cpu.fOpCyc[i];
        char ol2[300];
        int on = snprintf(ol2, sizeof(ol2), "prof op (%u Mcyc):", (unsigned)(tot / 1000000));
        bool used[257] = {};
        for (int k = 0; k < 14 && tot; ++k) {
            int b = -1;
            for (int i = 0; i < 257; ++i) if (!used[i] && (b < 0 || dos.cpu.fOpCyc[i] > dos.cpu.fOpCyc[b])) b = i;
            used[b] = true;
            if (!dos.cpu.fOpCnt[b]) break;
            on += snprintf(ol2 + on, sizeof(ol2) - on, " %02X:%d%%/%uc", b, (int)(dos.cpu.fOpCyc[b] * 100ull / tot), (unsigned)(dos.cpu.fOpCyc[b] / dos.cpu.fOpCnt[b]));
            if (on > (int)sizeof(ol2) - 24) break;
        }
        ESP_LOGI(TAG, "%s", ol2);
        perfWrite(ol2);
        memset(dos.cpu.fOpCyc, 0, sizeof(dos.cpu.fOpCyc)); memset(dos.cpu.fOpCnt, 0, sizeof(dos.cpu.fOpCnt));
    }
    dos.cpu.ioOps = 0; dos.cpu.farCalls = 0; dos.cpu.ioCyc = 0; dos.cpu.nibHits = dos.cpu.nibInstr = dos.cpu.nibCyc = 0; dos.spinSkips = dos.spinInstr = 0;
    otr_x86::Cpu &cpu = dos.cpu;
    uint64_t hleTotal = 0;
    for (int i = 0; i < 256; ++i) hleTotal += dos.hleCyc[i];
    ESP_LOGI(TAG, "prof: host-handled INT total %u Mcyc (of ~%u Mcyc in run)", (unsigned)(hleTotal / 1000000), (unsigned)(cpu.runCyc / 1000000));
    logTop("prof INT", dos.hleCyc, dos.hleCnt, hleTotal);
    logTop("prof INT21 AH", dos.dosCyc, dos.dosCnt, dos.hleCyc[0x21]);
    memset(dos.hleCyc, 0, sizeof(dos.hleCyc));
    memset(dos.hleCnt, 0, sizeof(dos.hleCnt));
    memset(dos.dosCyc, 0, sizeof(dos.dosCyc));
    memset(dos.dosCnt, 0, sizeof(dos.dosCnt));
    uint64_t sampledCyc = 0, sampledCnt = 0;
    for (int i = 0; i < 256; ++i) { sampledCyc += cpu.opCyc[i]; sampledCnt += cpu.opCnt[i]; }
    if (!cpu.steps) return;
    if (!sampledCnt) {
        uint64_t bt = cpu.bails;
        ESP_LOGI(TAG, "prof fast: %u cyc/instr overall, %.1f%% of instructions handed to step()", (unsigned)(cpu.runCyc / cpu.steps), 100.0 * double(bt) / double(cpu.steps));
        uint32_t tb[256]; memcpy(tb, cpu.bailOp, sizeof(tb));
        char bl[200]; int bn = snprintf(bl, sizeof(bl), "prof bail:");
        for (int q = 0; q < 8; ++q) { int b = 0; for (int i = 1; i < 256; ++i) if (tb[i] > tb[b]) b = i; if (!tb[b]) break; bn += snprintf(bl + bn, sizeof(bl) - bn, " %02X=%u", b, (unsigned)tb[b]); tb[b] = 0; }
        ESP_LOGI(TAG, "%s", bl);
        memset(cpu.bailOp, 0, sizeof(cpu.bailOp)); cpu.bails = 0; cpu.runCyc = 0; cpu.steps = 0; cpu.repOps = 0;
        return;
    }
    ESP_LOGI(TAG, "prof: %u cyc/instr overall, %u cyc/step sampled, REP element ops %.2f per instr",
             (unsigned)(cpu.runCyc / cpu.steps), (unsigned)(sampledCyc / sampledCnt), double(cpu.repOps) / double(cpu.steps));
    uint32_t tmp[256];
    memcpy(tmp, cpu.opCyc, sizeof(tmp));
    char line[200];
    int len = snprintf(line, sizeof(line), "prof top:");
    for (int r = 0; r < 8; ++r) {
        int best = 0;
        for (int i = 1; i < 256; ++i) if (tmp[i] > tmp[best]) best = i;
        if (!tmp[best]) break;
        len += snprintf(line + len, sizeof(line) - len, " %02X=%d%%(%ucyc,n%u)", best, int(tmp[best] * 100ull / sampledCyc),
                        (unsigned)(tmp[best] / cpu.opCnt[best]), (unsigned)cpu.opCnt[best]);
        tmp[best] = 0;
    }
    ESP_LOGI(TAG, "%s", line);
    memset(cpu.opCyc, 0, sizeof(cpu.opCyc));
    memset(cpu.opCnt, 0, sizeof(cpu.opCnt));
    cpu.runCyc = 0;
    cpu.steps = 0;
    cpu.repOps = 0;
}
// Start-up micro benchmark: how many CPU cycles one emulated instruction and one memory read cost on this device.
void bench(otr_dos::Dos &dos)
{
    otr_x86::Cpu &c = dos.cpu;
    uint8_t *base = c.mem + 0x20000;
    auto timeRun = [&](const char *name, int n) {
        c.reset();
        c.s[otr_x86::CS] = 0x2000;
        c.s[otr_x86::DS] = 0x2000;
        c.r[otr_x86::BX] = 0x8000;
        c.ip = 0;
        const uint32_t t0 = otr_x86::cpuCycles();
        const int done = c.run(n);
        const uint32_t dt = otr_x86::cpuCycles() - t0;
        ESP_LOGI(TAG, "bench %s: %u cyc/instr (%d instr)", name, (unsigned)(done ? dt / done : 0), done);
    };
    memset(base, 0x90, 0x10000);
    for (int pass = 0; pass < 2; ++pass) {
    c.fast = pass == 1;
    ESP_LOGI(TAG, "bench: fast path %s", c.fast ? "on" : "off");
    memset(base, 0x90, 0x10000);
    timeRun("NOP", 30000);
    for (int i = 0; i + 3 <= 0x10000; i += 3) { base[i] = 0xB8; base[i + 1] = 0x34; base[i + 2] = 0x12; }
    timeRun("MOV AX,imm", 20000);
    for (int i = 0; i + 2 <= 0x8000; i += 2) { base[i] = 0x8B; base[i + 1] = 0x07; }   // MOV AX,[BX]
    memset(base + 0x8000, 0, 0x8000);
    timeRun("MOV AX,[BX]", 16000);
    for (int i = 0; i + 2 <= 0x8000; i += 2) { base[i] = 0x89; base[i + 1] = 0x07; }   // MOV [BX],AX
    timeRun("MOV [BX],AX", 16000);
    }
    c.fast = true;
    memset(base, 0, 0x10000);
    c.reset();

    // Raw read cost: PSRAM (the DOS memory) versus internal RAM, dependent loads over 32 KB.
    uint8_t *ram = static_cast<uint8_t *>(heap_caps_malloc(32768, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (ram) {
        memset(ram, 1, 32768);
        volatile uint32_t sink = 0;
        uint32_t t0 = otr_x86::cpuCycles();
        uint32_t idx = 0;
        for (int i = 0; i < 100000; ++i) { idx = (idx + 4093 + ram[idx]) & 0x7FFF; }
        const uint32_t dtRam = otr_x86::cpuCycles() - t0;
        volatile uint8_t *ps = base;   // zero-filled PSRAM, same access pattern
        t0 = otr_x86::cpuCycles();
        idx = 0;
        for (int i = 0; i < 100000; ++i) { idx = (idx + 4093 + ps[idx]) & 0x7FFF; }
        const uint32_t dtPs = otr_x86::cpuCycles() - t0;
        t0 = otr_x86::cpuCycles();
        for (int i = 0; i < 1000; ++i) sink = sink + otr_x86::cpuCycles();
        const uint32_t dtCnt = otr_x86::cpuCycles() - t0;
        ESP_LOGI(TAG, "bench reads: internal %u cyc/read, PSRAM %u cyc/read (idx %u); cycle counter call %u cyc", (unsigned)(dtRam / 100000), (unsigned)(dtPs / 100000), (unsigned)idx, (unsigned)(dtCnt / 1000));
        heap_caps_free(ram);
    }
    // Working-set sweep over the DOS memory: dependent loads with a pseudo-random stride show where the PSRAM cache starts to miss.
    {
        volatile uint8_t *ps = base;
        static const uint32_t kSizes[] = {16384, 65536, 131072, 262144, 524288, 1048576};
        for (uint32_t sz : kSizes) {
            const uint32_t mask = sz - 1;
            uint32_t idx = 0;
            for (uint32_t i = 0; i < sz; i += 4) (void)ps[(i * 2654435761u) & mask];   // warm up
            uint32_t t0 = otr_x86::cpuCycles();
            for (int i = 0; i < 50000; ++i) idx = (idx * 1103515245u + 12345u + ps[idx & mask]) >> 3;
            const uint32_t dt = otr_x86::cpuCycles() - t0;
            ESP_LOGI(TAG, "bench sweep %u KB: %u cyc/read (idx %u)", (unsigned)(sz >> 10), (unsigned)(dt / 50000), (unsigned)idx);
        }
    }
    memset(base, 0, 0x10000);
    c.reset();
}
// Publish cost split for the perf log, reset every second.
int64_t s_renderUs = 0, s_copyUs = 0;
uint32_t s_dirtyRows = 0, s_fullFrames = 0;
uint32_t s_keyChg[otr_dos::Dos::kKeyParts] = {};   // publishes per second in which each planarKey field differed from the previous publish
uint32_t s_keyPrev[otr_dos::Dos::kKeyParts] = {};

bool s_textValid = false;   // the last published frame is the text screen kept in publish()'s static copy

void publish(otr_dos::Dos &dos){
    if (!dos.textMode()) s_textValid = false;
    int rows;
    int y0 = 0, y1 = -1;   // rows of s_work that changed
    if (dos.modeX()) {
        s_seenValid = false;
        rows = dos.height();
        dos.renderModeX(s_work, OtrTim::W);
        y0 = 0; y1 = rows - 1;
    } else if (dos.planar()) {
        rows = dos.height();
        const uint32_t key = dos.planarKey();
        {
            uint32_t kp[otr_dos::Dos::kKeyParts];
            dos.planarParts(kp);
            for (int i = 0; i < otr_dos::Dos::kKeyParts; i++) { if (kp[i] != s_keyPrev[i]) ++s_keyChg[i]; s_keyPrev[i] = kp[i]; }
        }
        const bool full = !s_seenValid || key != s_seenKey || !s_seen;
        const int64_t r0 = esp_timer_get_time();
        uint32_t cur[32];
        dos.dirtyRead(cur);
        dos.dirtyMerge(s_carry);
        const uint32_t start = s_keyPrev[0];
        dos.renderPlanar(s_work, OtrTim::W, s_seen, full, &y0, &y1, start != s_seenStart);
        memcpy(s_carry, cur, sizeof(s_carry));
        s_renderUs += esp_timer_get_time() - r0;
        if (full) { y0 = 0; y1 = rows - 1; ++s_fullFrames; }
        s_seenKey = key;
        s_seenStart = start;
        s_seenValid = s_seen != nullptr;
    } else if (dos.videoMode == 0x13) {
        s_seenValid = false;
        const uint8_t *v = dos.vram();
        for (int y = 0; y < 200; ++y) {
            uint8_t *d = s_work + size_t(y) * OtrTim::W;
            for (int x = 0; x < 320; ++x) d[2 * x] = d[2 * x + 1] = v[y * 320 + x];
        }
        rows = 200;
        y0 = 0; y1 = 199;
    } else if (dos.textMode()) {
        // Text modes: republish only when the character cells changed.
        static uint8_t prev[80 * 25 * 2];
        static uint8_t prevMode = 0xFF;
        const size_t n = size_t(dos.textCols()) * 25 * 2;
        if (s_textValid && prevMode == dos.videoMode && memcmp(prev, dos.textMem(), n) == 0) return;
        memcpy(prev, dos.textMem(), n);
        s_textValid = true; prevMode = dos.videoMode;
        s_seenValid = false;
        static int diag = 0;
        if (diag < 6) {   // diagnostic: where does the game put its text?
            ++diag;
            int nb8 = 0, nb0 = 0, nbA = 0;
            for (int i = 0; i < 80 * 25; ++i) {
                if (dos.cpu.mem[0xB8000 + i * 2] > ' ') ++nb8;
                if (dos.cpu.mem[0xB0000 + i * 2] > ' ') ++nb0;
            }
            for (int i = 0; i < 0x10000; ++i) if (dos.cpu.mem[0xA0000 + i]) ++nbA;
            char l0[81] = {};
            for (int i = 0; i < 80; ++i) { uint8_t c = dos.textMem()[i * 2]; l0[i] = c >= ' ' && c < 127 ? char(c) : '.'; }
            char msg[200];
            snprintf(msg, sizeof msg, "text publish %d: mode %02X cols %d nonblank B8=%d B0=%d A0bytes=%d row0=[%s]", diag, dos.videoMode, dos.textCols(), nb8, nb0, nbA, l0);
            perfWrite(msg);
        }
        dos.renderText(s_work, OtrTim::W);
        rows = 400;
        y0 = 0; y1 = 399;
    } else if (dos.cgaMode()) {
        s_seenValid = false;
        dos.renderCga(s_work, OtrTim::W);
        rows = 200;
        y0 = 0; y1 = 199;
    } else {
        return;
    }
    const int64_t c0 = esp_timer_get_time();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (y1 >= y0) s_dirtyRows += uint32_t(y1 - y0 + 1);
    std::swap(s_work, s_pix);
    std::swap(s_seen, s_seenPix);
    std::swap(s_seenKey, s_seenKeyPix);
    std::swap(s_seenStart, s_seenStartPix);
    std::swap(s_seenValid, s_seenValidPix);
    for (int i = 0; i < 256; ++i) {
        for (int c = 0; c < 3; ++c) {
            const uint8_t v = dos.pal[i][c] & 0x3F;   // 6-bit DAC to 8-bit
            s_pal[i * 3 + c] = uint8_t((v << 2) | (v >> 4));
        }
    }
    s_rows = rows;
    ++s_seq;
    xSemaphoreGive(s_lock);
    s_copyUs += esp_timer_get_time() - c0;
}

void taskMain(void *)
{
    // The emulator object is large (file handles, tables), keep it off the task stack.
    // CPU registers and tables are hot: internal RAM keeps them out of the PSRAM cache that the 1 MB DOS memory thrashes.
    void *raw = heap_caps_malloc(sizeof(otr_dos::Dos), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    ESP_LOGI(TAG, "emulator object %u bytes, %s RAM", (unsigned)sizeof(otr_dos::Dos), raw ? "internal" : "PSRAM");
    if (!raw) raw = heap_caps_malloc(sizeof(otr_dos::Dos), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!raw) {
        strlcpy(s_msg, "out of memory", sizeof(s_msg));
        s_state = OtrTim::State::Failed;
        s_task = nullptr;
        vTaskDelete(nullptr);
        return;
    }
    otr_dos::Dos *dos = new (raw) otr_dos::Dos();
    dos->logCb = s_logLevel ? logLine : nullptr;
    dos->logLevel = s_logLevel;
    dos->speakerCb = speaker;
    dos->oplCb = oplWrite;
    dos->pcmCb = pcmPush;
    dos->egaFull64 = (s_fixes & 1) != 0;
    dos->honorPageSelect = (s_fixes & 2) == 0;
    dos->honorCgaPorts = (s_fixes & 4) != 0;
    dos->blasterEnv = (s_fixes & 16) == 0;
    if (s_fixes & 8) dos->waitLoops.push_back(otr_dos::lemmingsWaitLoop());
    loadOpt(*dos);
    dos->init(s_mem, s_dir);
    bench(*dos);
    dos->ips = (s_clockIps >= 100000 && s_clockIps <= 8000000) ? s_clockIps : 4000000;   // emulated clock; game timers run in real time only if the device sustains this many instructions per second
    // Experiment: an empty file named <instructions per second>.ips (e.g. 2700000.ips, 500000..8000000) in the game folder replaces the default; rename it to change the value.
    if (DIR* d = opendir(s_dir)) {
        while (const dirent* e = readdir(d)) {
            const char* dot = strrchr(e->d_name, '.');
            if (!dot || strcasecmp(dot, ".ips") != 0) continue;
            char* end = nullptr;
            const unsigned long v = strtoul(e->d_name, &end, 10);
            if (end == dot && v >= 100000 && v <= 8000000) { dos->ips = (uint32_t)v; break; }
        }
        closedir(d);
    }
    ESP_LOGI(TAG, "emulated clock %u instr/s", (unsigned)dos->ips);
    if (!dos->load(s_exe, s_args)) {
        snprintf(s_msg, sizeof(s_msg), "cannot load %s", s_exe);
        s_state = OtrTim::State::Failed;
    } else {
        if (s_logLevel) {
            perfOpen();
            char il[280];
            snprintf(il, sizeof(il), "log level %s, emulated clock %u instr/s, op profile %d, fixes %u, wait loops %d (optimize=%s), args [%s]", s_logLevel >= 2 ? "debug" : "basic", (unsigned)dos->ips, OTR_X86_PROFILE, (unsigned)s_fixes, (int)dos->waitLoops.size(), s_opt[0] ? s_opt : "-", s_args);
            perfWrite(il);
        }
        const int64_t t0 = esp_timer_get_time();
        int64_t lastFrame = t0, lastStat = t0;
        uint64_t statBase = 0;
        int lastMouse = -1, lastMx = -1, lastMy = -1;
        uint32_t prevEvt = 0, vrBase = 0, spinBase = 0; uint32_t lastGen = ~0u, prevGen = 0, quietRun = 0, pubQuiet = 0, pubTimeout = 0; int64_t lastPubT = 0;
        int64_t frameGap = 100000, pubUs = 0, sleepUs = 0; uint32_t pubCnt = 0, gaBase = 0, rdBase = 0, swBase = 0; int heatTick = 0;
        while (!s_stopReq) {
            int32_t ev;
            while (s_keys && xQueueReceive(s_keys, &ev, 0) == pdTRUE) dos->key(uint8_t(ev >> 9), uint8_t(ev >> 1), ev & 1);
            if (s_mb != lastMouse || s_mx != lastMx || s_my != lastMy) {
                lastMouse = s_mb;
                lastMx = s_mx;
                lastMy = s_my;
                dos->mouse(lastMx, lastMy, lastMouse);
            }
            const uint32_t cyc0 = otr_x86::cpuCycles();
            if (!dos->run(2000)) break;
            if (s_logLevel >= 2) pcSample(dos->cpu, otr_x86::cpuCycles() - cyc0);
            const int64_t now = esp_timer_get_time();
            // Never run faster than the emulated clock; a slower device simply runs below real time.
            const int64_t ahead = int64_t(dos->instrCount * 1000000 / dos->ips) - (now - t0);
            if (ahead > 2000) {
                vTaskDelay(pdMS_TO_TICKS(ahead / 1000));
                sleepUs += esp_timer_get_time() - now;
            }
            const uint32_t genNow = dos->vgaGen;
            if (genNow == prevGen) { if (quietRun < 1000) ++quietRun; } else { prevGen = genNow; quietRun = 0; }
            // A retrace poll that hits the vertical-retrace window (or a CRTC start flip) marks a frame boundary even when the
            // game redraws continuously and VRAM never goes quiet.
            const bool retrace = dos->frameEvt != prevEvt;
            prevEvt = dos->frameEvt;
            if (now - lastFrame >= frameGap || (quietRun == 4 && now - lastFrame >= 33000) || (retrace && now - lastFrame >= 30000)) {
                const uint32_t gen = dos->vgaGen;
                // EGA games draw sprites straight into the visible page; publish only when VRAM has been quiet for a few
                // slices (frame finished), or after 250 ms, so a half-drawn frame is not shown.
                const bool quiet = quietRun >= 4 || retrace;
                const bool settled = dos->videoMode != 0x0D || quiet || now - lastPubT >= 250000;
                if (settled && (gen != lastGen || now - lastFrame >= 500000 || !dos->planar())) {
                    lastGen = gen;
                    if (quiet) ++pubQuiet; else ++pubTimeout;
                    lastPubT = now;
                    publish(*dos);
                    const int64_t cost = esp_timer_get_time() - now;
                    pubUs += cost; ++pubCnt;
                    // Frame work may take up to ~1/3 of the time (was 1/5): smoother dragging matters more than game speed.
                    frameGap = cost * 3 > 50000 ? cost * 3 : 50000;
                    if (frameGap > 500000) frameGap = 500000;
                }
                // Alternate the next gap so sampling does not lock onto the game's blink period.
                lastFrame = (pubCnt & 1) || retrace ? now : now + 45000;
                vTaskDelay(1);   // keep the idle task and watchdog fed
            }
            if (now - lastStat >= 1000000) {
                s_mips10 = int((dos->instrCount - statBase) * 10 / uint64_t(now - lastStat));
                if (s_logLevel >= 2) ESP_LOGI(TAG, "%d.%d MIPS, publish %d ms/s (%u frames), frame gap %d ms, planar wr %u/s rd %u/s, idle %d ms/s, opl wr %u, sb irq %u smp %u, pub quiet %u timeout %u, vr polls %u, start %04X wr %u pan %d", s_mips10 / 10, s_mips10 % 10, int(pubUs / 1000), (unsigned)pubCnt, int(frameGap / 1000), (unsigned)(dos->vgaGen - gaBase), (unsigned)(dos->vgaRdCount - rdBase), int(sleepUs / 1000), (unsigned)s_oplWrites, (unsigned)dos->sbIrqCount, (unsigned)dos->sbSamples, (unsigned)pubQuiet, (unsigned)pubTimeout, (unsigned)(dos->vrPolls - vrBase), (unsigned)dos->crtcStart(), (unsigned)(dos->startWrites - swBase), dos->penPan());
                if (s_perfN < kPerfMax) { s_perfMips[s_perfN] = uint16_t(s_mips10); s_perfPub[s_perfN] = uint16_t(pubUs / 1000); }
                ++s_perfN;
                if (s_perf && (s_logLevel >= 2 || s_perfN % 10 == 0)) {
                    char pl[240];
                    snprintf(pl, sizeof(pl), "%d.%d MIPS, publish %d ms/s (%u frames: render %d ms, copy %d ms, %u dirty rows, %u full), planar wr %u/s rd %u/s, idle %d ms/s, skipped %u kinstr/s", s_mips10 / 10, s_mips10 % 10, int(pubUs / 1000), (unsigned)pubCnt, int(s_renderUs / 1000), int(s_copyUs / 1000), (unsigned)s_dirtyRows, (unsigned)s_fullFrames, (unsigned)(dos->vgaGen - gaBase), (unsigned)(dos->vgaRdCount - rdBase), int(sleepUs / 1000), (unsigned)((dos->spinInstr - spinBase) / 1000));
                    perfWrite(pl);
                    if (s_fullFrames) { char kl[120]; snprintf(kl, sizeof(kl), "key changes: start %u, linecmp %u, height %u, mode %u, pan %u, offset %u, palette %u", (unsigned)s_keyChg[0], (unsigned)s_keyChg[1], (unsigned)s_keyChg[2], (unsigned)s_keyChg[3], (unsigned)s_keyChg[4], (unsigned)s_keyChg[5], (unsigned)s_keyChg[6]); perfWrite(kl); }
                    if (s_perfN % 5 == 0) { xSemaphoreTake(s_perfLock, portMAX_DELAY); if (s_perf) fflush(s_perf); xSemaphoreGive(s_perfLock); }
                }
                swBase = dos->startWrites; vrBase = dos->vrPolls; spinBase = dos->spinInstr;
                s_renderUs = s_copyUs = 0; s_dirtyRows = s_fullFrames = 0; memset(s_keyChg, 0, sizeof(s_keyChg));
                sleepUs = 0; pubUs = 0; pubCnt = 0; gaBase = dos->vgaGen; rdBase = dos->vgaRdCount;
                statBase = dos->instrCount;
                lastStat = now;
                if (s_logLevel >= 2 && ++heatTick >= 15) {
                    heatTick = 0;
                    logHeat(*dos);
                }
            }
        }
        if (dos->cpu.fault) {
            snprintf(s_msg, sizeof(s_msg), "CPU fault: opcode %02X", dos->cpu.faultOp);
            s_state = OtrTim::State::Failed;
        } else if (s_state == OtrTim::State::Running) {
            s_state = OtrTim::State::Ended;
        }
    }
    s_hz = 0;
    perfClose();
    if (s_oplLock) {
        xSemaphoreTake(s_oplLock, portMAX_DELAY);
        void *opl = s_opl;
        s_opl = nullptr;
        xSemaphoreGive(s_oplLock);
        otrOplDestroy(opl);
    }
    dos->~Dos();
    heap_caps_free(dos);
    ESP_LOGI(TAG, "emulator finished");
    s_task = nullptr;
    vTaskDelete(nullptr);
}
}  // namespace

namespace OtrTim {

bool start(const char *dataDir, const char *exe, uint32_t clockIps, uint32_t fixes, const char *args, int logLevel, const char *optFile)
{
    if (s_task) return false;
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_keys) s_keys = xQueueCreate(64, sizeof(int32_t));
    if (!s_mem) s_mem = static_cast<uint8_t *>(heap_caps_malloc(otr_dos::Dos::kTotalSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_pix) s_pix = static_cast<uint8_t *>(heap_caps_calloc(W * H, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_work) s_work = static_cast<uint8_t *>(heap_caps_calloc(W * H, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_pcm) s_pcm = static_cast<int16_t *>(heap_caps_calloc(kPcmRing, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_seen) s_seen = static_cast<uint32_t *>(heap_caps_calloc(80 * 480, sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_seenPix) s_seenPix = static_cast<uint32_t *>(heap_caps_calloc(80 * 480, sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    s_seenValid = s_seenValidPix = false;
    memset(s_carry, 0xFF, sizeof(s_carry));
    if (!s_mem || !s_pix || !s_work) {
        strlcpy(s_msg, "out of memory", sizeof(s_msg));
        return false;
    }
    xQueueReset(s_keys);
    memset(s_pal, 0, sizeof(s_pal));
    memset(s_pix, 0, W * H);
    memset(s_work, 0, W * H);
    s_seq = 0;
    s_rows = 400;
    s_msg[0] = 0;
    s_stopReq = false;
    s_mx = 0;
    s_my = 0;
    s_mb = 0;
    s_hz = 0;
    s_phase = 0;
    s_oplWrites = 0;
    s_pcmHead = 0; s_pcmTail = 0; s_pcmRate = 0; s_pcmFrac = 0; s_pcmLast = 0;
    if (!s_oplLock) s_oplLock = xSemaphoreCreateMutex();
    if (s_oplLock) {
        xSemaphoreTake(s_oplLock, portMAX_DELAY);
        if (!s_opl) s_opl = otrOplCreate(22050);
        xSemaphoreGive(s_oplLock);
    }
    strlcpy(s_dir, dataDir, sizeof(s_dir));
    s_clockIps = clockIps;
    s_fixes = fixes;
    s_logLevel = logLevel < 0 ? 0 : (logLevel > 2 ? 2 : logLevel);
    strlcpy(s_exe, exe, sizeof(s_exe));
    strlcpy(s_opt, optFile ? optFile : "", sizeof(s_opt));
    // DOS command tail starts with a blank, like the text after the program name on a command line.
    snprintf(s_args, sizeof(s_args), "%s%s", (args && args[0] && args[0] != ' ') ? " " : "", args ? args : "");
    s_state = State::Running;
    static StaticTask_t tcb;
    static StackType_t *stack = nullptr;
    constexpr size_t kStack = 32 * 1024;
    if (!stack) stack = static_cast<StackType_t *>(heap_caps_malloc(kStack, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!stack) stack = static_cast<StackType_t *>(heap_caps_malloc(kStack, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!stack) {
        s_state = State::Failed;
        return false;
    }
    s_task = xTaskCreateStaticPinnedToCore(taskMain, "tim", kStack / sizeof(StackType_t), nullptr, 1, stack, &tcb, 1);   // prio 1 (below the lvgl task, prio 2, which shares core 1 and must get its turn); core 1: core 0 carries the audio mixer (prio 6, OPL synth), Wi-Fi and the UI; sharing it cost about 35 % emulation speed
    if (!s_task) {
        s_state = State::Failed;
        return false;
    }
    return true;
}

void stop()
{
    s_stopReq = true;
    for (int i = 0; i < 100 && s_task; ++i) vTaskDelay(pdMS_TO_TICKS(50));
    s_state = State::Idle;
}

State state() { return s_state; }

const char *message() { return s_msg; }

bool copyFrame(uint8_t *pix, uint8_t *pal768, int &rows, uint32_t &seq)
{
    if (!s_lock || !s_pix) return false;
    bool changed = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (seq != s_seq) {
        memcpy(pix, s_pix, size_t(W) * s_rows);
        memcpy(pal768, s_pal, sizeof(s_pal));
        rows = s_rows;
        seq = s_seq;
        changed = true;
    }
    xSemaphoreGive(s_lock);
    return changed;
}

void mouse(int x, int y, int buttons)
{
    s_mx = x;
    s_my = y;
    s_mb = buttons;
}

void key(uint8_t scancode, uint8_t ascii, bool down)
{
    if (!s_keys) return;
    const int32_t v = (int32_t(scancode) << 9) | (int32_t(ascii) << 1) | (down ? 1 : 0);
    xQueueSend(s_keys, &v, 0);
}

void audioRender(int32_t *acc, int n, int gainQ8)
{
    if (s_state == State::Running && s_oplWrites && s_oplLock && xSemaphoreTake(s_oplLock, 0) == pdTRUE) {
        const uint32_t t0 = otr_x86::cpuCycles();
        int32_t tmp[256];
        for (int done = 0; s_opl && done < n;) {
            const int k = n - done > 256 ? 256 : n - done;
            otrOplGenerate(s_opl, tmp, k);
            for (int i = 0; i < k; ++i) acc[done + i] += (tmp[i] * gainQ8) >> 9;
            done += k;
        }
        xSemaphoreGive(s_oplLock);
        s_oplCyc += otr_x86::cpuCycles() - t0;
        ++s_oplBlocks;
    }
    const uint32_t t1 = otr_x86::cpuCycles();
    if (s_state == State::Running && s_pcmRate && s_pcm) {
        // Resample to 22050 Hz; slow down slightly when the buffer runs low so a sub-real-time emulator does not gap.
        const uint32_t tail0 = s_pcmTail, head = s_pcmHead;
        int32_t avail = (int32_t)(head - tail0);
        int scale = avail * 256 / 1200;
        scale = scale < 128 ? 128 : (scale > 288 ? 288 : scale);
        const uint32_t step = (uint32_t)(((uint64_t)s_pcmRate << 16) / 22050) * scale / 256;
        uint32_t tail = tail0;
        for (int i = 0; i < n; ++i) {
            if (head - tail == 0) break;
            acc[i] += (s_pcmLast * gainQ8) >> 9;
            s_pcmFrac += step;
            while (s_pcmFrac >= 0x10000 && head != tail) {
                s_pcmFrac -= 0x10000;
                s_pcmLast = s_pcm[tail % kPcmRing];
                tail = tail + 1;
            }
        }
        s_pcmTail = tail;
        s_pcmCyc += otr_x86::cpuCycles() - t1;
    }
    const uint32_t hz = s_hz;
    if (s_state != State::Running || hz == 0) {
        s_phase = 0;
        return;
    }
    const uint32_t step = uint32_t((uint64_t(hz) << 16) / 22050);   // phase in 16.16 cycles
    const int amp = (4000 * gainQ8) >> 8;
    for (int i = 0; i < n; ++i) {
        s_phase += step;
        acc[i] += (s_phase & 0x8000) ? amp : -amp;
    }
}

int mips10() { return s_mips10; }

void perfNote(const char *line) { perfWrite(line); }

}  // namespace OtrTim
