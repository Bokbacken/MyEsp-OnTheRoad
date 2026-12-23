#include "ble_scan.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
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
    bool mouse;
    char name[24];
};

Dev s_dev[MAX_DEV];
volatile int s_count = 0;
volatile bool s_done = true;
bool s_stackUp = false;
volatile bool s_synced = false;
uint8_t s_ownAddrType = 0;
unsigned s_durationMs = 0;

}  // namespace
}  // namespace BleScan

namespace BleScan {
namespace {
constexpr const char *NVS_NS = "otr_ble";
constexpr int kMaxKeys = 10;
constexpr int kMaxSub = 4;
constexpr size_t kMapMax = 640;

enum class Mode : uint8_t { List, Auto };
Mode s_mode = Mode::List;

struct Chr {
    uint16_t def, val, end;
    uint16_t uuid;
    uint8_t props;
};

// Where the mouse fields sit in one input report (bit offsets, without a leading report ID).
struct MouseMap {
    bool ok = false;
    bool hasId = false;
    uint8_t id = 0;
    uint8_t size = 0;
    int16_t btnOff = 0;
    uint8_t btnCnt = 0;
    int16_t xOff = -1, yOff = -1, wOff = -1;
    uint8_t xSz = 0, ySz = 0, wSz = 0;
};

// One remembered HID device: the keyboard or the mouse. Each has its own connection and state.
struct Slot {
    BleHid::Kind kind = BleHid::Kind::Keyboard;
    const char *nvsKey = "kbd";
    BleHid::KeyFn keyFn = nullptr;
    BleHid::PointerFn ptrFn = nullptr;
    BleHid::State state = BleHid::State::Idle;
    volatile uint32_t passkey = 0;
    uint16_t conn = BLE_HS_CONN_HANDLE_NONE;
    uint8_t saved[7] = {};   // addr[6] + type
    char name[24] = {};   // shown in the device manager
    bool haveSaved = false;
    bool wantAuto = false;
    bool pairing = false;
    bool retried = false;   // already fell back from Secure Connections to legacy pairing
    bool retry = false;     // reconnect as soon as the failed link is down
    uint8_t prevMods = 0;
    uint8_t prevKeys[kMaxKeys] = {};
    Chr chr[10];
    int chrCount = 0;
    uint16_t svcStart = 0, svcEnd = 0;
    uint16_t sub[kMaxSub] = {};   // report value handles we listen to
    int subCount = 0;
    int subNext = 0;
    bool bootMode = false;
    uint16_t mapHandle = 0;
    MouseMap map;
};

Slot s_slots[2];
bool s_slotsInit = false;
Slot *s_connecting = nullptr;
uint8_t s_mapBuf[kMapMax];
size_t s_mapLen = 0;

void initSlots()
{
    if (s_slotsInit) return;
    s_slotsInit = true;
    s_slots[0].kind = BleHid::Kind::Keyboard;
    s_slots[0].nvsKey = "kbd";
    s_slots[1].kind = BleHid::Kind::Mouse;
    s_slots[1].nvsKey = "mouse";
}

Slot &slotOf(BleHid::Kind k)
{
    initSlots();
    return s_slots[k == BleHid::Kind::Mouse ? 1 : 0];
}

Slot *slotByConn(uint16_t conn)
{
    for (Slot &s : s_slots) {
        if (s.conn == conn) return &s;
    }
    return nullptr;
}

int s_sensPct = 100;   // mouse sensitivity, percent
int s_accX = 0, s_accY = 0;   // sub-count remainders so slow motion is not lost

void loadSaved()
{
    initSlots();
    nvs_handle_t h;
    const bool open = nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK;
    if (open) {
        int32_t v = 100;
        if (nvs_get_i32(h, "sens", &v) == ESP_OK && v >= 10 && v <= 400) s_sensPct = (int)v;
    }
    for (Slot &s : s_slots) {
        s.haveSaved = false;
        if (!open) continue;
        size_t len = sizeof s.saved;
        s.haveSaved = nvs_get_blob(h, s.nvsKey, s.saved, &len) == ESP_OK && len == sizeof s.saved;
        s.name[0] = 0;
        char key[12];
        snprintf(key, sizeof key, "%s_n", s.nvsKey);
        size_t nlen = sizeof s.name;
        if (s.haveSaved && nvs_get_str(h, key, s.name, &nlen) != ESP_OK) s.name[0] = 0;
    }
    if (open) nvs_close(h);
}

void saveDevice(Slot &s, const uint8_t addr[6], uint8_t type)
{
    memcpy(s.saved, addr, 6);
    s.saved[6] = type;
    s.haveSaved = true;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, s.nvsKey, s.saved, sizeof s.saved);
    char key[12];
    snprintf(key, sizeof key, "%s_n", s.nvsKey);
    nvs_set_str(h, key, s.name);
    nvs_commit(h);
    nvs_close(h);
}

void hidFail(Slot &s, const char *why, int rc)
{
    ESP_LOGW(TAG, "%s: %s (rc=%d)", s.kind == BleHid::Kind::Mouse ? "mouse" : "keyboard", why, rc);
    s.state = BleHid::State::Failed;
    s.passkey = 0;
    if (s.conn != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(s.conn, BLE_ERR_REM_USER_CONN_TERM);
}

void handleKeyReport(Slot &s, const uint8_t *d, size_t n)
{
    if (n == 9 && !s.bootMode) {   // leading report ID
        d++;
        n--;
    }
    if (n < 7 || !s.keyFn) return;
    const uint8_t mods = d[0];
    // Boot layout: mods, reserved, 6 keys. Some keyboards (11 bytes): mods, 10 keys without the reserved byte.
    // MX Keys (7 bytes): mods + 6 keys without the reserved byte.
    const bool noRes = n >= 11 || n == 7;
    const uint8_t *keys = noRes ? d + 1 : d + 2;
    const int cnt = n >= 11 ? 10 : 6;
    for (int b = 0; b < 8; b++) {
        const uint8_t bit = (uint8_t)(1u << b);
        if ((mods ^ s.prevMods) & bit) s.keyFn((uint8_t)(0xE0 + b), mods, (mods & bit) != 0);
    }
    for (int i = 0; i < kMaxKeys; i++) {
        const uint8_t k = s.prevKeys[i];
        if (!k) continue;
        bool still = false;
        for (int j = 0; j < cnt; j++) still = still || keys[j] == k;
        if (!still) s.keyFn(k, mods, false);
    }
    for (int i = 0; i < cnt; i++) {
        const uint8_t k = keys[i];
        if (k < 4) continue;   // 0 = none, 1..3 = rollover/error
        bool had = false;
        for (int j = 0; j < kMaxKeys; j++) had = had || s.prevKeys[j] == k;
        if (!had) s.keyFn(k, mods, true);
    }
    s.prevMods = mods;
    memset(s.prevKeys, 0, sizeof s.prevKeys);
    memcpy(s.prevKeys, keys, cnt);
}

int32_t getBits(const uint8_t *d, size_t n, int off, int size, bool sign)
{
    uint32_t v = 0;
    for (int i = 0; i < size; i++) {
        const int b = off + i;
        if ((size_t)(b >> 3) >= n) break;
        if (d[b >> 3] & (1u << (b & 7))) v |= 1u << i;
    }
    if (sign && size < 32 && (v & (1u << (size - 1)))) v |= ~0u << size;
    return (int32_t)v;
}

void handleMouseReport(Slot &s, const uint8_t *d, size_t n)
{
    if (!s.ptrFn) return;
    int dx = 0, dy = 0, wheel = 0;
    uint8_t buttons = 0;
    if (s.bootMode || !s.map.ok) {   // buttons, dx, dy, [wheel]
        if (n < 3) return;
        buttons = d[0] & 0x1F;
        dx = (int8_t)d[1];
        dy = (int8_t)d[2];
        wheel = n >= 4 ? (int8_t)d[3] : 0;
    } else {
        const MouseMap &m = s.map;
        if (m.hasId) {
            if (n == (size_t)m.size + 1 && d[0] == m.id) {
                d++;
                n--;
            } else if (n != (size_t)m.size) {
                return;   // other report (HID++, consumer); notifications normally carry no report ID
            }
        }
        if (n < m.size) return;
        buttons = (uint8_t)(getBits(d, n, m.btnOff, m.btnCnt > 5 ? 5 : m.btnCnt, false) & 0x1F);
        dx = getBits(d, n, m.xOff, m.xSz, true);
        dy = getBits(d, n, m.yOff, m.ySz, true);
        if (m.wOff >= 0) wheel = getBits(d, n, m.wOff, m.wSz, true);
    }
    int t = dx * s_sensPct + s_accX;
    dx = t / 100;
    s_accX = t % 100;
    t = dy * s_sensPct + s_accY;
    dy = t / 100;
    s_accY = t % 100;
    s.ptrFn(dx, dy, wheel, buttons);
}

void handleReport(Slot &s, const uint8_t *d, size_t n)
{
    if (s.kind == BleHid::Kind::Mouse) handleMouseReport(s, d, n);
    else handleKeyReport(s, d, n);
}

// Walks a HID report descriptor and records where the first mouse report keeps buttons, X, Y and the wheel.
void parseMap(const uint8_t *p, size_t n, MouseMap &out)
{
    MouseMap cur;
    uint16_t bitpos[32] = {};
    uint32_t page = 0, rsize = 0, rcount = 0, rid = 0;
    uint32_t usages[8];
    int nu = 0;
    bool haveMin = false, haveMax = false;
    uint32_t umin = 0, umax = 0;
    bool anyId = false;
    size_t i = 0;
    while (i < n) {
        const uint8_t b = p[i++];
        if (b == 0xFE) {   // long item
            if (i >= n) break;
            i += (size_t)p[i] + 2;
            continue;
        }
        const int sz = (b & 3) == 3 ? 4 : (b & 3);
        const int type = (b >> 2) & 3;
        const int tag = b >> 4;
        uint32_t v = 0;
        for (int k = 0; k < sz && i + k < n; k++) v |= (uint32_t)p[i + k] << (8 * k);
        i += sz;
        if (type == 1) {
            if (tag == 0) page = v;
            else if (tag == 7) rsize = v;
            else if (tag == 8) {
                rid = v;
                anyId = true;
            } else if (tag == 9) rcount = v;
        } else if (type == 2) {
            if (tag == 0 && nu < 8) usages[nu++] = v;
            else if (tag == 1) {
                umin = v;
                haveMin = true;
            } else if (tag == 2) {
                umax = v;
                haveMax = true;
            }
        } else if (type == 0) {
            if (tag == 8 && rid < 32) {   // Input
                const bool constant = (v & 1) != 0;
                const bool locked = cur.xOff >= 0 && cur.yOff >= 0 && cur.id != rid;
                if (!constant && !locked) {
                    if (cur.id != rid && !(cur.xOff >= 0 && cur.yOff >= 0)) cur = MouseMap();
                    cur.id = (uint8_t)rid;
                    for (uint32_t f = 0; f < rcount; f++) {
                        uint32_t usage = 0;
                        if (haveMin) usage = umin + f;
                        else if (nu) usage = usages[f < (uint32_t)nu ? f : nu - 1];
                        const int off = bitpos[rid] + (int)(f * rsize);
                        if (page == 9) {
                            if (!cur.btnCnt) cur.btnOff = (int16_t)off;
                            cur.btnCnt++;
                        } else if (page == 1) {
                            if (usage == 0x30 && cur.xOff < 0) {
                                cur.xOff = (int16_t)off;
                                cur.xSz = (uint8_t)rsize;
                            } else if (usage == 0x31 && cur.yOff < 0) {
                                cur.yOff = (int16_t)off;
                                cur.ySz = (uint8_t)rsize;
                            } else if (usage == 0x38 && cur.wOff < 0) {
                                cur.wOff = (int16_t)off;
                                cur.wSz = (uint8_t)rsize;
                            }
                        }
                    }
                }
                bitpos[rid] = (uint16_t)(bitpos[rid] + rsize * rcount);
            }
            if (tag == 8 || tag == 9 || tag == 0xB || tag == 0xA || tag == 0xC) {
                nu = 0;
                haveMin = haveMax = false;
            }
        }
    }
    (void)haveMax;
    (void)umax;
    if (cur.xOff >= 0 && cur.yOff >= 0 && cur.xSz && cur.ySz && cur.xSz <= 16 && cur.ySz <= 16) {
        cur.ok = true;
        cur.hasId = anyId && cur.id != 0;
        cur.size = (uint8_t)((bitpos[cur.id] + 7) / 8);
        if (cur.wSz > 16) cur.wOff = -1;
        out = cur;
    }
}

int onWrite(uint16_t, const ble_gatt_error *, ble_gatt_attr *, void *);
void subscribeNext(Slot &s);

int onDsc(uint16_t conn, const ble_gatt_error *err, uint16_t, const ble_gatt_dsc *dsc, void *arg)
{
    Slot &s = *static_cast<Slot *>(arg);
    if (err->status == 0) {
        if (ble_uuid_u16(&dsc->uuid.u) == 0x2902) {
            static const uint8_t on[2] = {1, 0};
            const int rc = ble_gattc_write_flat(conn, dsc->handle, on, sizeof on, onWrite, &s);
            if (rc != 0) hidFail(s, "cccd write", rc);
            return BLE_HS_EDONE;
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) hidFail(s, "descriptor discovery", err->status);
    else hidFail(s, "no CCCD", 0);
    return 0;
}

int onWrite(uint16_t, const ble_gatt_error *err, ble_gatt_attr *, void *arg)
{
    Slot &s = *static_cast<Slot *>(arg);
    if (err->status != 0) {
        hidFail(s, "subscribe", err->status);
        return 0;
    }
    s.subNext++;
    subscribeNext(s);
    return 0;
}

void subscribeNext(Slot &s)
{
    if (s.subNext >= s.subCount) {
        s.state = BleHid::State::Ready;
        s.passkey = 0;
        ESP_LOGI(TAG, "%s ready (%d report(s)%s)", s.kind == BleHid::Kind::Mouse ? "mouse" : "keyboard", s.subCount,
                 s.bootMode ? ", boot protocol" : "");
        return;
    }
    const uint16_t val = s.sub[s.subNext];
    uint16_t end = s.svcEnd;
    for (int i = 0; i < s.chrCount; i++) {
        if (s.chr[i].val == val) end = s.chr[i].end;
    }
    const int rc = ble_gattc_disc_all_dscs(s.conn, val, end, onDsc, &s);
    if (rc != 0) hidFail(s, "descriptor discovery start", rc);
}

int onMapRead(uint16_t, const ble_gatt_error *err, ble_gatt_attr *attr, void *arg)
{
    Slot &s = *static_cast<Slot *>(arg);
    if (err->status == 0 && attr && attr->om) {
        const size_t len = OS_MBUF_PKTLEN(attr->om);
        if (s_mapLen + len <= kMapMax && os_mbuf_copydata(attr->om, 0, len, s_mapBuf + s_mapLen) == 0) s_mapLen += len;
        return 0;
    }
    if (err->status == BLE_HS_EDONE) parseMap(s_mapBuf, s_mapLen, s.map);
    else ESP_LOGW(TAG, "mouse: report map read failed (rc=%d)", err->status);
    ESP_LOGI(TAG, "mouse map: %s id=%u size=%u x@%d/%u y@%d/%u wheel@%d btn@%d/%u", s.map.ok ? "ok" : "none",
             (unsigned)s.map.id, (unsigned)s.map.size, s.map.xOff, (unsigned)s.map.xSz, s.map.yOff, (unsigned)s.map.ySz,
             s.map.wOff, s.map.btnOff, (unsigned)s.map.btnCnt);
    subscribeNext(s);
    return 0;
}

int onChr(uint16_t, const ble_gatt_error *err, const ble_gatt_chr *chr, void *arg)
{
    Slot &s = *static_cast<Slot *>(arg);
    if (err->status == 0) {
        if (s.chrCount < 10) {
            Chr &c = s.chr[s.chrCount++];
            c.def = chr->def_handle;
            c.val = chr->val_handle;
            c.end = s.svcEnd;
            c.uuid = ble_uuid_u16(&chr->uuid.u);
            c.props = chr->properties;
            if (s.chrCount > 1) s.chr[s.chrCount - 2].end = (uint16_t)(c.def - 1);
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) {
        hidFail(s, "characteristic discovery", err->status);
        return 0;
    }
    s.subCount = 0;
    s.subNext = 0;
    s.bootMode = false;
    s.mapHandle = 0;
    s.map = MouseMap();
    const uint16_t bootUuid = s.kind == BleHid::Kind::Mouse ? 0x2A33 : 0x2A22;
    uint16_t protoMode = 0;
    for (int i = 0; i < s.chrCount; i++) {
        if (s.chr[i].uuid == 0x2A4E) protoMode = s.chr[i].val;
        if (s.chr[i].uuid == 0x2A4B) s.mapHandle = s.chr[i].val;
    }
    const bool wantBoot = false;   // report mode first (MX Keys sends nothing in boot mode); boot only when no report exists
    bool haveReport = false;
    for (int i = 0; i < s.chrCount; i++) {
        if (s.chr[i].uuid == 0x2A4D && (s.chr[i].props & BLE_GATT_CHR_PROP_NOTIFY)) haveReport = true;
    }
    for (int i = 0; i < s.chrCount && (wantBoot || !haveReport); i++) {
        if (s.chr[i].uuid == bootUuid) {
            s.sub[0] = s.chr[i].val;
            s.subCount = 1;
            s.bootMode = true;
        }
    }
    if (s.bootMode && protoMode) {
        static const uint8_t boot = 0;
        ble_gattc_write_no_rsp_flat(s.conn, protoMode, &boot, 1);
    }
    if (!s.bootMode) {
        for (int i = 0; i < s.chrCount && s.subCount < kMaxSub; i++) {
            if (s.chr[i].uuid == 0x2A4D && (s.chr[i].props & BLE_GATT_CHR_PROP_NOTIFY)) {
                s.sub[s.subCount++] = s.chr[i].val;
            }
        }
    }
    if (!s.subCount) {
        hidFail(s, "no HID input report", 0);
        return 0;
    }
    if (s.kind == BleHid::Kind::Mouse && !s.bootMode && s.mapHandle) {
        s_mapLen = 0;
        const int rc = ble_gattc_read_long(s.conn, s.mapHandle, 0, onMapRead, &s);
        if (rc != 0) subscribeNext(s);
        return 0;
    }
    subscribeNext(s);
    return 0;
}

int onSvc(uint16_t conn, const ble_gatt_error *err, const ble_gatt_svc *svc, void *arg)
{
    Slot &s = *static_cast<Slot *>(arg);
    if (err->status == 0) {
        s.svcStart = svc->start_handle;
        s.svcEnd = svc->end_handle;
        return 0;
    }
    if (err->status != BLE_HS_EDONE || !s.svcStart) {
        hidFail(s, "no HID service", err->status);
        return 0;
    }
    s.chrCount = 0;
    const int rc = ble_gattc_disc_all_chrs(conn, s.svcStart, s.svcEnd, onChr, &s);
    if (rc != 0) hidFail(s, "characteristic discovery start", rc);
    return 0;
}

void discover(Slot &s)
{
    s.state = BleHid::State::Discovering;
    s.svcStart = s.svcEnd = 0;
    memset(s.prevKeys, 0, sizeof s.prevKeys);
    s.prevMods = 0;
    const ble_uuid16_t uuid = BLE_UUID16_INIT(UUID_HID);
    const int rc = ble_gattc_disc_svc_by_uuid(s.conn, &uuid.u, onSvc, &s);
    if (rc != 0) hidFail(s, "service discovery start", rc);
}

void beginScan();
void resumeScan();
void connectTo(Slot &s);

void releaseAll(Slot &s)
{
    if (s.kind == BleHid::Kind::Mouse) {
        if (s.ptrFn) s.ptrFn(0, 0, 0, 0);   // release buttons so a game does not see a stuck click
        return;
    }
    if (s.keyFn) {   // release anything held so a game does not see stuck keys
        for (int i = 0; i < kMaxKeys; i++) if (s.prevKeys[i]) s.keyFn(s.prevKeys[i], 0, false);
        for (int b = 0; b < 8; b++) if (s.prevMods & (1u << b)) s.keyFn((uint8_t)(0xE0 + b), 0, false);
    }
    memset(s.prevKeys, 0, sizeof s.prevKeys);
    s.prevMods = 0;
}

int onConn(ble_gap_event *e, void *arg)
{
    Slot &s = *static_cast<Slot *>(arg);
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (s_connecting == &s) s_connecting = nullptr;
        if (e->connect.status != 0) {
            s.conn = BLE_HS_CONN_HANDLE_NONE;
            if (s.wantAuto) {
                s.state = BleHid::State::Searching;
                resumeScan();
            } else hidFail(s, "connect", e->connect.status);
            break;
        }
        s.conn = e->connect.conn_handle;
        s.state = BleHid::State::Pairing;
        {
            const int rc = ble_gap_security_initiate(s.conn);
            if (rc != 0) hidFail(s, "security", rc);
        }
        resumeScan();   // the other device may still be waiting
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s.conn = BLE_HS_CONN_HANDLE_NONE;
        s.passkey = 0;
        releaseAll(s);
        if (s.retry) {
            s.retry = false;
            connectTo(s);
        } else if (s.wantAuto) {
            s.state = BleHid::State::Searching;
            resumeScan();
        } else if (s.state != BleHid::State::Failed && s.state != BleHid::State::Ready &&
                   s.state != BleHid::State::Idle) {
            s.state = BleHid::State::Failed;
        }
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        if (e->enc_change.status == 0) {
            ble_gap_conn_desc desc;
            if (ble_gap_conn_find(e->enc_change.conn_handle, &desc) == 0 && s.pairing) {
                saveDevice(s, desc.peer_id_addr.val, desc.peer_id_addr.type);
            }
            s.passkey = 0;
            discover(s);
        } else if (s.pairing && !s.retried && ble_hs_cfg.sm_sc) {
            // Some keyboards (MX Keys) fail the Secure Connections passkey check: pair again with legacy pairing.
            ESP_LOGW(TAG, "pairing failed (rc=%d), retrying without Secure Connections", e->enc_change.status);
            s.retried = true;
            s.retry = true;
            s.passkey = 0;
            s.state = BleHid::State::Connecting;
            ble_hs_cfg.sm_sc = 0;
            ble_addr_t peer;
            peer.type = s.saved[6];
            memcpy(peer.val, s.saved, 6);
            ble_store_util_delete_peer(&peer);
            ble_gap_terminate(e->enc_change.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        } else {
            hidFail(s, "encryption", e->enc_change.status);
        }
        break;
    case BLE_GAP_EVENT_PASSKEY_ACTION: {
        ble_sm_io pk;
        memset(&pk, 0, sizeof pk);
        pk.action = e->passkey.params.action;
        ESP_LOGI(TAG, "pairing method: action=%d sc=%d", (int)pk.action, (int)ble_hs_cfg.sm_sc);
        if (pk.action == BLE_SM_IOACT_DISP) {
            pk.passkey = esp_random() % 1000000;
            s.passkey = pk.passkey ? pk.passkey : 1;
            pk.passkey = s.passkey;
            ble_sm_inject_io(e->passkey.conn_handle, &pk);
        } else if (pk.action == BLE_SM_IOACT_NUMCMP) {
            pk.numcmp_accept = 1;
            ble_sm_inject_io(e->passkey.conn_handle, &pk);
        } else {
            hidFail(s, "unsupported pairing method", pk.action);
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
            static int s_mouseLogged = 0;
            if (s.kind == BleHid::Kind::Keyboard || s_mouseLogged++ < 20) {
                ESP_LOGI(TAG, "report h=%u len=%u: %02x %02x %02x %02x %02x %02x %02x %02x",
                         (unsigned)e->notify_rx.attr_handle, (unsigned)len, buf[0], len > 1 ? buf[1] : 0,
                         len > 2 ? buf[2] : 0, len > 3 ? buf[3] : 0, len > 4 ? buf[4] : 0, len > 5 ? buf[5] : 0,
                         len > 6 ? buf[6] : 0, len > 7 ? buf[7] : 0);
            }
            for (int i = 0; i < s.subCount; i++) {
                if (s.sub[i] == e->notify_rx.attr_handle) handleReport(s, buf, len);
            }
        }
        break;
    }
    default:
        break;
    }
    return 0;
}

void connectTo(Slot &s)
{
    ble_addr_t peer;
    peer.type = s.saved[6];
    memcpy(peer.val, s.saved, 6);
    s.state = BleHid::State::Connecting;
    s_connecting = &s;
    const int rc = ble_gap_connect(s_ownAddrType, &peer, 8000, nullptr, onConn, &s);
    if (rc != 0) {
        s_connecting = nullptr;
        if (s.wantAuto) {
            s.state = BleHid::State::Searching;
            resumeScan();
        } else hidFail(s, "ble_gap_connect", rc);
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

bool nameLooksLikeMouse(const char *n)
{
    return strcasestr(n, "mouse") || strcasestr(n, "mx master") || strcasestr(n, "mx anywhere") ||
           strcasestr(n, "mx ergo") || strcasestr(n, "m720") || strcasestr(n, "m590") || strcasestr(n, "m585") ||
           strcasestr(n, "lift") || strcasestr(n, "pebble");
}

void record(const ble_gap_disc_desc &d)
{
    ble_hs_adv_fields f;
    memset(&f, 0, sizeof f);
    if (ble_hs_adv_parse_fields(&f, d.data, d.length_data) != 0) return;
    const bool mouseApp = f.appearance_is_present && f.appearance == 0x03C2;
    for (int i = 0; i < s_count; i++) {
        if (memcmp(s_dev[i].addr, d.addr.val, 6) == 0) {
            if (!s_dev[i].name[0] && f.name && f.name_len) {
                snprintf(s_dev[i].name, sizeof s_dev[i].name, "%.*s", (int)f.name_len, (const char *)f.name);
                s_dev[i].mouse = s_dev[i].mouse || nameLooksLikeMouse(s_dev[i].name);
            }
            s_dev[i].hid = s_dev[i].hid || isHid(f);
            s_dev[i].mouse = s_dev[i].mouse || mouseApp;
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
    n.mouse = mouseApp || nameLooksLikeMouse(n.name);
    s_count = s_count + 1;
}

bool needScan()
{
    for (const Slot &s : s_slots) {
        if (s.wantAuto && s.state == BleHid::State::Searching && s.conn == BLE_HS_CONN_HANDLE_NONE) return true;
    }
    return false;
}

int onGap(ble_gap_event *e, void *)
{
    switch (e->type) {
    case BLE_GAP_EVENT_DISC:
        if (s_mode == Mode::Auto) {
            if (s_connecting) break;
            for (Slot &s : s_slots) {
                if (s.wantAuto && s.haveSaved && s.state == BleHid::State::Searching &&
                    s.conn == BLE_HS_CONN_HANDLE_NONE && memcmp(s.saved, e->disc.addr.val, 6) == 0) {
                    ble_gap_disc_cancel();
                    connectTo(s);
                    break;
                }
            }
            break;
        }
        record(e->disc);
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (s_mode == Mode::Auto) {
            resumeScan();
            break;
        }
        for (int i = 0; i < s_count; i++) {
            const Dev &d = s_dev[i];
            ESP_LOGI(TAG, "found %02X:%02X:%02X:%02X:%02X:%02X rssi %d%s \"%s\"", d.addr[5], d.addr[4], d.addr[3],
                     d.addr[2], d.addr[1], d.addr[0], d.rssi, d.hid ? (d.mouse ? " HID(mouse)" : " HID") : "", d.name);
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
    if (s_mode == Mode::Auto) {
        // Waiting for a missing device while a game runs: 10 % duty (10 ms every 100 ms) keeps the C6 link and CPU quiet.
        p.itvl = 160;
        p.window = 16;
    }
    const int rc = ble_gap_disc(s_ownAddrType, s_mode == Mode::Auto ? BLE_HS_FOREVER : (int32_t)s_durationMs, &p, onGap,
                                nullptr);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_disc failed: %d", rc);
        if (s_mode == Mode::Auto) {
            for (Slot &s : s_slots) {
                if (s.wantAuto && s.state == BleHid::State::Searching) s.state = BleHid::State::Failed;
            }
        } else s_done = true;
    } else {
        ESP_LOGI(TAG, "scanning %u ms", s_mode == Mode::Auto ? 0u : s_durationMs);
    }
}

// Auto mode: (re)start the endless scan while any remembered device is still missing and no connect is running.
void resumeScan()
{
    if (s_mode != Mode::Auto || !s_synced || s_connecting || !needScan() || ble_gap_disc_active()) return;
    beginScan();
}

void onSync()
{
    if (ble_hs_util_ensure_addr(0) != 0 || ble_hs_id_infer_auto(0, &s_ownAddrType) != 0) {
        ESP_LOGE(TAG, "no usable BLE address");
        s_done = true;
        for (Slot &s : s_slots) {
            if (s_mode == Mode::Auto && s.wantAuto) s.state = BleHid::State::Failed;
        }
        return;
    }
    s_synced = true;
    if (s_mode == Mode::Auto) resumeScan();
    else beginScan();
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

// Stale bonds (random addresses from earlier attempts) fill the controller's resolving list: keep only the saved devices.
struct PruneList {
    ble_addr_t addr[16];
    int n = 0;
};

int pruneCb(int objType, union ble_store_value *val, void *arg)
{
    if (objType != BLE_STORE_OBJ_TYPE_PEER_SEC) return 0;
    for (const Slot &s : s_slots) {
        if (s.haveSaved && val->sec.peer_addr.type == s.saved[6] && memcmp(val->sec.peer_addr.val, s.saved, 6) == 0) return 0;
    }
    PruneList *l = static_cast<PruneList *>(arg);
    if (l->n < 16) l->addr[l->n++] = val->sec.peer_addr;
    return 0;
}

void pruneBonds()
{
    static PruneList list;
    list.n = 0;
    ble_store_iterate(BLE_STORE_OBJ_TYPE_PEER_SEC, pruneCb, &list);
    for (int i = 0; i < list.n; i++) ble_store_util_delete_peer(&list.addr[i]);
    if (list.n) ESP_LOGI(TAG, "removed %d stale bond(s)", list.n);
}
esp_err_t bringUp()
{
    initSlots();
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
    ble_hs_cfg.sm_sc = 0;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();
    loadSaved();
    pruneBonds();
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

bool isMouse(int scanIndex)
{
    return scanIndex >= 0 && scanIndex < s_count && s_dev[scanIndex].mouse;
}

}  // namespace BleScan

namespace BleHid {

namespace {

esp_err_t pairSlot(BleScan::Slot &s, int scanIndex)
{
    using namespace BleScan;
    if (scanIndex < 0 || scanIndex >= s_count || !s_stackUp || !s_synced || !s_done) return ESP_ERR_INVALID_STATE;
    if (s.conn != BLE_HS_CONN_HANDLE_NONE || s_connecting) return ESP_ERR_INVALID_STATE;
    s.pairing = true;
    s.retried = false;
    s.retry = false;
    s.wantAuto = false;
    s.passkey = 0;
    const Dev d = s_dev[scanIndex];
    // Secure Connections always fails on the P4 + C6 hosted controller (esp-hosted-mcu#241): legacy pairing only.
    ble_hs_cfg.sm_sc = 0;
    s.retried = true;
    // Bonds from an earlier attempt would make the device reject a fresh pairing.
    ble_addr_t peer;
    peer.type = d.addrType;
    memcpy(peer.val, d.addr, 6);
    ble_store_util_delete_peer(&peer);
    memcpy(s.saved, d.addr, 6);
    s.saved[6] = d.addrType;
    snprintf(s.name, sizeof s.name, "%s", d.name);
    connectTo(s);
    return ESP_OK;
}

esp_err_t autoSlot(BleScan::Slot &s)
{
    using namespace BleScan;
    if (s.wantAuto) return ESP_OK;
    s_mode = Mode::Auto;
    s.pairing = false;
    s.wantAuto = true;
    s.state = State::Searching;
    if (!s_stackUp) {
        const esp_err_t err = bringUp();   // loads the saved devices
        if (err != ESP_OK) {
            s.state = State::Failed;
            s.wantAuto = false;
            return err;
        }
    } else {
        loadSaved();
    }
    if (!s.haveSaved) {
        s.state = State::Failed;
        s.wantAuto = false;
        return ESP_ERR_NOT_FOUND;
    }
    if (s_synced) resumeScan();
    return ESP_OK;
}

void stopSlot(BleScan::Slot &s)
{
    using namespace BleScan;
    s.wantAuto = false;
    s.keyFn = nullptr;
    s.ptrFn = nullptr;
    if (s_stackUp && s_synced) {
        bool other = false;
        for (const Slot &o : s_slots) other = other || (&o != &s && o.wantAuto);
        if (!other) ble_gap_disc_cancel();
        if (s_connecting == &s) ble_gap_conn_cancel();
        if (s.conn != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(s.conn, BLE_ERR_REM_USER_CONN_TERM);
    }
    s.state = State::Idle;
}

}  // namespace

esp_err_t pair(int scanIndex, KeyFn fn)
{
    BleScan::Slot &s = BleScan::slotOf(Kind::Keyboard);
    s.keyFn = fn;
    return pairSlot(s, scanIndex);
}

esp_err_t pairMouse(int scanIndex, PointerFn fn)
{
    BleScan::Slot &s = BleScan::slotOf(Kind::Mouse);
    s.ptrFn = fn;
    return pairSlot(s, scanIndex);
}

esp_err_t autoConnect(KeyFn fn)
{
    BleScan::Slot &s = BleScan::slotOf(Kind::Keyboard);
    s.keyFn = fn;
    return autoSlot(s);
}

esp_err_t autoConnectMouse(PointerFn fn)
{
    BleScan::Slot &s = BleScan::slotOf(Kind::Mouse);
    s.ptrFn = fn;
    return autoSlot(s);
}

void stop(Kind k)
{
    stopSlot(BleScan::slotOf(k));
}

State state(Kind k)
{
    return BleScan::slotOf(k).state;
}

uint32_t passkey(Kind k)
{
    return BleScan::slotOf(k).passkey;
}

bool hasSaved(Kind k)
{
    using namespace BleScan;
    if (!s_stackUp) loadSaved();
    return slotOf(k).haveSaved;
}

bool savedInfo(Kind k, char *name, size_t nameCap, char *addr, size_t addrCap)
{
    using namespace BleScan;
    if (!s_stackUp) loadSaved();
    const Slot &s = slotOf(k);
    if (!s.haveSaved) return false;
    snprintf(name, nameCap, "%s", s.name[0] ? s.name : "-");
    snprintf(addr, addrCap, "%02X:%02X:%02X:%02X:%02X:%02X", s.saved[5], s.saved[4], s.saved[3], s.saved[2], s.saved[1], s.saved[0]);
    return true;
}

int sensitivity()
{
    using namespace BleScan;
    if (!s_stackUp) loadSaved();
    return s_sensPct;
}

void setSensitivity(int pct)
{
    using namespace BleScan;
    s_sensPct = pct < 10 ? 10 : pct > 400 ? 400 : pct;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_i32(h, "sens", s_sensPct);
    nvs_commit(h);
    nvs_close(h);
}

void forget(Kind k)
{
    using namespace BleScan;
    Slot &s = slotOf(k);
    if (!s_stackUp) loadSaved();
    stopSlot(s);
    if (s_stackUp && s.haveSaved) {
        ble_addr_t peer;
        peer.type = s.saved[6];
        memcpy(peer.val, s.saved, 6);
        ble_store_util_delete_peer(&peer);
    }
    s.haveSaved = false;
    s.name[0] = 0;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    char key[12];
    snprintf(key, sizeof key, "%s_n", s.nvsKey);
    nvs_erase_key(h, s.nvsKey);
    nvs_erase_key(h, key);
    nvs_commit(h);
    nvs_close(h);
}

}  // namespace BleHid
