#include "my_storage.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <stdlib.h>

#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_vfs_fat.h"
#include "my_log.h"
#include "nvs_flash.h"
#include "wear_levelling.h"

static const char *TAG = "storage";

namespace MyNvs {

bool initFlash()
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS needs erase (%s)", esp_err_to_name(err));
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

Handle::Handle(const char *ns, bool readOnly) : rw_(!readOnly)
{
    ok_ = nvs_open(ns, readOnly ? NVS_READONLY : NVS_READWRITE, &h_) == ESP_OK;
}

Handle::~Handle()
{
    if (!ok_) return;
    if (rw_ && dirty_) nvs_commit(h_);
    nvs_close(h_);
}

uint8_t Handle::getU8(const char *key, uint8_t def) const
{
    uint8_t v = def;
    return ok_ && nvs_get_u8(h_, key, &v) == ESP_OK ? v : def;
}
uint16_t Handle::getU16(const char *key, uint16_t def) const
{
    uint16_t v = def;
    return ok_ && nvs_get_u16(h_, key, &v) == ESP_OK ? v : def;
}
uint32_t Handle::getU32(const char *key, uint32_t def) const
{
    uint32_t v = def;
    return ok_ && nvs_get_u32(h_, key, &v) == ESP_OK ? v : def;
}
uint64_t Handle::getU64(const char *key, uint64_t def) const
{
    uint64_t v = def;
    return ok_ && nvs_get_u64(h_, key, &v) == ESP_OK ? v : def;
}

bool Handle::getStr(const char *key, char *out, size_t cap) const
{
    if (!ok_ || !out || !cap) return false;
    size_t len = 0;
    if (nvs_get_str(h_, key, nullptr, &len) != ESP_OK || len == 0) return false;
    if (len > cap) {   // Too long for the caller: read into a temporary and truncate
        char *tmp = (char *)malloc(len);
        if (!tmp) return false;
        bool ok = nvs_get_str(h_, key, tmp, &len) == ESP_OK;
        if (ok) { memcpy(out, tmp, cap - 1); out[cap - 1] = 0; }
        free(tmp);
        return ok;
    }
    return nvs_get_str(h_, key, out, &len) == ESP_OK;
}

size_t Handle::blobSize(const char *key) const
{
    size_t len = 0;
    return ok_ && nvs_get_blob(h_, key, nullptr, &len) == ESP_OK ? len : 0;
}

bool Handle::getBlob(const char *key, void *out, size_t len) const
{
    size_t have = blobSize(key);
    if (have != len) return false;
    return nvs_get_blob(h_, key, out, &have) == ESP_OK;
}

#define MYNVS_SET(expr)                 \
    if (!ok_ || !rw_) return false;     \
    bool ok = (expr) == ESP_OK;         \
    dirty_ |= ok;                       \
    return ok

bool Handle::setU8(const char *key, uint8_t v) { MYNVS_SET(nvs_set_u8(h_, key, v)); }
bool Handle::setU16(const char *key, uint16_t v) { MYNVS_SET(nvs_set_u16(h_, key, v)); }
bool Handle::setU32(const char *key, uint32_t v) { MYNVS_SET(nvs_set_u32(h_, key, v)); }
bool Handle::setU64(const char *key, uint64_t v) { MYNVS_SET(nvs_set_u64(h_, key, v)); }
bool Handle::setStr(const char *key, const char *v) { MYNVS_SET(nvs_set_str(h_, key, v ? v : "")); }
bool Handle::setBlob(const char *key, const void *d, size_t len) { MYNVS_SET(nvs_set_blob(h_, key, d, len)); }

bool Handle::erase(const char *key)
{
    if (!ok_ || !rw_) return false;
    esp_err_t e = nvs_erase_key(h_, key);
    dirty_ |= e == ESP_OK;
    return e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND;
}

bool Handle::eraseAll() { MYNVS_SET(nvs_erase_all(h_)); }

bool Handle::commit()
{
    if (!ok_ || !rw_) return false;
    dirty_ = false;
    return nvs_commit(h_) == ESP_OK;
}

Usage usage()
{
    nvs_stats_t st{};
    Usage u{};
    if (nvs_get_stats(nullptr, &st) == ESP_OK) {
        u.used = st.used_entries;
        u.free = st.free_entries;
        u.total = st.total_entries;
    }
    return u;
}

}  // namespace MyNvs

namespace MyFat {

enum class Fs { NONE, FAT, LFS };
static Fs s_fs = Fs::NONE;
static bool s_mounted = false;
static char s_base[16] = "";
static char s_label[16] = "";
static int s_maxFiles = 8;
static wl_handle_t s_wl = WL_INVALID_HANDLE;
static int s_corruptEntries = 0;
static int s_totalEntries = 0;

// Observation-only root scan after a successful mount. Counts entries and those whose 8.3 name
// contains non-printable bytes (orphaned/ghost records). Never changes anything on the volume.
static void healthCheck()
{
    s_corruptEntries = 0;
    s_totalEntries = 0;
    DIR *d = opendir(s_base);
    if (!d) {
        ESP_LOGW(TAG, "health check: cannot open %s", s_base);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d)) != nullptr) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        s_totalEntries++;
        bool bad = s_fs == Fs::FAT && e->d_name[0] == 0;
        for (const unsigned char *p = (const unsigned char *)e->d_name; s_fs == Fs::FAT && *p && !bad; ++p) {
            if (*p < 0x20 || *p > 0x7E) bad = true;
        }
        if (bad) s_corruptEntries++;
    }
    closedir(d);
    ESP_LOGI(TAG, "FS health %s: %d entries, %d with invalid names, %llu/%llu kB used",
             s_base, s_totalEntries, s_corruptEntries, usedBytes() >> 10, totalBytes() >> 10);
    if (s_corruptEntries > 0) {
        // Make corruption visible in the diagnostics event log instead of leaving it to chance.
        MyLog::event("storage", "FILESYSTEM_CORRUPT: %d of %d root entries on %s have invalid names",
                     s_corruptEntries, s_totalEntries, s_base);
    }
}

// wl_mount writes metadata even if FatFs cannot mount. Inspect the entire logical
// volume, not that metadata, before deciding whether there is any data to preserve.
static bool volumeErased(wl_handle_t handle)
{
    const size_t size = wl_size(handle);
    if (!size) {
        ESP_LOGE(TAG, "cannot inspect empty/invalid wear-levelled volume");
        return false;
    }
    uint8_t buf[1024];
    for (size_t off = 0; off < size; off += sizeof(buf)) {
        const size_t n = size - off < sizeof(buf) ? size - off : sizeof(buf);
        const esp_err_t err = wl_read(handle, off, buf, n);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "FAT blank-volume check failed at %zu: %s", off, esp_err_to_name(err));
            return false;
        }
        for (size_t i = 0; i < n; ++i) {
            if (buf[i] != 0xFF) return false;
        }
    }
    return true;
}

static bool releaseFailedMount()
{
    if (s_wl == WL_INVALID_HANDLE) return true;
    const esp_err_t err = wl_unmount(s_wl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "FAT failed-mount cleanup failed: %s", esp_err_to_name(err));
        return false;
    }
    s_wl = WL_INVALID_HANDLE;
    return true;
}

static void shutdownHook();
static void restoreBackups();

// Legacy FAT mount. A blank volume is formatted as FAT unless wasBlank is given (then it is only reported).
static bool mountFat(const char *label, const char *base, bool formatIfFail, int maxFiles, bool *wasBlank = nullptr)
{
    if (s_mounted) return true;
    if (!label || !base || !*label || !*base || strlen(label) >= sizeof(s_label) || strlen(base) >= sizeof(s_base)) {
        ESP_LOGE(TAG, "invalid FAT mount target");
        return false;
    }
    // Keep the intended target even when mounting fails, so explicit repair can format it.
    memmove(s_label, label, strlen(label) + 1);
    memmove(s_base, base, strlen(base) + 1);
    s_maxFiles = maxFiles;
    esp_vfs_fat_mount_config_t cfg = {};
    cfg.format_if_mount_failed = formatIfFail;
    cfg.max_files = maxFiles;
    cfg.allocation_unit_size = CONFIG_WL_SECTOR_SIZE;
    if (!releaseFailedMount()) return false;
    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(base, label, &cfg, &s_wl);
    if (err != ESP_OK) {
        const bool blank = err == ESP_FAIL && !formatIfFail &&
                           s_wl != WL_INVALID_HANDLE && volumeErased(s_wl);
        if (!releaseFailedMount()) return false;
        if (blank && wasBlank) {
            *wasBlank = true;
            return false;
        }
        if (blank) {
            MyLog::event(TAG, "FAT '%s' has no data (all logical bytes 0xFF) - formatting", label);
            cfg.format_if_mount_failed = true;
            err = esp_vfs_fat_spiflash_mount_rw_wl(base, label, &cfg, &s_wl);
        }
    }
    if (err != ESP_OK) {
        releaseFailedMount();
        ESP_LOGE(TAG, "FAT mount '%s' failed: %s", label, esp_err_to_name(err));
        return false;
    }
    s_mounted = true;
    s_fs = Fs::FAT;
    static bool hooked = false;
    if (!hooked) hooked = esp_register_shutdown_handler(shutdownHook) == ESP_OK;
    ESP_LOGI(TAG, "FAT '%s' mounted at %s, %llu/%llu kB used", label, base, usedBytes() >> 10, totalBytes() >> 10);
    restoreBackups();
    healthCheck();
    return true;
}

int corruptEntries() { return s_corruptEntries; }
int totalEntries() { return s_totalEntries; }

[[maybe_unused]] static bool formatFat()
{
    if (!s_label[0] || !s_base[0]) {
        ESP_LOGE(TAG, "FAT repair has no configured partition");
        return false;
    }
    const bool wasMounted = s_mounted;
    if (!wasMounted && !releaseFailedMount()) return false;
    // IDF also supports an unmounted volume, but leaves it unmounted afterwards.
    esp_err_t err = esp_vfs_fat_spiflash_format_rw_wl(s_base, s_label);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "FAT format '%s' failed: %s", s_label, esp_err_to_name(err));
        return false;
    }
    ESP_LOGW(TAG, "FAT '%s' reformatted", s_label);
    if (!wasMounted) return mountFat(s_label, s_base, false, s_maxFiles);
    healthCheck();
    return true;
}

bool mounted() { return s_mounted; }
const char *basePath() { return s_base; }

static bool info(uint64_t &total, uint64_t &freeB)
{
    if (!s_mounted) return false;
    if (s_fs == Fs::LFS) {
        size_t t = 0, u = 0;
        if (esp_littlefs_info(s_label, &t, &u) != ESP_OK) return false;
        total = t;
        freeB = t > u ? t - u : 0;
        return true;
    }
    return esp_vfs_fat_info(s_base, &total, &freeB) == ESP_OK;
}

uint64_t totalBytes()
{
    uint64_t t = 0, f = 0;
    return info(t, f) ? t : 0;
}

uint64_t usedBytes()
{
    uint64_t t = 0, f = 0;
    return info(t, f) ? t - f : 0;
}

void path(char *out, size_t cap, const char *rel) { snprintf(out, cap, "%s%s", s_base, rel ? rel : ""); }

bool exists(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0;
}

bool writeAtomic(const char *p, const void *head, size_t headLen, const void *body, size_t bodyLen)
{
    if (!s_mounted) return false;
    char tmp[96];
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = (!headLen || fwrite(head, 1, headLen, f) == headLen) && (!bodyLen || fwrite(body, 1, bodyLen, f) == bodyLen);
    ok = fflush(f) == 0 && ok;
    fsync(fileno(f));
    fclose(f);
    if (!ok) {
        remove(tmp);
        return false;
    }
    // Keep the old file as .bak until the new one is in place, so a reset between the steps loses nothing.
    char bak[96];
    snprintf(bak, sizeof(bak), "%s.bak", p);
    const bool hadOld = exists(p);
    if (hadOld) {
        remove(bak);
        if (rename(p, bak) != 0) {
            ESP_LOGE(TAG, "backup of %s failed", p);
            remove(tmp);
            return false;
        }
    }
    if (rename(tmp, p) != 0) {
        ESP_LOGE(TAG, "rename %s failed", tmp);
        if (hadOld) rename(bak, p);
        return false;
    }
    if (hadOld) remove(bak);
    return true;
}

void recoverInterrupted(const char *p)
{
    char bak[96];
    snprintf(bak, sizeof(bak), "%s.bak", p);
    if (!s_mounted || exists(p) || !exists(bak)) return;
    if (rename(bak, p) == 0) MyLog::event(TAG, "restored %s from its backup (interrupted write)", p);
}

static void restoreBackups()
{
    DIR *d = opendir(s_base);
    if (!d) return;
    char names[8][64];
    int n = 0;
    while (struct dirent *e = readdir(d)) {
        const size_t len = strlen(e->d_name);
        if (len > 4 && len < sizeof(names[0]) && n < 8 && !strcmp(e->d_name + len - 4, ".bak")) { memcpy(names[n], e->d_name, len + 1); n++; }
    }
    closedir(d);
    for (int i = 0; i < n; i++) {
        char full[96];
        const size_t bl = strnlen(s_base, 16);
        memcpy(full, s_base, bl);
        full[bl] = '/';
        const size_t nl = strlen(names[i]) - 4;
        memcpy(full + bl + 1, names[i], nl);
        full[bl + 1 + nl] = 0;
        recoverInterrupted(full);
    }
}

static void shutdownHook()
{
    if (!s_mounted) return;
    MyLog::setEventFile(nullptr);   // Waits for an in-flight event-log write
    esp_err_t err;
    if (s_fs == Fs::LFS) {
        err = esp_vfs_littlefs_unregister(s_label);
    } else {
        err = esp_vfs_fat_spiflash_unmount_rw_wl(s_base, s_wl);
        if (err == ESP_OK) s_wl = WL_INVALID_HANDLE;
    }
    if (err == ESP_OK) {
        s_mounted = false;
        s_fs = Fs::NONE;
    }
    ESP_LOGI(TAG, "flash FS unmounted before restart: %s", esp_err_to_name(err));
}

// ---- LittleFS (copy-on-write, power-loss safe) with one-time migration from the old FAT volume ----

static bool registerHook()
{
    static bool hooked = false;
    if (!hooked) hooked = esp_register_shutdown_handler(shutdownHook) == ESP_OK;
    return hooked;
}

static bool mountLfs(bool format)
{
    esp_vfs_littlefs_conf_t c = {};
    c.base_path = s_base;
    c.partition_label = s_label;
    c.format_if_mount_failed = format;
    const esp_err_t err = esp_vfs_littlefs_register(&c);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "LittleFS mount '%s' failed: %s", s_label, esp_err_to_name(err));
        return false;
    }
    s_mounted = true;
    s_fs = Fs::LFS;
    registerHook();
    ESP_LOGI(TAG, "LittleFS '%s' mounted at %s, %llu/%llu kB used", s_label, s_base, usedBytes() >> 10, totalBytes() >> 10);
    return true;
}

// LittleFS keeps its superblock name at byte 8 of block 0 and 1. Used so a damaged LittleFS volume is never
// probed through wear levelling, which would write its own metadata over the end of the partition.
static bool looksLikeLfs()
{
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, s_label);
    if (!part) return false;
    for (size_t off = 0; off <= 4096; off += 4096) {
        uint8_t b[16];
        if (esp_partition_read(part, off, b, sizeof(b)) == ESP_OK && !memcmp(b + 8, "littlefs", 8)) return true;
    }
    return false;
}

static bool unmountFat()
{
    if (s_fs != Fs::FAT || !s_mounted) return true;
    const esp_err_t err = esp_vfs_fat_spiflash_unmount_rw_wl(s_base, s_wl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "FAT unmount failed: %s", esp_err_to_name(err));
        return false;
    }
    s_wl = WL_INVALID_HANDLE;
    s_mounted = false;
    s_fs = Fs::NONE;
    return true;
}

struct MigEntry {
    char *rel;
    bool dir;
    uint8_t *data;
    size_t size;
};
static constexpr int MIG_MAX_ENTRIES = 256;
static constexpr size_t MIG_MAX_BYTES = 4u << 20;

static void migFree(MigEntry *v, int n)
{
    for (int i = 0; i < n; i++) {
        free(v[i].rel);
        heap_caps_free(v[i].data);
    }
    free(v);
}

static bool migCollect(const char *rel, MigEntry *v, int &n, size_t &bytes)
{
    char dir[160];
    snprintf(dir, sizeof(dir), "%s%s", s_base, rel);
    DIR *d = opendir(dir);
    if (!d) return false;
    bool ok = true;
    while (ok) {
        struct dirent *e = readdir(d);
        if (!e) break;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char child[128], full[192];
        if (snprintf(child, sizeof(child), "%s/%s", rel, e->d_name) >= (int)sizeof(child) || n >= MIG_MAX_ENTRIES) {
            ok = false;
            break;
        }
        snprintf(full, sizeof(full), "%s%s", s_base, child);
        struct stat st;
        if (stat(full, &st) != 0) {
            ok = false;
            break;
        }
        MigEntry &m = v[n];
        m = MigEntry{};
        m.rel = strdup(child);
        if (!m.rel) {
            ok = false;
            break;
        }
        n++;
        if (S_ISDIR(st.st_mode)) {
            m.dir = true;
            ok = migCollect(child, v, n, bytes);
            continue;
        }
        m.size = (size_t)st.st_size;
        bytes += m.size;
        if (bytes > MIG_MAX_BYTES) {
            ok = false;
            break;
        }
        if (!m.size) continue;
        m.data = (uint8_t *)heap_caps_malloc(m.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!m.data) m.data = (uint8_t *)malloc(m.size);
        FILE *f = m.data ? fopen(full, "rb") : nullptr;
        if (!f || fread(m.data, 1, m.size, f) != m.size) ok = false;
        if (f) fclose(f);
    }
    closedir(d);
    return ok;
}

// Copies the FAT contents to RAM, turns the partition into LittleFS and writes everything back.
// If the contents do not fit in RAM or cannot be read, FAT stays mounted and nothing changes.
static bool migrateToLfs()
{
    MigEntry *v = (MigEntry *)calloc(MIG_MAX_ENTRIES, sizeof(MigEntry));
    if (!v) return false;
    int n = 0;
    size_t bytes = 0;
    if (!migCollect("", v, n, bytes)) {
        MyLog::event(TAG, "FAT -> LittleFS migration skipped (content unreadable or over %u kB); staying on FAT", (unsigned)(MIG_MAX_BYTES >> 10));
        migFree(v, n);
        return false;
    }
    MyLog::event(TAG, "migrating %d FAT entries (%u bytes) to LittleFS", n, (unsigned)bytes);
    MyLog::setEventFile(nullptr);
    if (!unmountFat()) {
        migFree(v, n);
        return false;
    }
    if (!mountLfs(true)) {
        MyLog::event(TAG, "LittleFS format failed after FAT unmount; retrying");
        if (!mountLfs(true)) {
            migFree(v, n);
            return false;
        }
    }
    int failed = 0;
    for (int i = 0; i < n; i++) {
        char full[192];
        snprintf(full, sizeof(full), "%s%s", s_base, v[i].rel);
        if (v[i].dir) {
            if (mkdir(full, 0775) != 0) failed++;
            continue;
        }
        FILE *f = fopen(full, "wb");
        bool ok = f && (!v[i].size || fwrite(v[i].data, 1, v[i].size, f) == v[i].size);
        if (f) {
            ok = fflush(f) == 0 && ok;
            ok = fclose(f) == 0 && ok;
        }
        if (!ok) failed++;
    }
    migFree(v, n);
    MyLog::event(TAG, "FAT -> LittleFS migration done, %d of %d entries failed", failed, n);
    return true;
}

static void finishMount()
{
    registerHook();
    restoreBackups();
    healthCheck();
}

bool mount(const char *label, const char *base, bool formatIfFail, int maxFiles)
{
    if (s_mounted) return true;
    if (!label || !base || !*label || !*base || strlen(label) >= sizeof(s_label) || strlen(base) >= sizeof(s_base)) {
        ESP_LOGE(TAG, "invalid flash FS mount target");
        return false;
    }
    memmove(s_label, label, strlen(label) + 1);
    memmove(s_base, base, strlen(base) + 1);
    s_maxFiles = maxFiles;
    if (mountLfs(false)) {
        finishMount();
        return true;
    }
    if (looksLikeLfs()) {
        ESP_LOGE(TAG, "LittleFS volume '%s' is damaged and was left untouched; use Repair internal flash", label);
        return false;
    }
    bool blank = false;
    if (mountFat(label, base, false, maxFiles, &blank)) {
        if (migrateToLfs()) finishMount();
        return true;
    }
    if (blank) {
        MyLog::event(TAG, "flash '%s' has no data - formatting as LittleFS", label);
        if (!mountLfs(true)) return false;
        finishMount();
        return true;
    }
    (void)formatIfFail;   // Never erase a volume that holds unreadable data; explicit repair uses format()
    return false;
}

bool format()
{
    if (!s_label[0] || !s_base[0]) {
        ESP_LOGE(TAG, "flash FS repair has no configured partition");
        return false;
    }
    if (s_mounted && s_fs == Fs::LFS) {
        if (esp_vfs_littlefs_unregister(s_label) != ESP_OK) return false;
        s_mounted = false;
        s_fs = Fs::NONE;
    } else if (s_mounted) {
        if (!unmountFat()) return false;
    } else if (!releaseFailedMount()) {
        return false;
    }
    const esp_err_t err = esp_littlefs_format(s_label);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LittleFS format '%s' failed: %s", s_label, esp_err_to_name(err));
        return false;
    }
    ESP_LOGW(TAG, "flash '%s' reformatted as LittleFS", s_label);
    if (!mountLfs(false)) return false;
    finishMount();
    return true;
}

}  // namespace MyFat
