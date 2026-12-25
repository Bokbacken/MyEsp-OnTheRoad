#include "fw_update.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "app_web.h"
#include "app_web_files.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "sdkconfig.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fw_update_logic.h"
#include "lang.h"
#include "my_ota.h"
#include "otr_log.h"
#include "my_storage.h"
#include "my_sys.h"
#include "my_theme.h"
#include "my_time.h"
#include "my_wifi.h"
#include "esp_timer.h"

namespace FwUpdate {

static const char *TAG = "fwupd";

#if defined(CONFIG_OTR_HW_PROFILE_P4_43)
static const char *const BOARD = "P4_43";
#else
static const char *const BOARD = nullptr;   // Boards without a published release asset
#endif

enum class Phase : uint8_t { IDLE, CHECKING, AVAILABLE, INSTALLING, DONE };
enum class Check : uint8_t { FAILED, UP_TO_DATE, NEWER };
enum class Result : uint8_t { NONE, CHECKING, UP_TO_DATE, AVAILABLE, FAILED };

static volatile Result s_result = Result::NONE;
static lv_obj_t *s_status = nullptr;

static volatile Phase s_phase = Phase::IDLE;
static bool s_prompted = false;
static char s_version[16];
static char s_url[320];
static uint32_t s_size = 0;
static lv_obj_t *s_box = nullptr;

static constexpr size_t MANIFEST_MAX = 3072;
#ifdef CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC
static constexpr uint32_t MIN_INTERNAL_FREE = 12 * 1024;   // mbedTLS buffers live in PSRAM; sockets, task stack and HTTP client stay internal
#else
static constexpr uint32_t MIN_INTERNAL_FREE = 52 * 1024;   // TLS needs about 40 KB of internal RAM
#endif
static constexpr size_t MIN_DMA_LARGEST = 12 * 1024;

static esp_http_client_handle_t openGet(const char *url, int &status, int &length, uint32_t offset = 0)
{
    esp_http_client_config_t config = {};
    config.url = url;
    config.timeout_ms = 15000;
    config.buffer_size = 4096;   // Release redirects carry long signed URLs
    config.buffer_size_tx = 1024;
    config.max_redirection_count = 5;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return nullptr;
    if (offset) {
        char range[32];
        snprintf(range, sizeof(range), "bytes=%lu-", (unsigned long)offset);
        esp_http_client_set_header(client, "Range", range);
    }
    // open() + fetch_headers() never follow redirects (only perform() does); GitHub answers
    // releases/latest/download and asset URLs with 302, so follow Location by hand.
    for (int hop = 0;; hop++) {
        if (esp_http_client_open(client, 0) != ESP_OK) {
            esp_http_client_cleanup(client);
            return nullptr;
        }
        length = (int)esp_http_client_fetch_headers(client);
        status = esp_http_client_get_status_code(client);
        const bool redirect = status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
        if (!redirect || hop >= 5) break;
        if (esp_http_client_set_redirection(client) != ESP_OK) break;
        esp_http_client_close(client);
    }
    return client;
}

static void closeGet(esp_http_client_handle_t client)
{
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
}

static void logHeap(const char *when)
{
    ESP_LOGI(TAG, "heap %s: internal free %u largest %u, DMA largest %u, PSRAM free %u", when,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

static Check checkManifestImpl()
{
    int status = 0, length = 0;
    logHeap("before manifest request");
    esp_http_client_handle_t client = openGet(FwUpdateLogic::MANIFEST_URL, status, length);
    if (!client) {
        ESP_LOGW(TAG, "manifest request failed");
        logHeap("after failed request");
        return Check::FAILED;
    }
    char *buf = (char *)malloc(MANIFEST_MAX);
    int total = 0;
    if (buf && status == 200) {
        for (;;) {
            const int got = esp_http_client_read(client, buf + total, (int)MANIFEST_MAX - 1 - total);
            if (got <= 0) break;
            total += got;
            if (total >= (int)MANIFEST_MAX - 1) break;
        }
    } else {
        ESP_LOGI(TAG, "no manifest (HTTP %d)", status);
    }
    closeGet(client);
    bool newer = false;
    if (buf && total > 0) {
        buf[total] = 0;
        cJSON *root = cJSON_Parse(buf);
        const cJSON *schema = root ? cJSON_GetObjectItem(root, "schema") : nullptr;
        const cJSON *version = root ? cJSON_GetObjectItem(root, "version") : nullptr;
        const cJSON *boards = root ? cJSON_GetObjectItem(root, "boards") : nullptr;
        const cJSON *entry = boards ? cJSON_GetObjectItem(boards, BOARD) : nullptr;
        const cJSON *url = entry ? cJSON_GetObjectItem(entry, "url") : nullptr;
        const cJSON *size = entry ? cJSON_GetObjectItem(entry, "size") : nullptr;
        if (cJSON_IsNumber(schema) && schema->valueint == 1 && cJSON_IsString(version) && cJSON_IsString(url) &&
            cJSON_IsNumber(size) && size->valuedouble > 0 && size->valuedouble <= (double)MyOta::slotSize() &&
            FwUpdateLogic::trustedAssetUrl(url->valuestring) && strlen(version->valuestring) < sizeof(s_version)) {
            ESP_LOGI(TAG, "latest release %s, running %s", version->valuestring, FW_VERSION);
            if (FwUpdateLogic::isNewer(version->valuestring, FW_VERSION)) {
                snprintf(s_version, sizeof(s_version), "%s", version->valuestring);
                snprintf(s_url, sizeof(s_url), "%s", url->valuestring);
                s_size = (uint32_t)size->valuedouble;
                newer = true;
            }
        } else {
            ESP_LOGW(TAG, "manifest rejected");
        }
        cJSON_Delete(root);
    }
    const bool answered = buf && total > 0 && status == 200;
    free(buf);
    if (newer) return Check::NEWER;
    return answered ? Check::UP_TO_DATE : Check::FAILED;
}

// TLS makes many small allocations; below ALWAYSINTERNAL they would drain the internal DMA RAM the C6 SDIO link needs.
struct PsramMalloc {
    PsramMalloc() { heap_caps_malloc_extmem_enable(0); }
    ~PsramMalloc() { heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL); }
};

static Check checkManifest()
{
    PsramMalloc psram;
    otr_log_sd_hold(true);
    const Check r = checkManifestImpl();
    logHeap("after manifest check");
    otr_log_sd_hold(false);
    return r;
}

// A scheduled check runs at most once per interval; the time of the last answer is kept in NVS (fw_last).
static constexpr uint32_t INTERVAL_S[] = {0, 24u * 3600u, 7u * 24u * 3600u, 30u * 24u * 3600u};

static void markChecked()
{
    const time_t now = MyTime::now();
    if (now <= 0) return;
    MyNvs::Handle p(CFG_NVS_NS, false);
    p.setU32("fw_last", (uint32_t)now);
    p.commit();
}

static bool checkDue(uint8_t interval)
{
    if (interval == 0 || interval > 3) return false;
    const time_t now = MyTime::now();
    if (now <= 0) return false;
    MyNvs::Handle p(CFG_NVS_NS, true);
    const uint32_t last = p.getU32("fw_last", 0);
    return last == 0 || (uint32_t)now < last || (uint32_t)now - last >= INTERVAL_S[interval];
}

// After a scheduled check that found nothing, restart so the TLS/HTTP heap fragmentation is gone for the rest of the
// session. Only early after boot and only while nobody is touching the screen.
static void restartIfIdle()
{
    while (esp_timer_get_time() < 600LL * 1000000LL) {
        if (s_phase != Phase::IDLE || MyOta::busy() || AppWebFiles::busy()) return;
        if (lv_display_get_inactive_time(nullptr) >= 15000) {
            ESP_LOGI(TAG, "scheduled check done, restarting to reclaim internal RAM");
            MySys::delayMs(500);
            esp_restart();
        }
        MySys::delayMs(5000);
    }
}

static void checkTask(void *)
{
    while (!MyWifi::connected()) MySys::delayMs(2000);
    for (int i = 0; i < 90 && !MyTime::certain(); i++) MySys::delayMs(2000);   // The schedule needs a real clock
    if (!checkDue(Config::get().autoUpdateInterval)) {
        ESP_LOGI(TAG, "scheduled check not due");
        vTaskDelete(nullptr);
        return;
    }
    MySys::delayMs(20000);   // Let the boot settle (clock, web server) before opening a TLS connection
    for (int attempt = 0; attempt < 3 && s_phase == Phase::IDLE; attempt++) {
        const size_t freeInternal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        const size_t dmaLargest = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        // The TLS connect fragments the DMA RAM the C6 SDIO link needs; skip the check when it is already scarce
        if (MyOta::busy() || AppWebFiles::busy() || freeInternal < MIN_INTERNAL_FREE || dmaLargest < MIN_DMA_LARGEST ||
            !MyWifi::connected()) {
            ESP_LOGI(TAG, "check postponed (attempt %d): ota busy %d, internal free %u B (need %u), largest %u B",
                     attempt + 1, MyOta::busy() ? 1 : 0, (unsigned)freeInternal, (unsigned)MIN_INTERNAL_FREE,
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
            MySys::delayMs(60000);
            continue;
        }
        s_phase = Phase::CHECKING;
        s_result = Result::CHECKING;
        const Check r = checkManifest();
        s_phase = r == Check::NEWER ? Phase::AVAILABLE : Phase::IDLE;
        s_result = r == Check::NEWER ? Result::AVAILABLE : r == Check::UP_TO_DATE ? Result::UP_TO_DATE : Result::FAILED;
        if (r != Check::FAILED) {   // A real answer ends this run; failures retry
            markChecked();
            if (r == Check::UP_TO_DATE) restartIfIdle();
            break;
        }
        MySys::delayMs(30000);
    }
    if (s_result == Result::CHECKING) s_result = Result::FAILED;
    vTaskDelete(nullptr);
}

static void manualTask(void *)
{
    logHeap("manual check");
    const Check r = checkManifest();
    s_phase = r == Check::NEWER ? Phase::AVAILABLE : Phase::IDLE;
    s_result = r == Check::NEWER ? Result::AVAILABLE : r == Check::UP_TO_DATE ? Result::UP_TO_DATE : Result::FAILED;
    if (r != Check::FAILED) markChecked();
    vTaskDelete(nullptr);
}

static void installTask(void *)
{
    // A weak link can drop the connection mid-download; reconnect and resume with a Range request.
    constexpr int MAX_RETRIES = 6;
    PsramMalloc psram;
    uint8_t *buf = (uint8_t *)malloc(4096);
    uint32_t written = 0;
    otr_log_sd_hold(true);   // SD and the C6 share the SDMMC controller
    bool ok = false, begun = false, fatal = false;
    for (int retries = 0; buf && !fatal && !ok; retries++) {
        if (retries > MAX_RETRIES) break;
        if (retries) {
            ESP_LOGW(TAG, "download interrupted at %lu of %lu B, retry %d", (unsigned long)written,
                     (unsigned long)s_size, retries);
            MySys::delayMs(5000);
        }
        MyOta::touch();
        logHeap("before download attempt");
        int status = 0, length = 0;
        esp_http_client_handle_t client = openGet(s_url, status, length, written);
        if (!client || status != (written ? 206 : 200)) {
            ESP_LOGW(TAG, "download failed (HTTP %d)", status);
            if (client) closeGet(client);
            continue;
        }
        if (!begun) {
            begun = MyOta::begin(s_size);
            if (!begun) {
                closeGet(client);
                break;
            }
        }
        bool complete = false;
        uint32_t nextLog = (written / 524288 + 1) * 524288;
        for (;;) {
            const int got = esp_http_client_read(client, (char *)buf, 4096);
            if (got > 0) {
                if (!MyOta::write(buf, (size_t)got)) { fatal = true; break; }
                written += (uint32_t)got;
                if (written >= nextLog) {
                    ESP_LOGI(TAG, "downloaded %lu of %lu B", (unsigned long)written, (unsigned long)s_size);
                    nextLog += 524288;
                }
                continue;
            }
            complete = got == 0 && esp_http_client_is_complete_data_received(client);
            break;
        }
        closeGet(client);
        if (complete) ok = written == s_size;
        if (complete && !ok) break;   // Wrong length: retrying cannot fix it
    }
    free(buf);
    otr_log_sd_hold(false);
    if (ok) ok = MyOta::end();
    else if (MyOta::busy()) MyOta::abort("Nedladdningen avbröts");
    if (ok) {
        MySys::delayMs(1000);
        AppWeb::prepareRestart();
        esp_restart();
    }
    s_phase = Phase::IDLE;   // The overlay shows MyOta's error; the running firmware is untouched
    vTaskDelete(nullptr);
}
static void closeBox()
{
    if (s_box) lv_msgbox_close(s_box);
    s_box = nullptr;
}

static void showPrompt()
{
    s_box = lv_msgbox_create(nullptr);
    lv_msgbox_add_title(s_box, tr(Str::FW_UPDATE_TITLE));
    char text[200];
    snprintf(text, sizeof(text), tr(Str::FW_UPDATE_PROMPT), s_version, FW_VERSION);
    lv_msgbox_add_text(s_box, text);
    lv_obj_t *install = lv_msgbox_add_footer_button(s_box, tr(Str::FW_UPDATE_INSTALL));
    lv_obj_t *later = lv_msgbox_add_footer_button(s_box, tr(Str::FW_UPDATE_LATER));
    Theme::msgboxFonts(s_box);
    lv_obj_add_event_cb(install, [](lv_event_t *) {
        closeBox();
        s_phase = Phase::INSTALLING;
        if (xTaskCreate(installTask, "fwinstall", 8192, nullptr, 3, nullptr) != pdPASS) s_phase = Phase::IDLE;
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(later, [](lv_event_t *) {
        closeBox();
        s_phase = Phase::DONE;
    }, LV_EVENT_CLICKED, nullptr);
}

static void promptTick(lv_timer_t *)
{
    if (s_status) {
        char text[96];
        switch (s_result) {
        case Result::CHECKING: snprintf(text, sizeof(text), "%s", tr(Str::FW_CHECKING)); break;
        case Result::UP_TO_DATE: snprintf(text, sizeof(text), "%s (%s)", tr(Str::FW_UP_TO_DATE), FW_VERSION); break;
        case Result::AVAILABLE: snprintf(text, sizeof(text), tr(Str::FW_UPDATE_PROMPT), s_version, FW_VERSION); break;
        case Result::FAILED: snprintf(text, sizeof(text), "%s", tr(Str::FW_CHECK_FAILED)); break;
        default: text[0] = 0;
        }
        lv_label_set_text(s_status, text);
    }
    if (s_phase == Phase::AVAILABLE && !s_prompted && !s_box && !MyOta::busy()) {
        s_prompted = true;
        showPrompt();
    }
}

static bool s_timer = false;

bool supported() { return BOARD != nullptr; }

bool busy() { return s_phase == Phase::CHECKING || s_phase == Phase::INSTALLING; }

bool checkNow()
{
    if (!BOARD || (s_phase != Phase::IDLE && s_phase != Phase::DONE) || MyOta::busy() || !MyWifi::connected()) return false;
    s_phase = Phase::CHECKING;
    s_result = Result::CHECKING;
    s_prompted = false;
    if (xTaskCreate(manualTask, "fwmanual", 8192, nullptr, 1, nullptr) != pdPASS) {
        s_phase = Phase::IDLE;
        s_result = Result::FAILED;
        return false;
    }
    return true;
}

void bindStatus(lv_obj_t *label)
{
    s_status = label;
    lv_obj_add_event_cb(label, [](lv_event_t *) { s_status = nullptr; }, LV_EVENT_DELETE, nullptr);
}

void begin()
{
    if (!BOARD) return;
    if (!s_timer) {
        s_timer = true;
        lv_timer_create(promptTick, 1500, nullptr);
    }
    if (Config::get().autoUpdateInterval == 0) return;
    xTaskCreate(checkTask, "fwcheck", 8192, nullptr, 1, nullptr);
}

}  // namespace FwUpdate
