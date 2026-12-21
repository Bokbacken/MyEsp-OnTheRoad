#include "app_backup.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "my_log.h"
#include "my_storage.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "backup";

namespace {

constexpr const char *DIR_ROOT = "/sdcard/otr";
constexpr const char *DIR_BACKUP = "/sdcard/otr/backup";
constexpr const char *DIR_FFAT = "/sdcard/otr/backup/ffat";
constexpr const char *NVS_FILE = "/sdcard/otr/backup/nvs.bin";
constexpr const char *MARK_NS = "otr_bk";
constexpr const char *FFAT_BASE = "/ffat";
constexpr const char *FFAT_MARK = "/ffat/OTRINIT.MRK";
constexpr char MAGIC[8] = {'O', 'T', 'R', 'N', 'V', 'S', '1', '\n'};

bool skipNamespace(const char *ns) { return !strcmp(ns, "nvs.net80211") || !strcmp(ns, "phy") || !strcmp(ns, MARK_NS); }

bool isDir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

void mkdirs()
{
    mkdir(DIR_ROOT, 0777);
    mkdir(DIR_BACKUP, 0777);
    mkdir(DIR_FFAT, 0777);
}

bool copyFile(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    if (!in) return false;
    FILE *out = fopen(to, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    static uint8_t buf[4096];
    bool ok = true;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    fclose(in);
    ok = fclose(out) == 0 && ok;
    return ok;
}

// Copies every file below `from` into `to`; the top-level events.log and temporary files are skipped.
bool copyTree(const char *from, const char *to, bool top)
{
    DIR *d = opendir(from);
    if (!d) return false;
    mkdir(to, 0777);
    bool ok = true;
    struct dirent *e;
    while ((e = readdir(d)) != nullptr) {
        const char *name = e->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        const size_t len = strlen(name);
        if ((top && (!strcmp(name, "events.log") || !strcmp(name, "OTRINIT.MRK"))) || (len > 4 && !strcmp(name + len - 4, ".tmp"))) continue;
        char src[160], dst[160];
        if (snprintf(src, sizeof(src), "%s/%s", from, name) >= (int)sizeof(src)) continue;
        if (snprintf(dst, sizeof(dst), "%s/%s", to, name) >= (int)sizeof(dst)) continue;
        if (isDir(src)) ok = copyTree(src, dst, false) && ok;
        else ok = copyFile(src, dst) && ok;
    }
    closedir(d);
    return ok;
}

void put32(FILE *f, uint32_t v) { fwrite(&v, 1, 4, f); }
bool get32(FILE *f, uint32_t &v) { return fread(&v, 1, 4, f) == 4; }

bool writeRecord(FILE *f, const nvs_entry_info_t &info, const void *data, uint32_t len)
{
    const uint8_t nl = (uint8_t)strlen(info.namespace_name), kl = (uint8_t)strlen(info.key);
    const uint8_t type = (uint8_t)info.type;
    return fwrite(&nl, 1, 1, f) == 1 && fwrite(info.namespace_name, 1, nl, f) == nl && fwrite(&kl, 1, 1, f) == 1 &&
           fwrite(info.key, 1, kl, f) == kl && fwrite(&type, 1, 1, f) == 1 && (put32(f, len), true) &&
           (!len || fwrite(data, 1, len, f) == len);
}

bool saveNvs()
{
    FILE *f = fopen(NVS_FILE, "wb");
    if (!f) return false;
    bool ok = fwrite(MAGIC, 1, sizeof(MAGIC), f) == sizeof(MAGIC);
    int count = 0;
    nvs_iterator_t it = nullptr;
    esp_err_t err = nvs_entry_find("nvs", nullptr, NVS_TYPE_ANY, &it);
    while (ok && err == ESP_OK && it) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        if (!skipNamespace(info.namespace_name)) {
            nvs_handle_t h;
            if (nvs_open(info.namespace_name, NVS_READONLY, &h) == ESP_OK) {
                uint8_t scalar[8] = {};
                size_t len = 0;
                void *data = scalar;
                bool heap = false, got = false;
                switch (info.type) {
                case NVS_TYPE_U8: case NVS_TYPE_I8: len = 1; got = nvs_get_u8(h, info.key, scalar) == ESP_OK; break;
                case NVS_TYPE_U16: case NVS_TYPE_I16: len = 2; got = nvs_get_u16(h, info.key, (uint16_t *)scalar) == ESP_OK; break;
                case NVS_TYPE_U32: case NVS_TYPE_I32: len = 4; got = nvs_get_u32(h, info.key, (uint32_t *)scalar) == ESP_OK; break;
                case NVS_TYPE_U64: case NVS_TYPE_I64: len = 8; got = nvs_get_u64(h, info.key, (uint64_t *)scalar) == ESP_OK; break;
                case NVS_TYPE_STR: case NVS_TYPE_BLOB:
                    if ((info.type == NVS_TYPE_STR ? nvs_get_str(h, info.key, nullptr, &len)
                                                   : nvs_get_blob(h, info.key, nullptr, &len)) == ESP_OK) {
                        data = heap_caps_malloc(len ? len : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                        heap = data != nullptr;
                        if (data) got = (info.type == NVS_TYPE_STR ? nvs_get_str(h, info.key, (char *)data, &len)
                                                                   : nvs_get_blob(h, info.key, data, &len)) == ESP_OK;
                    }
                    break;
                default: break;
                }
                if (got) {
                    ok = writeRecord(f, info, data, (uint32_t)len);
                    count++;
                }
                if (heap) free(data);
                nvs_close(h);
            }
        }
        err = nvs_entry_next(&it);
    }
    if (it) nvs_release_iterator(it);
    ok = fclose(f) == 0 && ok;
    ESP_LOGI(TAG, "NVS backup: %d entries, %s", count, ok ? "ok" : "FAILED");
    return ok;
}

bool restoreNvs()
{
    FILE *f = fopen(NVS_FILE, "rb");
    if (!f) return false;
    char magic[8];
    bool ok = fread(magic, 1, 8, f) == 8 && !memcmp(magic, MAGIC, 8);
    int count = 0;
    while (ok) {
        uint8_t nl;
        if (fread(&nl, 1, 1, f) != 1) break;   // Clean end of file
        char ns[16] = {}, key[16] = {};
        uint8_t kl, type;
        uint32_t len;
        if (nl >= sizeof(ns) || fread(ns, 1, nl, f) != nl || fread(&kl, 1, 1, f) != 1 || kl >= sizeof(key) ||
            fread(key, 1, kl, f) != kl || fread(&type, 1, 1, f) != 1 || !get32(f, len) || len > 256 * 1024) {
            ok = false;
            break;
        }
        uint8_t *data = (uint8_t *)heap_caps_malloc(len + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!data || (len && fread(data, 1, len, f) != len)) {
            free(data);
            ok = false;
            break;
        }
        data[len] = 0;
        nvs_handle_t h;
        if (nvs_open(ns, NVS_READWRITE, &h) == ESP_OK) {
            esp_err_t e = ESP_FAIL;
            switch ((nvs_type_t)type) {
            case NVS_TYPE_U8: e = nvs_set_u8(h, key, data[0]); break;
            case NVS_TYPE_I8: e = nvs_set_i8(h, key, (int8_t)data[0]); break;
            case NVS_TYPE_U16: e = nvs_set_u16(h, key, *(uint16_t *)data); break;
            case NVS_TYPE_I16: e = nvs_set_i16(h, key, *(int16_t *)data); break;
            case NVS_TYPE_U32: e = nvs_set_u32(h, key, *(uint32_t *)data); break;
            case NVS_TYPE_I32: e = nvs_set_i32(h, key, *(int32_t *)data); break;
            case NVS_TYPE_U64: e = nvs_set_u64(h, key, *(uint64_t *)data); break;
            case NVS_TYPE_I64: e = nvs_set_i64(h, key, *(int64_t *)data); break;
            case NVS_TYPE_STR: e = nvs_set_str(h, key, (const char *)data); break;
            case NVS_TYPE_BLOB: e = nvs_set_blob(h, key, data, len); break;
            default: break;
            }
            if (e == ESP_OK) count++;
            nvs_commit(h);
            nvs_close(h);
        }
        free(data);
    }
    fclose(f);
    ESP_LOGW(TAG, "NVS restored from SD: %d entries, %s", count, ok ? "ok" : "incomplete");
    return ok;
}

bool nvsMarked()
{
    nvs_handle_t h;
    if (nvs_open(MARK_NS, NVS_READONLY, &h) != ESP_OK) return false;
    uint8_t v = 0;
    const bool ok = nvs_get_u8(h, "init", &v) == ESP_OK && v == 1;
    nvs_close(h);
    return ok;
}

void markNvs()
{
    nvs_handle_t h;
    if (nvs_open(MARK_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "init", 1);
    nvs_commit(h);
    nvs_close(h);
}

}  // namespace

namespace AppBackup {

bool save()
{
    if (!MyFat::mounted()) return false;
    struct stat st;
    if (stat("/sdcard", &st) != 0) return false;
    mkdirs();
    const bool nvsOk = saveNvs();
    const bool fatOk = copyTree(FFAT_BASE, DIR_FFAT, true);
    MyLog::event(TAG, "Backup to SD: NVS %s, FFat %s", nvsOk ? "ok" : "FAILED", fatOk ? "ok" : "FAILED");
    return nvsOk && fatOk;
}

bool hasBackup()
{
    struct stat st;
    return stat(NVS_FILE, &st) == 0;
}

void restoreIfNeeded(bool sdOk)
{
    // Without the card nothing is marked, so a later boot with the card can still restore.
    if (!sdOk) return;
    if (!nvsMarked()) {
        struct stat st;
        if (stat(NVS_FILE, &st) == 0) {
            MyLog::event(TAG, "NVS has no init marker: restoring settings from SD");
            restoreNvs();
        }
        markNvs();
    }
    if (MyFat::mounted() && !MyFat::exists(FFAT_MARK)) {
        if (isDir(DIR_FFAT)) {
            MyLog::event(TAG, "FFat has no init marker: restoring files from SD");
            copyTree(DIR_FFAT, FFAT_BASE, false);
        }
        FILE *f = fopen(FFAT_MARK, "wb");
        if (f) fclose(f);
    }
}

}  // namespace AppBackup
