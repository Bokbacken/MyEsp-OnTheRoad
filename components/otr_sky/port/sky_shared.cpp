// FreeRTOS/ESP-IDF side of the Sky port: task lifecycle, the mutex-protected frame handed to the UI and
// the pointer input handed to the engine. ScummVM headers are deliberately not included here.
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "otr_sky.h"
#include "sky_port.h"

namespace OtrSkyPort {
volatile bool g_quit = false;
}

namespace {

constexpr const char *TAG = "sky";
constexpr uint32_t TASK_STACK = 20480;

SemaphoreHandle_t s_lock = nullptr;
uint8_t *s_pixels = nullptr;
uint8_t *s_palette = nullptr;
uint32_t s_seq = 0;
OtrSkyPort::Input s_in;
volatile int s_held = 0;
volatile int s_skipLines = 0;
constexpr int KEYQ = 16;
volatile int s_keyQ[KEYQ];
volatile int s_keyHead = 0, s_keyTail = 0;
uint32_t s_keyLastMs = 0;
volatile bool s_fast = false;
volatile int s_sfxVol = 100;
volatile int s_speechVol = 100;
volatile int s_musicVol = 70;
volatile bool s_subs = true;
volatile bool s_paused = false;
OtrSky::Cursor s_cur;
uint32_t s_curSeq = 0;
char s_dir[112] = "";
char s_saveDir[120] = "";
volatile int s_reqKind = 0;
volatile int s_reqSlot = 0;
volatile int s_result = 0;
char s_reason[96] = "";
volatile OtrSky::State s_state = OtrSky::State::Idle;
volatile bool s_taskDone = true;
void (*s_runner)() = nullptr;

// The engine makes thousands of small malloc()/new calls. By default allocations up to
// CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL bytes land in internal RAM and drained the DMA-capable memory the SD and
// Wi-Fi coprocessor transports need (sdmmc allocate_dma_buf failures, lost C6 link). While the engine runs,
// all malloc() goes to PSRAM first.
void enginePsramFirst(bool on)
{
    heap_caps_malloc_extmem_enable(on ? 0 : CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
}

void setReason(const char *why)
{
    snprintf(s_reason, sizeof(s_reason), "%s", why ? why : "");
}

bool fileThere(const char *name)
{
    char path[160];
    snprintf(path, sizeof(path), "%s/%s", s_dir, name);
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != nullptr;
}

void taskMain(void *)
{
    if (s_runner) s_runner();
    else OtrSkyPort::runEngine();
    enginePsramFirst(false);
    if (s_state == OtrSky::State::Loading || s_state == OtrSky::State::Running) s_state = OtrSky::State::Ended;
    s_taskDone = true;
    vTaskDelete(nullptr);
}

}  // namespace

namespace OtrSkyPort {

bool sharedInit()
{
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return false;
    if (!s_pixels)
        s_pixels = static_cast<uint8_t *>(heap_caps_calloc(OtrSky::PIXELS, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_pixels) s_pixels = static_cast<uint8_t *>(heap_caps_calloc(OtrSky::PIXELS, 1, MALLOC_CAP_8BIT));
    if (!s_palette) s_palette = static_cast<uint8_t *>(heap_caps_calloc(768, 1, MALLOC_CAP_8BIT));
    return s_pixels && s_palette;
}

void sharedFree()
{
    heap_caps_free(s_pixels);
    heap_caps_free(s_palette);
    s_pixels = s_palette = nullptr;
}

void setBaseDir(const char *dir) { snprintf(s_dir, sizeof(s_dir), "%s", dir ? dir : ""); }
const char *baseDir() { return s_dir; }

void publish(const uint8_t *pixels, const uint8_t *palette)
{
    if (!s_lock || !s_pixels) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(s_pixels, pixels, OtrSky::PIXELS);
    memcpy(s_palette, palette, 768);
    ++s_seq;
    xSemaphoreGive(s_lock);
}

void resetShared()
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memset(s_pixels, 0, OtrSky::PIXELS);
    memset(s_palette, 0, 768);
    s_seq = 0;
    s_in = Input();
    s_in.x = OtrSky::WIDTH / 2;
    s_in.y = OtrSky::HEIGHT / 2;
    xSemaphoreGive(s_lock);
    s_held = 0;
    s_skipLines = 0;
    s_keyHead = s_keyTail = 0;
    s_fast = false;
    s_paused = false;
    s_reqKind = 0;
    s_result = 0;
}

bool slotFile(int slot, char *out, size_t cap)
{
    if (!s_saveDir[0] || slot < 0 || slot > OtrSky::SAVE_SLOTS) return false;
    if (slot == 0) snprintf(out, cap, "%s/auto.sav", s_saveDir);
    else snprintf(out, cap, "%s/slot%d.sav", s_saveDir, slot);
    return true;
}

const char *saveDir() { return s_saveDir; }

bool takeRequest(int &kind, int &slot)
{
    if (!s_reqKind) return false;
    kind = s_reqKind;
    slot = s_reqSlot;
    s_reqKind = 0;
    return true;
}

void finishRequest(int result) { s_result = result; }

int takeKey()
{
    if (s_keyHead == s_keyTail) return 0;
    const uint32_t now = nowMs();
    if (now - s_keyLastMs < 120) return 0;
    s_keyLastMs = now;
    const int k = s_keyQ[s_keyTail];
    s_keyTail = (s_keyTail + 1) % KEYQ;
    return k;
}

bool takeSkipLine()
{
    const bool pending = s_skipLines != 0;
    s_skipLines = 0;
    return pending;
}

bool fastMode() { return s_fast; }
int sfxVolume() { return s_sfxVol; }
int speechVolume() { return s_speechVol; }
int musicVolume() { return s_musicVol; }
bool subtitles() { return s_subs; }
bool paused() { return s_paused; }

void publishCursor(const uint8_t *px, int w, int h, int hotX, int hotY, uint8_t key)
{
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!px || w > OtrSky::CURSOR_MAX || h > OtrSky::CURSOR_MAX) {
        s_cur.w = s_cur.h = 0;
    } else {
        s_cur.w = w;
        s_cur.h = h;
        s_cur.hotX = hotX;
        s_cur.hotY = hotY;
        s_cur.key = key;
        for (int y = 0; y < h; ++y) memcpy(&s_cur.px[y * OtrSky::CURSOR_MAX], px + y * w, w);
    }
    ++s_curSeq;
    xSemaphoreGive(s_lock);
}

void setCursorVisible(bool visible)
{
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cur.visible = visible;
    ++s_curSeq;
    xSemaphoreGive(s_lock);
}

void takeInput(Input &out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    out = s_in;
    // One click per engine tick; the rest stay queued.
    out.clickCount = s_in.clickCount > 0 ? 1 : 0;
    if (s_in.clickCount > 0) {
        for (int i = 1; i < s_in.clickCount; ++i) s_in.clicks[i - 1] = s_in.clicks[i];
        --s_in.clickCount;
    }
    xSemaphoreGive(s_lock);
}

void failTask(const char *why)
{
    setReason(why);
    ESP_LOGE(TAG, "engine stopped: %s", s_reason);
    s_state = OtrSky::State::Failed;
    s_taskDone = true;
    enginePsramFirst(false);
    vTaskDelete(nullptr);
    for (;;) vTaskDelay(portMAX_DELAY);
}

int buttonState() { return s_held; }
uint32_t nowMs() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

void sleepMs(uint32_t ms)
{
    if (ms == 0) {
        taskYIELD();
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(ms) ? pdMS_TO_TICKS(ms) : 1);
}

void logLine(int level, const char *text)
{
    if (level >= 2) ESP_LOGE(TAG, "%s", text);
    else if (level == 1) ESP_LOGW(TAG, "%s", text);
    else ESP_LOGI(TAG, "%s", text);
}

void markRunning()
{
    if (s_state == OtrSky::State::Loading) s_state = OtrSky::State::Running;
}

}  // namespace OtrSkyPort

namespace OtrSky {

bool startEngine(const char *dataDir, EngineRunner runner, const char *const *required)
{
    if (!s_taskDone) {
        setReason("busy");
        return false;
    }
    OtrSkyPort::setBaseDir(dataDir);
    setReason("");
    s_runner = runner;
    const char *missing = nullptr;
    for (; required && *required; ++required) {
        if (!fileThere(*required)) {
            missing = *required;
            break;
        }
    }
    if (missing) {
        snprintf(s_reason, sizeof(s_reason), "missing %s", missing);
        s_state = State::Failed;
        return false;
    }
    if (!OtrSkyPort::sharedInit()) {
        setReason("out of memory");
        s_state = State::Failed;
        return false;
    }
    OtrSkyPort::resetShared();
    OtrSkyPort::g_quit = false;
    s_state = State::Loading;
    s_taskDone = false;
    enginePsramFirst(true);
    if (xTaskCreatePinnedToCore(taskMain, "sky", TASK_STACK, nullptr, 3, nullptr, 0) != pdPASS) {
        enginePsramFirst(false);
        s_taskDone = true;
        s_state = State::Failed;
        setReason("cannot start task");
        return false;
    }
    return true;
}

bool start(const char *dataDir)
{
    static const char *const files[] = {"sky.dsk", "sky.dnr", "sky.cpt", nullptr};
    return startEngine(dataDir, nullptr, files);
}

void stop()
{
    OtrSkyPort::g_quit = true;
    for (int i = 0; i < 150 && !s_taskDone; ++i) vTaskDelay(pdMS_TO_TICKS(20));
    if (!s_taskDone) ESP_LOGW(TAG, "engine did not stop in time");
    else if (s_state != State::Failed) s_state = State::Idle;
}

State state() { return s_state; }
const char *failReason() { return s_reason; }

bool copyFrame(uint8_t *pixels, uint8_t *palette, uint32_t *seq)
{
    if (!s_lock || !s_pixels || *seq == s_seq) return false;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    memcpy(pixels, s_pixels, PIXELS);
    memcpy(palette, s_palette, 768);
    *seq = s_seq;
    xSemaphoreGive(s_lock);
    return true;
}

void skipLine() { s_skipLines = 1; }

void pressKey(int ascii)
{
    const int next = (s_keyHead + 1) % KEYQ;
    if (next == s_keyTail) return;
    s_keyQ[s_keyHead] = ascii;
    s_keyHead = next;
}

void setSaveDir(const char *dir) { snprintf(s_saveDir, sizeof(s_saveDir), "%s", dir ? dir : ""); }

bool slotPath(int slot, char *out, size_t cap) { return OtrSkyPort::slotFile(slot, out, cap); }

bool requestSave(int slot)
{
    if (s_reqKind || state() != State::Running || slot < 0 || slot > SAVE_SLOTS) return false;
    s_result = 0;
    s_reqSlot = slot;
    s_reqKind = 1;
    return true;
}

bool requestLoad(int slot)
{
    if (s_reqKind || state() != State::Running || slot < -1 || slot > SAVE_SLOTS) return false;
    s_result = 0;
    s_reqSlot = slot;
    s_reqKind = 2;
    return true;
}

int takeResult()
{
    const int r = s_result;
    s_result = 0;
    return r;
}
void setFast(bool on) { s_fast = on; }
void setAudio(int sfxVol, int speechVol, int musicVol, bool subtitles)
{
    s_musicVol = musicVol < 0 ? 0 : musicVol > 100 ? 100 : musicVol;
    s_sfxVol = sfxVol < 0 ? 0 : sfxVol > 100 ? 100 : sfxVol;
    s_speechVol = speechVol < 0 ? 0 : speechVol > 100 ? 100 : speechVol;
    s_subs = subtitles;
}
void setPaused(bool on) { s_paused = on; }

bool copyCursor(Cursor &out, uint32_t *seq)
{
    if (!s_lock) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool changed = *seq != s_curSeq;
    if (changed) {
        out = s_cur;
        *seq = s_curSeq;
    }
    xSemaphoreGive(s_lock);
    return changed;
}

void pointerMove(int x, int y)
{
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_in.x = x < 0 ? 0 : x >= WIDTH ? WIDTH - 1 : x;
    s_in.y = y < 0 ? 0 : y >= HEIGHT ? HEIGHT - 1 : y;
    xSemaphoreGive(s_lock);
}

void pointerClick(bool right)
{
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_in.clickCount < 4) s_in.clicks[s_in.clickCount++] = right ? 1 : 2;
    xSemaphoreGive(s_lock);
}

void pointerHold(bool down) { s_held = down ? 1 : 0; }

}  // namespace OtrSky
