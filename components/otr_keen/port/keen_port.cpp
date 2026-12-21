#include "otr_keen.h"

#include <cstdio>
#include <cstring>

extern "C" {
#include "SDL.h"
int KeenMain(int argc, char *argv[]);
extern int otrKeenEpisode;
void otrKeenRunAudio(Uint8 *stream, int len);
int otrKeenAudioFreq(void);
}

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace {
const char *TAG = "keen";

char s_dir[200];
char s_msg[300];
volatile OtrKeen::State s_state = OtrKeen::State::Idle;
volatile bool s_stopReq = false;
TaskHandle_t s_task = nullptr;
SemaphoreHandle_t s_lock = nullptr;
QueueHandle_t s_keys = nullptr;
uint8_t *s_pix = nullptr;
uint8_t s_pal[768];
uint32_t s_seq = 0;

void taskMain(void *)
{
    static char arg0[] = "keen";
    char *argv[] = {arg0, nullptr};
    KeenMain(1, argv);
    if (s_state == OtrKeen::State::Running) s_state = OtrKeen::State::Ended;
    ESP_LOGI(TAG, "engine finished");
    s_task = nullptr;
    vTaskDelete(nullptr);
}
}  // namespace

extern "C" {

const char *otrKeenBaseDir(void) { return s_dir; }

void otrKeenLog(int level, const char *msg)
{
    if (level > 0) {
        ESP_LOGW(TAG, "%s", msg);
        return;
    }
    // Engine chatter is trimmed of its trailing newline and logged at info level so SD/serial logs show why a load failed.
    ESP_LOGI(TAG, "%s", msg);
}

void otrKeenMessage(const char *msg)
{
    strlcpy(s_msg, msg ? msg : "", sizeof(s_msg));
    ESP_LOGW(TAG, "%s", s_msg);
}

// Called by the engine from its render path; it is also the cooperative stop point.
void otrKeenPublishFrame(const uint8_t *pixels, int pitch, int w, int h, const SDL_Color *palette)
{
    if (!s_pix || w < OtrKeen::W || h < OtrKeen::H) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int y = 0; y < OtrKeen::H; ++y) memcpy(s_pix + y * OtrKeen::W, pixels + (size_t)y * pitch, OtrKeen::W);
    for (int i = 0; i < 256; ++i) {
        s_pal[i * 3] = palette[i].r;
        s_pal[i * 3 + 1] = palette[i].g;
        s_pal[i * 3 + 2] = palette[i].b;
    }
    ++s_seq;
    xSemaphoreGive(s_lock);
}

int otrKeenPollKey(int *sym, int *down)
{
    if (s_stopReq) {
        *sym = 0;
        *down = 1;
        return -1;   // translated to SDL_QUIT by the shim
    }
    int32_t v;
    if (!s_keys || xQueueReceive(s_keys, &v, 0) != pdTRUE) return 0;
    *sym = v >> 1;
    *down = v & 1;
    return 1;
}

void platform_msgbox(const char *message) { otrKeenMessage(message); }

int LoadDirectoryListing(char *path)
{
    (void)path;
    return 0;
}
const char *GetFileAtIndex(int fno)
{
    (void)fno;
    return "";
}
char GetIsDirectory(int fno)
{
    (void)fno;
    return 0;
}
void FreeDirectoryListing(void) {}
}

namespace OtrKeen {

bool start(const char *dataDir, int episode)
{
    if (s_task) return false;
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_keys) s_keys = xQueueCreate(32, sizeof(int32_t));
    if (!s_pix) s_pix = (uint8_t *)heap_caps_calloc(W * H, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_pix) return false;
    xQueueReset(s_keys);
    memset(s_pal, 0, sizeof(s_pal));
    memset(s_pix, 0, W * H);
    s_seq = 0;
    s_msg[0] = 0;
    s_stopReq = false;
    strlcpy(s_dir, dataDir, sizeof(s_dir));
    otrKeenEpisode = episode;
    s_state = State::Running;
    // Large stack in PSRAM: the legacy engine keeps sizeable locals.
    static StaticTask_t tcb;
    static StackType_t *stack = nullptr;
    constexpr size_t kStack = 64 * 1024;
    if (!stack) stack = (StackType_t *)heap_caps_malloc(kStack, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!stack) {
        s_state = State::Failed;
        return false;
    }
    s_task = xTaskCreateStaticPinnedToCore(taskMain, "keen", kStack / sizeof(StackType_t), nullptr, 3, stack, &tcb, 0);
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

bool copyFrame(uint8_t *pix, uint8_t *pal768, uint32_t &seq)
{
    if (!s_lock || !s_pix) return false;
    bool changed = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (seq != s_seq) {
        memcpy(pix, s_pix, W * H);
        memcpy(pal768, s_pal, sizeof(s_pal));
        seq = s_seq;
        changed = true;
    }
    xSemaphoreGive(s_lock);
    return changed;
}

void key(int sym, bool down)
{
    if (!s_keys) return;
    int32_t v = (sym << 1) | (down ? 1 : 0);
    xQueueSend(s_keys, &v, 0);
}

void audioRender(int32_t *acc, int n, int gainQ8)
{
    if (s_state != State::Running || !otrKeenAudioFreq()) return;
    // The engine synthesises at 44.1 kHz; average pairs down to the mixer's 22.05 kHz.
    static uint8_t buf[2048];
    while (n > 0) {
        int chunk = n > 1024 ? 1024 : n;
        otrKeenRunAudio(buf, chunk * 2);
        for (int i = 0; i < chunk; ++i) {
            int s = ((int)buf[2 * i] + (int)buf[2 * i + 1]) - 256;   // -256..254 = two samples around 128
            acc[i] += (s * 192 * gainQ8) >> 8;
        }
        acc += chunk;
        n -= chunk;
    }
}

}  // namespace OtrKeen
