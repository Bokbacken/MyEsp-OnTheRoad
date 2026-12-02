// supernova_library.cpp - see supernova_library.h
#include "supernova_library.h"

#include <dirent.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <type_traits>
#include <vector>

#include "board_sd.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace SupernovaLibrary {
namespace {

constexpr const char *TAG = "supernova_lib";
constexpr const char *ROOT = "/sdcard/otr/supernova";
constexpr const char *IDX = "/sdcard/otr/supernova/supernova.idx";
constexpr const char *IDX_TMP = "/sdcard/otr/supernova/supernova.tmp";
constexpr size_t MAX_IDX_BYTES = 2 * 1024 * 1024;

SemaphoreHandle_t s_mutex = nullptr;
SupernovaIndex::Library s_lib;
std::atomic<uint32_t> s_gen{0};
std::atomic<bool> s_scannedOnce{false};   // A full scan finished since boot; entering Supernova again does not repeat it
std::map<std::string, uint32_t> s_noMedia;   // Folders without playable media and their time, so rescans skip them
std::atomic<bool> s_scanning{false};
std::atomic<bool> s_rescan{false};
std::atomic<bool> s_catalogError{false};
std::atomic<uint32_t> s_done{0}, s_total{0};
bool s_loaded = false;
bool s_force = false;

bool endsWithExt(const std::string &name, const char *ext)
{
    const size_t extLen = strlen(ext);
    if (name.size() <= extLen) return false;
    const size_t start = name.size() - extLen;
    for (size_t i = 0; i < extLen; i++) {
        char a = name[start + i], b = ext[i];
        if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
        if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
        if (a != b) return false;
    }
    return true;
}

bool loadCache(SupernovaIndex::Library &out)
{
    BoardSd::Guard guard;
    if (!BoardSd::mounted()) return false;
    FILE *f = fopen(IDX, "rb");
    if (!f) return false;
    std::vector<uint8_t> data;
    bool ok = false;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long size = ftell(f);
        if (size > 0 && (size_t)size <= MAX_IDX_BYTES && fseek(f, 0, SEEK_SET) == 0) {
            data.resize((size_t)size);
            ok = fread(data.data(), 1, data.size(), f) == data.size();
        }
    }
    fclose(f);
    return ok && out.decode(data.data(), data.size());
}

void saveCache(const std::vector<uint8_t> &data)
{
    BoardSd::Guard guard;
    if (!BoardSd::mounted()) return;
    FILE *f = fopen(IDX_TMP, "wb");
    if (!f) return;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    if (!ok) {
        remove(IDX_TMP);
        return;
    }
    remove(IDX);   // FATFS does not replace an existing destination
    if (rename(IDX_TMP, IDX) != 0) ESP_LOGW(TAG, "could not store %s", IDX);
}

// Reads the start of the lyrics file for the tags
void readTags(const std::string &path, SupernovaIndex::Tags &tags)
{
    std::vector<char> buf(SupernovaIndex::TAG_SCAN_BYTES);
    size_t n = 0;
    {
        BoardSd::Guard guard;
        if (!BoardSd::mounted()) return;
        FILE *f = fopen(path.c_str(), "rb");
        if (!f) return;
        n = fread(buf.data(), 1, buf.size(), f);
        fclose(f);
    }
    SupernovaIndex::parseTags(buf.data(), n, tags);
}

constexpr const char *SYNC = "/sdcard/otr/supernova/supernova.sync";
constexpr const char *SYNC_TMP = "/sdcard/otr/supernova/supernova.sntmp";
constexpr size_t MAX_SYNC_BYTES = 512 * 1024;
SupernovaSync::Store s_sync;   // Only touched from the LVGL task
bool s_syncLoaded = false;

constexpr const char *PLAYLISTS = "/sdcard/otr/supernova/supernova.pl";
constexpr const char *PLAYLISTS_TMP = "/sdcard/otr/supernova/supernova.pltmp";
constexpr size_t MAX_PLAYLIST_BYTES = 512 * 1024;
std::mutex s_plMutex;
SupernovaPlaylists::Store s_playlists;
bool s_plLoaded = false;

// Caller holds s_plMutex. Without a card the store stays empty and is loaded on a later call.
void loadPlaylistsLocked()
{
    if (s_plLoaded) return;
    BoardSd::TryGuard guard(3000);   // Stays unloaded (and unsaveable) if a scan holds the card
    if (!guard.held() || !BoardSd::mounted()) return;
    s_plLoaded = true;
    FILE *f = fopen(PLAYLISTS, "rb");
    if (!f) return;
    std::string data;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long size = ftell(f);
        if (size > 0 && (size_t)size <= MAX_PLAYLIST_BYTES && fseek(f, 0, SEEK_SET) == 0) {
            data.resize((size_t)size);
            if (fread(&data[0], 1, data.size(), f) != data.size()) data.clear();
        }
    }
    fclose(f);
    s_playlists.decode(data.data(), data.size());
}

bool savePlaylistsLocked()
{
    const std::string data = s_playlists.encode();
    BoardSd::TryGuard guard(3000);
    if (!guard.held() || !BoardSd::mounted() || !BoardSd::ensureDir(ROOT)) return false;
    FILE *f = fopen(PLAYLISTS_TMP, "wb");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    if (!ok) {
        remove(PLAYLISTS_TMP);
        return false;
    }
    remove(PLAYLISTS);
    return rename(PLAYLISTS_TMP, PLAYLISTS) == 0;
}

constexpr int MAX_DEPTH = 3;   // Folder levels below the library root that are searched

struct Dir {
    std::string name;
    uint32_t mtime;
};

// Folder names live in one PSRAM pool: 1100+ std::string entries are small allocations that all land in
// internal RAM and starved Wi-Fi, SD DMA and task creation during a scan.
class DirList {
public:
    void add(const char *name, uint32_t mtime)
    {
        m_items.push_back({(uint32_t)m_pool.size(), mtime});
        m_pool.insert(m_pool.end(), name, name + strlen(name) + 1);
    }
    size_t size() const { return m_items.size(); }
    const char *name(size_t i) const { return m_pool.data() + m_items[i].off; }
    Dir at(size_t i) const { return {name(i), m_items[i].mtime}; }
    void sort()
    {
        const char *base = m_pool.data();
        std::sort(m_items.begin(), m_items.end(),
                  [base](const Item &a, const Item &b) { return strcmp(base + a.off, base + b.off) < 0; });
    }

private:
    struct Item {
        uint32_t off;
        uint32_t mtime;
    };
    KaraIndex::PsVector<char> m_pool;
    KaraIndex::PsVector<Item> m_items;
};

// Playback needs the whole SD bandwidth and little internal RAM: the scan idles while a transfer is open
void waitWhilePlaying()
{
    while (BoardSd::transferActive()) vTaskDelay(pdMS_TO_TICKS(250));
}

// Lists the sub-directories of a path (name and folder time). False if the directory cannot be opened.
template <class F> bool eachDir(const std::string &path, F &&fn)
{
    waitWhilePlaying();
    return BoardSd::listSubdirs(
        path.c_str(),
        [](void *ctx, const char *name, uint32_t mtime) {
            (*static_cast<std::remove_reference_t<F> *>(ctx))(std::string(name), mtime);
            return true;
        },
        &fn);
}
void scanTask(void *)
{
    bool force;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    force = s_force;
    xSemaphoreGive(s_mutex);

    DirList dirs;
    bool ok = false;
    const int64_t listStart = esp_timer_get_time();
    {
        bool rootOk;
        {
            BoardSd::Guard guard;
            rootOk = BoardSd::mounted() && BoardSd::ensureDir(ROOT);
        }
        if (rootOk) {
            const std::string root = ROOT;
            ok = eachDir(root, [&](const std::string &name, uint32_t mtime) {
                dirs.add(name.c_str(), mtime);
                s_done = (uint32_t)dirs.size();   // Shown as progress while listing
            });
            // Sub-folders down to MAX_DEPTH levels, named "Parent>Child>..." (the list grows while it is walked)
            for (size_t i = 0; ok && i < dirs.size(); ++i) {
                const std::string name = dirs.name(i);
                if (std::count(name.begin(), name.end(), '>') + 1 >= MAX_DEPTH) continue;
                if (!force) {
                    // A cached song folder with an unchanged time has no songs below it: skip the slow listing
                    xSemaphoreTake(s_mutex, portMAX_DELAY);
                    const int known = s_lib.find(name.c_str());
                    const bool leaf = known >= 0 && s_lib.mtime((size_t)known) == dirs.at(i).mtime;
                    xSemaphoreGive(s_mutex);
                    if (leaf) continue;
                }
                std::string path = root + "/" + name;
                std::replace(path.begin() + root.size(), path.end(), '>', '/');
                const size_t before = dirs.size();
                const bool opened = eachDir(path, [&](const std::string &sub, uint32_t subTime) {
                    dirs.add((name + ">" + sub).c_str(), subTime);
                    s_done = (uint32_t)dirs.size();
                });
                if (!opened) ESP_LOGW(TAG, "cannot open '%s'", path.c_str());
                else if (name.compare(0, 8, "SingStar") == 0)
                    ESP_LOGI(TAG, "'%s': %u sub-folders", name.c_str(), (unsigned)(dirs.size() - before));
            }
        }
    }
    ESP_LOGI(TAG, "listed %u folders in %lld ms, internal heap %u B free", (unsigned)dirs.size(),
             (long long)((esp_timer_get_time() - listStart) / 1000), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    s_catalogError = !ok;
    dirs.sort();
    s_done = 0;
    s_total = (uint32_t)dirs.size();

    if (ok) {
        // Reuse entries whose folder time is unchanged (the live library stays readable meanwhile)
        SupernovaIndex::Library fresh;
        bool changed = false;
        size_t reused = 0;
        size_t sinceSave = 0;
        bool aborted = false;
        for (size_t di = 0; di < dirs.size(); ++di) {
            const Dir d = dirs.at(di);
            if (fresh.full()) break;
            waitWhilePlaying();
            bool done = false;
            if (!force) {
                xSemaphoreTake(s_mutex, portMAX_DELAY);
                const int i = s_lib.find(d.name.c_str());
                const auto skip = s_noMedia.find(d.name);
                if (skip != s_noMedia.end() && skip->second == (uint32_t)d.mtime) {
                    done = true;
                } else if (i >= 0 && s_lib.mtime((size_t)i) == d.mtime) {
                    fresh.add(s_lib.folder((size_t)i), s_lib.artist((size_t)i), s_lib.title((size_t)i),
                              s_lib.genre((size_t)i), s_lib.language((size_t)i), s_lib.year((size_t)i), d.mtime);
                    done = true;
                    reused++;
                }
                xSemaphoreGive(s_mutex);
            }
            if (!done) {
                const int64_t t0 = esp_timer_get_time();
                Media media;
                bool complete = false;
                SupernovaIndex::Tags tags;
                int64_t t1 = 0;
                bool read = false;
                // A transfer is refused while the card is unmounted or recovering; wait for it, else give up
                for (int wait = 0; !read && wait <= 60; ++wait) {
                    BoardSd::Transfer hold;
                    if (!hold.active) {
                        vTaskDelay(pdMS_TO_TICKS(1000));
                        continue;
                    }
                    {
                        BoardSd::Guard guard;
                        complete = findMedia(folderPath(d.name.c_str()), media);
                    }
                    t1 = esp_timer_get_time();
                    if (complete) readTags(media.lyrics, tags);
                    read = true;
                }
                if (!read) {
                    aborted = true;
                    break;
                }
                if (complete) {
                    changed = true;
                    if (esp_timer_get_time() - t0 > 1000000)
                        ESP_LOGW(TAG, "slow folder '%s': findMedia %lld ms, tags %lld ms", d.name.c_str(),
                                 (long long)((t1 - t0) / 1000), (long long)((esp_timer_get_time() - t1) / 1000));
                    std::string fa, ft;
                    const size_t sep = d.name.rfind('>');
                    SupernovaIndex::namesFromFolder(sep == std::string::npos ? d.name : d.name.substr(sep + 1), fa, ft);
                    fresh.add(d.name.c_str(), tags.artist.empty() ? fa.c_str() : tags.artist.c_str(),
                              tags.title.empty() ? ft.c_str() : tags.title.c_str(), tags.genre.c_str(),
                              tags.language.c_str(), tags.year, d.mtime);
                } else {
                    ESP_LOGI(TAG, "skipped '%s': no playable media", d.name.c_str());
                    xSemaphoreTake(s_mutex, portMAX_DELAY);
                    s_noMedia[d.name] = (uint32_t)d.mtime;
                    xSemaphoreGive(s_mutex);
                }
            }
            s_done++;
            if (!done && ++sinceSave >= 100) {
                // Checkpoint so a reboot during a long first scan keeps the folders done so far
                sinceSave = 0;
                ESP_LOGI(TAG, "checkpoint at %u/%u: internal heap %u B free, largest %u B", (unsigned)s_done.load(),
                         (unsigned)dirs.size(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
                std::vector<uint8_t> part;
                fresh.encode(part);
                saveCache(part);
            }
            vTaskDelay(pdMS_TO_TICKS(10));   // Leave the SD lock and CPU to the web server and UI
        }
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        if (!changed && fresh.size() != s_lib.size()) changed = true;   // Folders were removed
        const bool replace = !aborted && (changed || s_gen.load() == 0);
        if (aborted) ESP_LOGW(TAG, "scan aborted: SD card not available");
        else s_scannedOnce = true;
        if (replace) {
            s_lib = std::move(fresh);
            s_gen++;
        }
        xSemaphoreGive(s_mutex);
        ESP_LOGI(TAG, "scan: %u folders, %u reused, changed=%d", (unsigned)dirs.size(), (unsigned)reused, (int)changed);
        if (changed) {
            std::vector<uint8_t> data;
            xSemaphoreTake(s_mutex, portMAX_DELAY);
            s_lib.encode(data);
            xSemaphoreGive(s_mutex);
            saveCache(data);
        }
    } else {
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_gen++;
        xSemaphoreGive(s_mutex);
    }
    if (s_rescan.exchange(false)) {
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_force = true;
        xSemaphoreGive(s_mutex);
        s_done = 0;
        s_total = 0;
        if (xTaskCreatePinnedToCore(scanTask, "snscan", 8192, nullptr, 1, nullptr, 0) == pdPASS) {
            vTaskDelete(nullptr);
            return;
        }
    }
    s_scanning = false;
    vTaskDelete(nullptr);
}

// File names found by name patterns win; the .txt tags (#AUDIO/#MP3, #INSTRUMENTAL, #VOCALS) fill in
// what is missing. A tag must name a file that exists in the folder (no paths).
void applyAudioTags(const std::string &folder, const std::vector<std::string> &files, Media &song,
                    std::string &vocals)
{
    FILE *f = fopen(song.lyrics.c_str(), "rb");
    if (!f) return;
    std::string buf(SupernovaIndex::TAG_SCAN_BYTES, '\0');
    const size_t n = fread(&buf[0], 1, buf.size(), f);
    fclose(f);
    SupernovaIndex::Tags tags;
    SupernovaIndex::parseTags(buf.data(), n, tags);
    auto resolve = [&](const std::string &name) -> std::string {
        if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos) return "";
        for (const std::string &file : files)
            if (strcasecmp(file.c_str(), name.c_str()) == 0) return folder + "/" + file;
        return "";
    };
    if (song.instrumental.empty()) song.instrumental = resolve(tags.instrumental);
    if (vocals.empty()) vocals = resolve(tags.vocals);
    if (song.audio.empty()) {
        song.audio = resolve(tags.audio);
        if (song.audio.empty()) song.audio = resolve(tags.mp3);
    }
    if (song.instrumental == song.audio || song.instrumental == vocals) song.instrumental.clear();
}

}  // namespace

// Songs in sub-folders are named "Parent>Child"; '>' cannot occur in a FAT name, so it is a safe separator.
std::string folderPath(const char *folderName)
{
    std::string p = std::string(ROOT) + "/" + folderName;
    for (char &c : p) {
        if (c == '>') c = '/';
    }
    return p;
}

SupernovaSync::Store &syncStore()
{
    if (s_syncLoaded) return s_sync;
    BoardSd::Guard guard;
    if (!BoardSd::mounted()) return s_sync;   // Try again once the card is there
    s_syncLoaded = true;
    if (FILE *f = fopen(SYNC, "rb")) {
        std::string data;
        if (fseek(f, 0, SEEK_END) == 0) {
            const long size = ftell(f);
            if (size > 0 && (size_t)size <= MAX_SYNC_BYTES && fseek(f, 0, SEEK_SET) == 0) {
                data.resize((size_t)size);
                if (fread(&data[0], 1, data.size(), f) != data.size()) data.clear();
            }
        }
        fclose(f);
        s_sync.decode(data.data(), data.size());
    }
    return s_sync;
}

bool saveSync()
{
    const std::string data = s_sync.encode();
    BoardSd::Guard guard;
    if (!BoardSd::mounted() || !BoardSd::ensureDir(ROOT)) return false;
    FILE *f = fopen(SYNC_TMP, "wb");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    if (!ok) {
        remove(SYNC_TMP);
        return false;
    }
    remove(SYNC);
    if (rename(SYNC_TMP, SYNC) != 0) {
        ESP_LOGW(TAG, "could not store %s", SYNC);
        return false;
    }
    return true;
}

void readPlaylists(const std::function<void(const SupernovaPlaylists::Store &)> &fn)
{
    std::lock_guard<std::mutex> lock(s_plMutex);
    loadPlaylistsLocked();
    fn(s_playlists);
}

bool editPlaylists(const std::function<bool(SupernovaPlaylists::Store &)> &fn, bool &saved)
{
    std::lock_guard<std::mutex> lock(s_plMutex);
    loadPlaylistsLocked();
    saved = true;
    if (!s_plLoaded) {   // No card: changes could not be kept
        saved = false;
        return false;
    }
    const bool changed = fn(s_playlists);
    if (changed) saved = savePlaylistsLocked();
    return changed;
}

bool findMedia(const std::string &folder, Media &song)
{
    DIR *dir = opendir(folder.c_str());
    if (!dir) return false;
    std::vector<std::string> files;
    while (dirent *entry = readdir(dir)) {
        if (entry->d_name[0] == '.') continue;
        const std::string path = folder + "/" + entry->d_name;
        struct stat st {};
        if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode)) files.emplace_back(entry->d_name);
    }
    closedir(dir);
    std::sort(files.begin(), files.end());
    std::string avi, vocals;
    for (const std::string &file : files) {
        const std::string path = folder + "/" + file;
        if (endsWithExt(file, ".mp3")) {
            std::string low = file;
            for (char &c : low) c = (char)tolower((unsigned char)c);
            if (low.find("[kar") != std::string::npos || low.find("[inst") != std::string::npos) {
                if (song.instrumental.empty()) song.instrumental = path;
            } else if (low.find("[voc") != std::string::npos) {
                if (vocals.empty()) vocals = path;
            } else if (song.audio.empty()) {
                song.audio = path;
            }
        }
        else if (song.mp4.empty() && endsWithExt(file, ".mp4")) song.mp4 = path;
        else if (avi.empty() && endsWithExt(file, ".avi")) avi = path;
        else if (song.lyrics.empty() && endsWithExt(file, ".txt")) song.lyrics = path;
    }
    song.video = !avi.empty() ? avi : song.mp4;
    if (!song.lyrics.empty()) applyAudioTags(folder, files, song, vocals);
    if (song.audio.empty()) song.audio = vocals;
    return !song.video.empty() && !song.lyrics.empty();
}

void start(bool force)
{
    if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) return;
    if (!s_loaded) {
        s_loaded = true;
        SupernovaIndex::Library cached;
        if (loadCache(cached)) {
            xSemaphoreTake(s_mutex, portMAX_DELAY);
            s_lib = std::move(cached);
            s_gen++;
            xSemaphoreGive(s_mutex);
        }
    }
    if (!force && s_scannedOnce.load()) return;
    bool expected = false;
    if (!s_scanning.compare_exchange_strong(expected, true)) {
        if (force) s_rescan = true;   // Run again with force once the current scan ends
        return;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_force = force;
    if (force) s_noMedia.clear();
    xSemaphoreGive(s_mutex);
    s_done = 0;
    s_total = 0;
    if (xTaskCreatePinnedToCore(scanTask, "snscan", 8192, nullptr, 1, nullptr, 0) != pdPASS) {
        s_scanning = false;
        ESP_LOGW(TAG, "scan task failed to start");
    }
}

bool scanning() { return s_scanning.load(); }
void progress(size_t &done, size_t &total)
{
    done = s_done.load();
    total = s_total.load();
}
uint32_t generation() { return s_gen.load(); }
bool catalogError() { return s_catalogError.load(); }

void withLibrary(const std::function<void(const SupernovaIndex::Library &)> &fn)
{
    if (!s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    fn(s_lib);
    xSemaphoreGive(s_mutex);
}

}  // namespace SupernovaLibrary
