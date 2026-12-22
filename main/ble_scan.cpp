#include "ble_scan.h"

#include <stdio.h>
#include <string.h>
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_hosted_bt_host_stack.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"

namespace BleScan {
namespace {

constexpr const char *TAG = "ble";
constexpr int MAX_DEV = 12;
constexpr uint16_t UUID_HID = 0x1812;

struct Dev {
    uint8_t addr[6];
    int8_t rssi;
    bool hid;
    char name[24];
};

Dev s_dev[MAX_DEV];
volatile int s_count = 0;
volatile bool s_done = true;
bool s_stackUp = false;
volatile bool s_synced = false;
uint8_t s_ownAddrType = 0;
unsigned s_durationMs = 0;

void logMem(const char *when)
{
    ESP_LOGI(TAG, "mem %s: internal free %u KB largest %u KB, PSRAM free %u KB", when,
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >> 10),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) >> 10),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >> 10));
}

bool isHid(const ble_hs_adv_fields &f)
{
    for (int i = 0; i < f.num_uuids16; i++) {
        if (f.uuids16[i].value == UUID_HID) return true;
    }
    // Appearance 0x03C0..0x03CF is the HID category (keyboard 0x03C1, mouse 0x03C2).
    return f.appearance_is_present && (f.appearance & 0xFFC0) == 0x03C0;
}

void record(const ble_gap_disc_desc &d)
{
    ble_hs_adv_fields f;
    memset(&f, 0, sizeof f);
    if (ble_hs_adv_parse_fields(&f, d.data, d.length_data) != 0) return;
    for (int i = 0; i < s_count; i++) {
        if (memcmp(s_dev[i].addr, d.addr.val, 6) == 0) {
            if (!s_dev[i].name[0] && f.name && f.name_len) {
                snprintf(s_dev[i].name, sizeof s_dev[i].name, "%.*s", (int)f.name_len, (const char *)f.name);
            }
            s_dev[i].hid = s_dev[i].hid || isHid(f);
            s_dev[i].rssi = d.rssi;
            return;
        }
    }
    if (s_count >= MAX_DEV) return;
    Dev &n = s_dev[s_count];
    memcpy(n.addr, d.addr.val, 6);
    n.rssi = d.rssi;
    n.hid = isHid(f);
    n.name[0] = 0;
    if (f.name && f.name_len) snprintf(n.name, sizeof n.name, "%.*s", (int)f.name_len, (const char *)f.name);
    s_count = s_count + 1;
}

int onGap(ble_gap_event *e, void *)
{
    switch (e->type) {
    case BLE_GAP_EVENT_DISC:
        record(e->disc);
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        for (int i = 0; i < s_count; i++) {
            const Dev &d = s_dev[i];
            ESP_LOGI(TAG, "found %02X:%02X:%02X:%02X:%02X:%02X rssi %d%s \"%s\"", d.addr[5], d.addr[4], d.addr[3],
                     d.addr[2], d.addr[1], d.addr[0], d.rssi, d.hid ? " HID" : "", d.name);
        }
        logMem("scan done");
        s_done = true;
        break;
    default:
        break;
    }
    return 0;
}

void beginScan()
{
    ble_gap_disc_params p;
    memset(&p, 0, sizeof p);
    p.filter_duplicates = 1;
    p.passive = 0;
    const int rc = ble_gap_disc(s_ownAddrType, (int32_t)s_durationMs, &p, onGap, nullptr);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_disc failed: %d", rc);
        s_done = true;
    } else {
        ESP_LOGI(TAG, "scanning %u ms", s_durationMs);
    }
}

void onSync()
{
    if (ble_hs_util_ensure_addr(0) != 0 || ble_hs_id_infer_auto(0, &s_ownAddrType) != 0) {
        ESP_LOGE(TAG, "no usable BLE address");
        s_done = true;
        return;
    }
    s_synced = true;
    beginScan();
}

void onReset(int reason)
{
    ESP_LOGW(TAG, "NimBLE reset (reason=%d)", reason);
}

void hostTask(void *)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t bringUp()
{
    logMem("before BT");
    esp_hosted_bt_host_stack_cfg_t cfg = {};
    cfg.stack = ESP_HOSTED_BT_HOST_STACK_NIMBLE;
    cfg.bring_up_controller = true;
    cfg.controller_ready_timeout_ms = EH_BT_CTRL_DEFAULT_READY_TIMEOUT_MS;
    ESP_RETURN_ON_ERROR(esp_hosted_bt_host_stack_setup(&cfg), TAG, "hosted BT setup");
    ESP_RETURN_ON_ERROR(nimble_port_init(), TAG, "nimble_port_init");
    ble_hs_cfg.sync_cb = onSync;
    ble_hs_cfg.reset_cb = onReset;
    ble_svc_gap_device_name_set("OnTheRoad");
    nimble_port_freertos_init(hostTask);
    s_stackUp = true;
    logMem("after BT init");
    return ESP_OK;
}

}  // namespace

esp_err_t start(unsigned durationMs)
{
    if (!s_done) return ESP_ERR_INVALID_STATE;
    s_count = 0;
    s_durationMs = durationMs;
    s_done = false;
    if (!s_stackUp) {
        const esp_err_t err = bringUp();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "BT bring-up failed: %s", esp_err_to_name(err));
            s_done = true;
            return err;
        }
        return ESP_OK;   // onSync() starts the first scan
    }
    if (s_synced) beginScan();
    return ESP_OK;
}

bool done()
{
    return s_done;
}

int summary(char *out, size_t cap)
{
    if (!cap) return 0;
    out[0] = 0;
    size_t pos = 0;
    int lines = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < s_count; i++) {
            const Dev &d = s_dev[i];
            if (d.hid != (pass == 0)) continue;
            const int n = snprintf(out + pos, cap - pos, "%s%s%s  %d dBm  %02X:%02X:%02X:%02X:%02X:%02X",
                                   lines ? "\n" : "", d.hid ? "[HID] " : "", d.name[0] ? d.name : "-", d.rssi,
                                   d.addr[5], d.addr[4], d.addr[3], d.addr[2], d.addr[1], d.addr[0]);
            if (n < 0 || (size_t)n >= cap - pos) return lines;
            pos += (size_t)n;
            lines++;
        }
    }
    return lines;
}

}  // namespace BleScan
