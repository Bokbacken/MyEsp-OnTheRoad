#include "otr_tim.h"

#include <cstdio>
#include <cstring>
#include <new>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "otr_dos.h"

namespace {
const char *TAG = "tim";

char s_dir[200];
char s_exe[40];
char s_msg[300];
volatile OtrTim::State s_state = OtrTim::State::Idle;
volatile bool s_stopReq = false;
TaskHandle_t s_task = nullptr;
SemaphoreHandle_t s_lock = nullptr;
QueueHandle_t s_keys = nullptr;
uint8_t *s_mem = nullptr;    // DOS memory + VGA planes
uint8_t *s_work = nullptr;   // frame being rendered by the task
uint8_t *s_pix = nullptr;    // published frame
uint8_t s_pal[768];
int s_rows = 400;
uint32_t s_seq = 0;
volatile int s_mx = 0, s_my = 0, s_mb = 0;
volatile uint32_t s_hz = 0;
volatile int s_mips10 = 0;
uint32_t s_phase = 0;

void logLine(void *, const char *line) { ESP_LOGI(TAG, "%s", line); }
void speaker(void *, uint32_t hz) { s_hz = hz; }

// Prints where the emulated program spends its time: the 4 KB pages (of the 1 MB DOS memory) hit most often.
void logHeat(otr_x86::Cpu &cpu)
{
    static const char *const kName[3] = {"code", "stack", "data"};
    for (int k = 0; k < 3; ++k) {
        uint32_t *h = cpu.heat[k];
        uint64_t total = 0;
        for (int i = 0; i < 256; ++i) total += h[i];
        if (!total) continue;
        char line[160];
        int len = snprintf(line, sizeof(line), "heat %s n=%u:", kName[k], (unsigned)total);
        uint64_t cum = 0;
        int pages = 0, p90 = 0, p32 = 0;
        uint32_t tmp[256];
        memcpy(tmp, h, sizeof(tmp));
        for (int r = 0; r < 256; ++r) {
            int best = 0;
            for (int i = 1; i < 256; ++i) if (tmp[i] > tmp[best]) best = i;
            if (!tmp[best]) break;
            cum += tmp[best];
            ++pages;
            if (r < 5 && len < int(sizeof(line)) - 24)
                len += snprintf(line + len, sizeof(line) - len, " %05X=%d%%", (unsigned)best << 12, int(tmp[best] * 100ull / total));
            if (!p90 && cum * 100 >= total * 90) p90 = pages;
            if (pages == 32) p32 = int(cum * 100 / total);
            tmp[best] = 0;
        }
        snprintf(line + len, sizeof(line) - len, " | 90%% in %d pages, top32=%d%%", p90, p32);
        ESP_LOGI(TAG, "%s", line);
        memset(h, 0, 256 * sizeof(uint32_t));
    }
}

void publish(otr_dos::Dos &dos)
{
    int rows;
    if (dos.planar()) {
        dos.renderPlanar(s_work, OtrTim::W);
        rows = dos.height();
    } else if (dos.videoMode == 0x13) {
        const uint8_t *v = dos.vram();
        for (int y = 0; y < 200; ++y) {
            uint8_t *d = s_work + size_t(y) * OtrTim::W;
            for (int x = 0; x < 320; ++x) d[2 * x] = d[2 * x + 1] = v[y * 320 + x];
        }
        rows = 200;
    } else {
        return;   // text and CGA modes are not shown
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(s_pix, s_work, size_t(OtrTim::W) * rows);
    for (int i = 0; i < 256; ++i) {
        for (int c = 0; c < 3; ++c) {
            const uint8_t v = dos.pal[i][c] & 0x3F;   // 6-bit DAC to 8-bit
            s_pal[i * 3 + c] = uint8_t((v << 2) | (v >> 4));
        }
    }
    s_rows = rows;
    ++s_seq;
    xSemaphoreGive(s_lock);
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
    dos->logCb = logLine;
    dos->speakerCb = speaker;
    dos->init(s_mem, s_dir);
    // Hottest 4 KB pages from the 0.30.63 heat map, mirrored in internal RAM (A/B-switched below to measure the gain).
    static const uint8_t kHot[] = {0x3E, 0x21, 0x43, 0x32, 0x33, 0x0B, 0x0C, 0x44, 0x42, 0x22, 0x01, 0x0D, 0x1D, 0x0E, 0x34, 0x35, 0x37, 0x39, 0x3A, 0x06, 0x07, 0x1F, 0x23, 0x31};
    int shPages = 0;
    for (uint8_t pg : kHot) {
        if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < 90 * 1024) break;
        uint8_t *b = static_cast<uint8_t *>(heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if (!b) break;
        dos->cpu.shBuf[pg] = b;
        ++shPages;
    }
    ESP_LOGI(TAG, "internal RAM page mirrors: %d x 4 KB, %u KB internal free", shPages, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    int shTick = 0;
    dos->ips = 1500000;   // emulated clock the device can sustain, so game timers run in real time
    if (!dos->load(s_exe, "")) {
        snprintf(s_msg, sizeof(s_msg), "cannot load %s", s_exe);
        s_state = OtrTim::State::Failed;
    } else {
        const int64_t t0 = esp_timer_get_time();
        int64_t lastFrame = t0, lastStat = t0;
        uint64_t statBase = 0;
        int lastMouse = -1, lastMx = -1, lastMy = -1;
        uint32_t lastGen = ~0u;
        int64_t frameGap = 100000, pubUs = 0; uint32_t pubCnt = 0, gaBase = 0, rdBase = 0; int heatTick = 0;
        while (!s_stopReq) {
            int32_t ev;
            while (s_keys && xQueueReceive(s_keys, &ev, 0) == pdTRUE) dos->key(uint8_t(ev >> 9), uint8_t(ev >> 1), ev & 1);
            if (s_mb != lastMouse || s_mx != lastMx || s_my != lastMy) {
                lastMouse = s_mb;
                lastMx = s_mx;
                lastMy = s_my;
                dos->mouse(lastMx, lastMy, lastMouse);
            }
            if (!dos->run(20000)) break;
            const int64_t now = esp_timer_get_time();
            // Never run faster than the emulated clock; a slower device simply runs below real time.
            const int64_t ahead = int64_t(dos->instrCount * 1000000 / dos->ips) - (now - t0);
            if (ahead > 2000) vTaskDelay(pdMS_TO_TICKS(ahead / 1000));
            if (now - lastFrame >= frameGap) {
                const uint32_t gen = dos->vgaGen;
                if (gen != lastGen || now - lastFrame >= 500000 || !dos->planar()) {
                    lastGen = gen;
                    publish(*dos);
                    const int64_t cost = esp_timer_get_time() - now;
                    pubUs += cost; ++pubCnt;
                    // Keep frame work below ~1/4 of the time so the CPU core gets the rest.
                    frameGap = cost * 4 > 100000 ? cost * 4 : 100000;
                    if (frameGap > 500000) frameGap = 500000;
                }
                lastFrame = now;
                vTaskDelay(1);   // keep the idle task and watchdog fed
            }
            if (now - lastStat >= 1000000) {
                s_mips10 = int((dos->instrCount - statBase) * 10 / uint64_t(now - lastStat));
                ESP_LOGI(TAG, "[mirror %s] %d.%d MIPS, publish %d ms/s (%u frames), frame gap %d ms, planar wr %u/s rd %u/s", dos->cpu.shadowOn ? "on" : "off", s_mips10 / 10, s_mips10 % 10, int(pubUs / 1000), (unsigned)pubCnt, int(frameGap / 1000), (unsigned)(dos->vgaGen - gaBase), (unsigned)(dos->vgaRdCount - rdBase));
                pubUs = 0; pubCnt = 0; gaBase = dos->vgaGen; rdBase = dos->vgaRdCount;
                statBase = dos->instrCount;
                lastStat = now;
                if (shPages && ++shTick >= 30) {
                    shTick = 0;
                    dos->cpu.shadowEnable(!dos->cpu.shadowOn);
                }
                if (++heatTick >= 15) {
                    heatTick = 0;
                    logHeat(dos->cpu);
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
    for (uint8_t *b : dos->cpu.shBuf) heap_caps_free(b);
    dos->~Dos();
    heap_caps_free(dos);
    ESP_LOGI(TAG, "emulator finished");
    s_task = nullptr;
    vTaskDelete(nullptr);
}
}  // namespace

namespace OtrTim {

bool start(const char *dataDir, const char *exe)
{
    if (s_task) return false;
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_keys) s_keys = xQueueCreate(32, sizeof(int32_t));
    if (!s_mem) s_mem = static_cast<uint8_t *>(heap_caps_malloc(otr_dos::Dos::kTotalSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_pix) s_pix = static_cast<uint8_t *>(heap_caps_calloc(W * H, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_work) s_work = static_cast<uint8_t *>(heap_caps_calloc(W * H, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_mem || !s_pix || !s_work) {
        strlcpy(s_msg, "out of memory", sizeof(s_msg));
        return false;
    }
    xQueueReset(s_keys);
    memset(s_pal, 0, sizeof(s_pal));
    memset(s_pix, 0, W * H);
    s_seq = 0;
    s_rows = 400;
    s_msg[0] = 0;
    s_stopReq = false;
    s_mx = 0;
    s_my = 0;
    s_mb = 0;
    s_hz = 0;
    s_phase = 0;
    strlcpy(s_dir, dataDir, sizeof(s_dir));
    strlcpy(s_exe, exe, sizeof(s_exe));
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
    s_task = xTaskCreateStaticPinnedToCore(taskMain, "tim", kStack / sizeof(StackType_t), nullptr, 3, stack, &tcb, 0);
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

}  // namespace OtrTim
