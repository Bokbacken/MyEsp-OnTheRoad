#include "ble_scan.h"

#include <stdio.h>
#include <string.h>
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "nvs.h"
#include "esp_hosted_bt_host_stack.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "store/config/ble_store_config.h"

extern "C" void ble_store_config_init(void);

namespace BleScan {
namespace {

constexpr const char *TAG = "ble";
constexpr int MAX_DEV = 12;
constexpr uint16_t UUID_HID = 0x1812;

struct Dev {
    uint8_t addr[6];
    uint8_t addrType;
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
bool s_scanFind = false;   // scanning for the remembered keyboard instead of listing devices

}  // namespace
}  // namespace BleScan

namespace BleScan {
namespace {
constexpr const char *NVS_NS = "otr_ble";
constexpr const char *NVS_KEY = "kbd";

enum class Mode : uint8_t { List, Auto };
Mode s_mode = Mode::List;
BleHid::KeyFn s_keyFn = nullptr;
BleHid::State s_hidState = BleHid::State::Idle;
volatile uint32_t s_passkey = 0;
uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
uint8_t s_saved[7];   // addr[6] + type
bool s_haveSaved = false;
bool s_wantAuto = false;
bool s_pairing = false;
uint8_t s_prevMods = 0;
constexpr int kMaxKeys = 10;
uint8_t s_prevKeys[kMaxKeys];

struct Chr {
    uint16_t def, val, end;
    uint16_t uuid;
    uint8_t props;
};
Chr s_chr[10];
int s_chrCount = 0;
uint16_t s_svcStart = 0, s_svcEnd = 0;
uint16_t s_sub[3];   // report value handles we listen to
int s_subCount = 0;
int s_subNext = 0;
bool s_bootMode = false;

void loadSaved()
{
    nvs_handle_t h;
    s_haveSaved = false;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    size_t len = sizeof s_saved;
    s_haveSaved = nvs_get_blob(h, NVS_KEY, s_saved, &len) == ESP_OK && len == sizeof s_saved;
    nvs_close(h);
}

void saveKeyboard(const uint8_t addr[6], uint8_t type)
{
    memcpy(s_saved, addr, 6);
    s_saved[6] = type;
    s_haveSaved = true;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, NVS_KEY, s_saved, sizeof s_saved);
    nvs_commit(h);
    nvs_close(h);
}

void hidFail(const char *why, int rc)
{
    ESP_LOGW(TAG, "keyboard: %s (rc=%d)", why, rc);
    s_hidState = BleHid::State::Failed;
    s_passkey = 0;
    if (s_conn != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
}

void handleReport(const uint8_t *d, size_t n)
{
    if (n == 9 && !s_bootMode) {   // leading report ID
        d++;
        n--;
    }
    if (n < 8 || !s_keyFn) return;
    const uint8_t mods = d[0];
    // Boot layout: mods, reserved, 6 keys. Some keyboards (11 bytes): mods, 10 keys without the reserved byte.
    const uint8_t *keys = n >= 11 ? d + 1 : d + 2;
    const int cnt = n >= 11 ? 10 : 6;
    for (int b = 0; b < 8; b++) {
        const uint8_t bit = (uint8_t)(1u << b);
        if ((mods ^ s_prevMods) & bit) s_keyFn((uint8_t)(0xE0 + b), mods, (mods & bit) != 0);
    }
    for (int i = 0; i < kMaxKeys; i++) {
        const uint8_t k = s_prevKeys[i];
        if (!k) continue;
        bool still = false;
        for (int j = 0; j < cnt; j++) still = still || keys[j] == k;
        if (!still) s_keyFn(k, mods, false);
    }
    for (int i = 0; i < cnt; i++) {
        const uint8_t k = keys[i];
        if (k < 4) continue;   // 0 = none, 1..3 = rollover/error
        bool had = false;
        for (int j = 0; j < kMaxKeys; j++) had = had || s_prevKeys[j] == k;
        if (!had) s_keyFn(k, mods, true);
    }
    s_prevMods = mods;
    memset(s_prevKeys, 0, sizeof s_prevKeys);
    memcpy(s_prevKeys, keys, cnt);
}

int onWrite(uint16_t, const ble_gatt_error *, ble_gatt_attr *, void *);
void subscribeNext();

int onDsc(uint16_t conn, const ble_gatt_error *err, uint16_t, const ble_gatt_dsc *dsc, void *)
{
    if (err->status == 0) {
        if (ble_uuid_u16(&dsc->uuid.u) == 0x2902) {
            static const uint8_t on[2] = {1, 0};
            const int rc = ble_gattc_write_flat(conn, dsc->handle, on, sizeof on, onWrite, nullptr);
            if (rc != 0) hidFail("cccd write", rc);
            return BLE_HS_EDONE;
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) hidFail("descriptor discovery", err->status);
    else hidFail("no CCCD", 0);
    return 0;
}

int onWrite(uint16_t, const ble_gatt_error *err, ble_gatt_attr *, void *)
{
    if (err->status != 0) {
        hidFail("subscribe", err->status);
        return 0;
    }
    s_subNext++;
    subscribeNext();
    return 0;
}

void subscribeNext()
{
    if (s_subNext >= s_subCount) {
        s_hidState = BleHid::State::Ready;
        s_passkey = 0;
        ESP_LOGI(TAG, "keyboard ready (%d report(s)%s)", s_subCount, s_bootMode ? ", boot protocol" : "");
        return;
    }
    const uint16_t val = s_sub[s_subNext];
    uint16_t end = s_svcEnd;
    for (int i = 0; i < s_chrCount; i++) {
        if (s_chr[i].val == val) end = s_chr[i].end;
    }
    const int rc = ble_gattc_disc_all_dscs(s_conn, val, end, onDsc, nullptr);
    if (rc != 0) hidFail("descriptor discovery start", rc);
}

int onChr(uint16_t, const ble_gatt_error *err, const ble_gatt_chr *chr, void *)
{
    if (err->status == 0) {
        if (s_chrCount < 10) {
            Chr &c = s_chr[s_chrCount++];
            c.def = chr->def_handle;
            c.val = chr->val_handle;
            c.end = s_svcEnd;
            c.uuid = ble_uuid_u16(&chr->uuid.u);
            c.props = chr->properties;
            if (s_chrCount > 1) s_chr[s_chrCount - 2].end = (uint16_t)(c.def - 1);
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) {
        hidFail("characteristic discovery", err->status);
        return 0;
    }
    s_subCount = 0;
    s_subNext = 0;
    s_bootMode = false;
    uint16_t protoMode = 0;
    for (int i = 0; i < s_chrCount; i++) {
        if (s_chr[i].uuid == 0x2A4E) protoMode = s_chr[i].val;
    }
    for (int i = 0; i < s_chrCount; i++) {
        if (s_chr[i].uuid == 0x2A22) {
            s_sub[0] = s_chr[i].val;
            s_subCount = 1;
            s_bootMode = true;
        }
    }
    if (s_bootMode && protoMode) {
        static const uint8_t boot = 0;
        ble_gattc_write_no_rsp_flat(s_conn, protoMode, &boot, 1);
    }
    if (!s_bootMode) {
        for (int i = 0; i < s_chrCount && s_subCount < 3; i++) {
            if (s_chr[i].uuid == 0x2A4D && (s_chr[i].props & BLE_GATT_CHR_PROP_NOTIFY)) {
                s_sub[s_subCount++] = s_chr[i].val;
            }
        }
    }
    if (!s_subCount) {
        hidFail("no HID input report", 0);
        return 0;
    }
    subscribeNext();
    return 0;
}

int onSvc(uint16_t conn, const ble_gatt_error *err, const ble_gatt_svc *svc, void *)
{
    if (err->status == 0) {
        s_svcStart = svc->start_handle;
        s_svcEnd = svc->end_handle;
        return 0;
    }
    if (err->status != BLE_HS_EDONE || !s_svcStart) {
        hidFail("no HID service", err->status);
        return 0;
    }
    s_chrCount = 0;
    const int rc = ble_gattc_disc_all_chrs(conn, s_svcStart, s_svcEnd, onChr, nullptr);
    if (rc != 0) hidFail("characteristic discovery start", rc);
    return 0;
}

void discover()
{
    s_hidState = BleHid::State::Discovering;
    s_svcStart = s_svcEnd = 0;
    memset(s_prevKeys, 0, sizeof s_prevKeys);
    s_prevMods = 0;
    const ble_uuid16_t uuid = BLE_UUID16_INIT(UUID_HID);
    const int rc = ble_gattc_disc_svc_by_uuid(s_conn, &uuid.u, onSvc, nullptr);
    if (rc != 0) hidFail("service discovery start", rc);
}

void beginScan();
void connectTo(const uint8_t addr[6], uint8_t type);

int onConn(ble_gap_event *e, void *)
{
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (e->connect.status != 0) {
            s_conn = BLE_HS_CONN_HANDLE_NONE;
            if (s_wantAuto) beginScan();
            else hidFail("connect", e->connect.status);
            break;
        }
        s_conn = e->connect.conn_handle;
        s_hidState = BleHid::State::Pairing;
        {
            const int rc = ble_gap_security_initiate(s_conn);
            if (rc != 0) hidFail("security", rc);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_passkey = 0;
        if (s_keyFn) {   // release anything held so a game does not see stuck keys
            for (int i = 0; i < kMaxKeys; i++) if (s_prevKeys[i]) s_keyFn(s_prevKeys[i], 0, false);
            for (int b = 0; b < 8; b++) if (s_prevMods & (1u << b)) s_keyFn((uint8_t)(0xE0 + b), 0, false);
        }
        memset(s_prevKeys, 0, sizeof s_prevKeys);
        s_prevMods = 0;
        if (s_wantAuto) {
            s_hidState = BleHid::State::Searching;
            beginScan();
        } else if (s_hidState != BleHid::State::Failed && s_hidState != BleHid::State::Ready &&
                   s_hidState != BleHid::State::Idle) {
            s_hidState = BleHid::State::Failed;
        }
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        if (e->enc_change.status == 0) {
            ble_gap_conn_desc desc;
            if (ble_gap_conn_find(e->enc_change.conn_handle, &desc) == 0 && s_pairing) {
                saveKeyboard(desc.peer_id_addr.val, desc.peer_id_addr.type);
            }
            s_passkey = 0;
            discover();
        } else {
            hidFail("encryption", e->enc_change.status);
        }
        break;
    case BLE_GAP_EVENT_PASSKEY_ACTION: {
        ble_sm_io pk;
        memset(&pk, 0, sizeof pk);
        pk.action = e->passkey.params.action;
        if (pk.action == BLE_SM_IOACT_DISP) {
            pk.passkey = esp_random() % 1000000;
            s_passkey = pk.passkey ? pk.passkey : 1;
            pk.passkey = s_passkey;
            ble_sm_inject_io(e->passkey.conn_handle, &pk);
        } else if (pk.action == BLE_SM_IOACT_NUMCMP) {
            pk.numcmp_accept = 1;
            ble_sm_inject_io(e->passkey.conn_handle, &pk);
        } else {
            hidFail("unsupported pairing method", pk.action);
        }
        break;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        ble_gap_conn_desc desc;
        if (ble_gap_conn_find(e->repeat_pairing.conn_handle, &desc) == 0) ble_store_util_delete_peer(&desc.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_NOTIFY_RX: {
        const uint16_t len = OS_MBUF_PKTLEN(e->notify_rx.om);
        uint8_t buf[24];
        if (len <= sizeof buf && os_mbuf_copydata(e->notify_rx.om, 0, len, buf) == 0) {
            ESP_LOGI(TAG, "report h=%u len=%u: %02x %02x %02x %02x %02x %02x %02x %02x", (unsigned)e->notify_rx.attr_handle,
                     (unsigned)len, buf[0], len > 1 ? buf[1] : 0, len > 2 ? buf[2] : 0, len > 3 ? buf[3] : 0,
                     len > 4 ? buf[4] : 0, len > 5 ? buf[5] : 0, len > 6 ? buf[6] : 0, len > 7 ? buf[7] : 0);
            for (int i = 0; i < s_subCount; i++) {
                if (s_sub[i] == e->notify_rx.attr_handle) handleReport(buf, len);
            }
        }
        break;
    }
    default:
        break;
    }
    return 0;
}

void connectTo(const uint8_t addr[6], uint8_t type)
{
    ble_addr_t peer;
    peer.type = type;
    memcpy(peer.val, addr, 6);
    s_hidState = BleHid::State::Connecting;
    const int rc = ble_gap_connect(s_ownAddrType, &peer, 8000, nullptr, onConn, nullptr);
    if (rc != 0) {
        if (s_wantAuto) beginScan();
        else hidFail("ble_gap_connect", rc);
    }
}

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
    n.addrType = d.addr.type;
    n.hid = isHid(f);
    n.name[0] = 0;
    if (f.name && f.name_len) snprintf(n.name, sizeof n.name, "%.*s", (int)f.name_len, (const char *)f.name);
    s_count = s_count + 1;
}

int onGap(ble_gap_event *e, void *)
{
    switch (e->type) {
    case BLE_GAP_EVENT_DISC:
        if (s_mode == Mode::Auto) {
            if (s_haveSaved && memcmp(s_saved, e->disc.addr.val, 6) == 0 && s_conn == BLE_HS_CONN_HANDLE_NONE) {
                ble_gap_disc_cancel();
                connectTo(s_saved, s_saved[6]);
            }
            break;
        }
        record(e->disc);
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (s_mode == Mode::Auto) {
            if (s_wantAuto && s_conn == BLE_HS_CONN_HANDLE_NONE && s_hidState == BleHid::State::Searching) beginScan();
            break;
        }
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
    const int rc = ble_gap_disc(s_ownAddrType, s_mode == Mode::Auto ? BLE_HS_FOREVER : (int32_t)s_durationMs, &p, onGap,
                                nullptr);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_disc failed: %d", rc);
        if (s_mode == Mode::Auto) s_hidState = BleHid::State::Failed;
        else s_done = true;
    } else {
        ESP_LOGI(TAG, "scanning %u ms", s_mode == Mode::Auto ? 0u : s_durationMs);
    }
}

void onSync()
{
    if (ble_hs_util_ensure_addr(0) != 0 || ble_hs_id_infer_auto(0, &s_ownAddrType) != 0) {
        ESP_LOGE(TAG, "no usable BLE address");
        s_done = true;
        if (s_mode == Mode::Auto) s_hidState = BleHid::State::Failed;
        return;
    }
    s_synced = true;
    if (s_mode == Mode::Auto) {
        if (s_wantAuto) beginScan();
    } else {
        beginScan();
    }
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
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();
    loadSaved();
    nimble_port_freertos_init(hostTask);
    s_stackUp = true;
    logMem("after BT init");
    return ESP_OK;
}

}  // namespace

esp_err_t start(unsigned durationMs)
{
    if (!s_done) return ESP_ERR_INVALID_STATE;
    s_mode = Mode::List;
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

int hidDevice(int n, char *name, size_t cap)
{
    for (int i = 0; i < s_count; i++) {
        if (!s_dev[i].hid || n-- > 0) continue;
        snprintf(name, cap, "%s", s_dev[i].name[0] ? s_dev[i].name : "-");
        return i;
    }
    return -1;
}

}  // namespace BleScan

namespace BleHid {

esp_err_t pair(int scanIndex, KeyFn fn)
{
    using namespace BleScan;
    if (scanIndex < 0 || scanIndex >= s_count || !s_stackUp || !s_synced || !s_done) return ESP_ERR_INVALID_STATE;
    if (s_conn != BLE_HS_CONN_HANDLE_NONE) return ESP_ERR_INVALID_STATE;
    s_keyFn = fn;
    s_pairing = true;
    s_wantAuto = false;
    s_passkey = 0;
    const Dev d = s_dev[scanIndex];
    // Bonds from an earlier attempt would make the keyboard reject a fresh pairing.
    ble_addr_t peer;
    peer.type = d.addrType;
    memcpy(peer.val, d.addr, 6);
    ble_store_util_delete_peer(&peer);
    connectTo(d.addr, d.addrType);
    return ESP_OK;
}

esp_err_t autoConnect(KeyFn fn)
{
    using namespace BleScan;
    if (s_wantAuto) return ESP_OK;
    s_mode = Mode::Auto;
    s_keyFn = fn;
    s_pairing = false;
    s_wantAuto = true;
    s_hidState = State::Searching;
    if (!s_stackUp) {
        const esp_err_t err = bringUp();   // loads the saved keyboard
        if (err != ESP_OK) {
            s_hidState = State::Failed;
            s_wantAuto = false;
            return err;
        }
    } else {
        loadSaved();
    }
    if (!s_haveSaved) {
        s_hidState = State::Failed;
        s_wantAuto = false;
        return ESP_ERR_NOT_FOUND;
    }
    if (s_synced) beginScan();
    return ESP_OK;
}

void stop()
{
    using namespace BleScan;
    s_wantAuto = false;
    s_keyFn = nullptr;
    if (s_stackUp && s_synced) {
        ble_gap_disc_cancel();
        if (s_conn != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
    }
    s_hidState = State::Idle;
}

State state()
{
    return BleScan::s_hidState;
}

uint32_t passkey()
{
    return BleScan::s_passkey;
}

bool hasSaved()
{
    using namespace BleScan;
    if (!s_stackUp) loadSaved();
    return s_haveSaved;
}

}  // namespace BleHid
