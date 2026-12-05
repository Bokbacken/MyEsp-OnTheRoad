#include "my_ota.h"
#include "sdkconfig.h"
#include "my_ota_board.h"

#include <string.h>

#include "esp_app_format.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "my_log.h"
#include "my_sys.h"

namespace MyOta {

static const __attribute__((used, section(".rodata_custom_desc"), aligned(4))) BoardIdentity s_board = {
    BOARD_MAGIC,
#if defined(CONFIG_OTR_HW_PROFILE_S3_35B)
    "S3_35B"
#elif defined(CONFIG_OTR_HW_PROFILE_P4_43)
    "P4_43"
#else
    "ES3C35P"
#endif
};

static const char *TAG = "ota";
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static State s_state = {Phase::IDLE, 0, 0, ""};
static volatile uint32_t s_lastWriteMs = 0;
static esp_ota_handle_t s_handle = 0;
static const esp_partition_t *s_target = nullptr;
static constexpr uint32_t STALE_MS = 45000;
static volatile bool s_external = false;   // Progress owned by another updater (e.g. Host radio)

static void setPhase(Phase p, const char *err = nullptr)
{
    portENTER_CRITICAL(&s_mux);
    s_state.phase = p;
    if (err) {
        strncpy(s_state.error, err, sizeof(s_state.error) - 1);
        s_state.error[sizeof(s_state.error) - 1] = 0;
    }
    portEXIT_CRITICAL(&s_mux);
}

bool begin(uint32_t total)
{
    checkStale();
    if (busy()) return false;
    s_external = false;
    s_lastWriteMs = MySys::millis();
    portENTER_CRITICAL(&s_mux);
    s_state = {Phase::RUNNING, 0, total, ""};
    portEXIT_CRITICAL(&s_mux);
    s_target = esp_ota_get_next_update_partition(nullptr);
    if (!s_target) {
        setPhase(Phase::FAILED, "Ingen OTA-partition");
        return false;
    }
    if (total && total > s_target->size) {
        setPhase(Phase::FAILED, "Filen är större än app-partitionen");
        return false;
    }
    // Erase as this sequential stream advances, not the whole image before the UI can refresh.
    esp_err_t e = esp_ota_begin(s_target, OTA_WITH_SEQUENTIAL_WRITES, &s_handle);
    if (e != ESP_OK) {
        setPhase(Phase::FAILED, esp_err_to_name(e));
        ESP_LOGE(TAG, "begin failed: %s", esp_err_to_name(e));
        return false;
    }
    MyLog::event(TAG, "update started -> %s (%lu bytes expected)", s_target->label, (unsigned long)total);
    return true;
}

bool write(const uint8_t *data, size_t len)
{
    if (s_state.phase != Phase::RUNNING) return false;
    // An app image starts with 0xE9. Catches the merged image (bootloader + partitions + app).
    if (s_state.written == 0 && len > 0 && data[0] != ESP_IMAGE_HEADER_MAGIC) {
        abort("Inte en app-fil (.bin). Använd OTA-filen, inte merged.bin");
        return false;
    }
    esp_err_t e = esp_ota_write(s_handle, data, len);
    if (e != ESP_OK) {
        abort(esp_err_to_name(e));
        return false;
    }
    s_lastWriteMs = MySys::millis();
    portENTER_CRITICAL(&s_mux);
    s_state.written += len;
    portEXIT_CRITICAL(&s_mux);
    return true;
}

bool end()
{
    if (s_state.phase != Phase::RUNNING) return false;
    esp_err_t e = esp_ota_end(s_handle);
    s_handle = 0;
    if (e == ESP_OK) {
        BoardIdentity candidate{};
        constexpr size_t offset = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) +
                                  sizeof(esp_app_desc_t);
        e = esp_partition_read(s_target, offset, &candidate, sizeof(candidate));
        if (e == ESP_OK && memcmp(&candidate, &s_board, sizeof(candidate)) != 0) {
            setPhase(Phase::FAILED, "Fel kortprofil eller firmware utan kortidentifiering");
            MyLog::event(TAG, "rejected OTA: board identity does not match %s", boardName());
            return false;
        }
    }
    if (e == ESP_OK) e = esp_ota_set_boot_partition(s_target);
    if (e != ESP_OK) {
        setPhase(Phase::FAILED, e == ESP_ERR_OTA_VALIDATE_FAILED ? "Ogiltig app-fil" : esp_err_to_name(e));
        MyLog::event(TAG, "update failed: %s", esp_err_to_name(e));
        return false;
    }
    setPhase(Phase::DONE);
    MyLog::event(TAG, "update ok, %lu bytes, next boot from %s", (unsigned long)s_state.written, s_target->label);
    return true;
}

void abort(const char *why)
{
    if (s_state.phase == Phase::RUNNING && s_handle) {
        esp_ota_abort(s_handle);
        s_handle = 0;
    }
    setPhase(Phase::FAILED, why ? why : "Avbruten");
    MyLog::event(TAG, "update aborted: %s", why ? why : "-");
}

State state()
{
    portENTER_CRITICAL(&s_mux);
    State s = s_state;
    portEXIT_CRITICAL(&s_mux);
    return s;
}

bool busy() { return s_state.phase == Phase::RUNNING; }

bool beginExternal(uint32_t total)
{
    checkStale();
    portENTER_CRITICAL(&s_mux);
    const bool ok = s_state.phase != Phase::RUNNING;
    if (ok) {
        s_state = {Phase::RUNNING, 0, total, ""};
        s_external = true;
    }
    portEXIT_CRITICAL(&s_mux);
    return ok;
}

void progressExternal(uint32_t written)
{
    if (!s_external) return;
    portENTER_CRITICAL(&s_mux);
    if (s_state.phase == Phase::RUNNING) s_state.written = written;
    portEXIT_CRITICAL(&s_mux);
}

void finishExternal(bool ok, const char *err)
{
    if (!s_external) return;
    setPhase(ok ? Phase::DONE : Phase::FAILED, ok ? nullptr : (err ? err : "Avbruten"));
    s_external = false;
}

void touch() { s_lastWriteMs = MySys::millis(); }

void checkStale()
{
    if (busy() && !s_external && MySys::millis() - s_lastWriteMs > STALE_MS) abort("Uppladdningen avbröts (ingen data)");
}

const char *runningPartition()
{
    const esp_partition_t *p = esp_ota_get_running_partition();
    return p ? p->label : "?";
}

const char *nextPartition()
{
    const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
    return p ? p->label : "?";
}

uint32_t slotSize()
{
    const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
    return p ? p->size : 0;
}

// The running image state and the last invalid slot only change at boot or through markValid().
// Reading them maps otadata from flash, which can fail under low internal RAM (seen as
// "mmap otadata failed 0x101" during parallel uploads on S3), so they are read once at boot by
// cacheBootState() and status polling uses the cached values.
static int8_t s_pending = -1, s_rolledBack = -1;   // -1 = not read yet

void cacheBootState()
{
    esp_ota_img_states_t st;
    const esp_partition_t *p = esp_ota_get_running_partition();
    s_pending = p && esp_ota_get_state_partition(p, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
    s_rolledBack = esp_ota_get_last_invalid_partition() != nullptr;
}

bool pendingVerify()
{
    if (s_pending < 0) cacheBootState();
    return s_pending > 0;
}

void markValid()
{
    if (!pendingVerify()) return;
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
        s_pending = 0;
        MyLog::event(TAG, "new firmware marked valid (%s)", runningPartition());
    }
}

bool rolledBack()
{
    if (s_rolledBack < 0) cacheBootState();
    return s_rolledBack > 0;
}

}  // namespace MyOta
