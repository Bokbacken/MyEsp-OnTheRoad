#include "game_library.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>
#include <memory>
#include <new>

#include "esp_log.h"
#include "fs_path.h"
#include "game_mode.h"
#include "otr_pc386.h"
#include "ui_chips.h"
#include "ui_keen.h"
#include "ui_loom.h"
#include "ui_pc386.h"
#include "ui_tim.h"

static const char *TAG = "gamelib";

namespace GameLibrary {
namespace {

bool isDir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool readFile(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    const size_t n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = '\0';
    return true;
}

bool folderOk(const char *name)
{
    return name[0] && name[0] != '.' && FsPath::validName(name);
}

bool hasExt(const char *name, const char *ext)
{
    const char *dot = strrchr(name, '.');
    return dot && !strcasecmp(dot, ext);
}

// The only .exe/.com in the folder, or "" when there are none or several.
void soleProgram(const char *dir, char *out, size_t cap)
{
    out[0] = '\0';
    int n = 0;
    if (DIR *d = opendir(dir)) {
        while (const dirent *e = readdir(d)) {
            if (!hasExt(e->d_name, ".exe") && !hasExt(e->d_name, ".com")) continue;
            if (++n == 1) strlcpy(out, e->d_name, cap);
        }
        closedir(d);
    }
    if (n != 1) out[0] = '\0';
}

template <class T>
void sortEntries(std::vector<T> &v)
{
    std::sort(v.begin(), v.end(), [](const T &a, const T &b) {
        if (a.info.sortOrder != b.info.sortOrder) return a.info.sortOrder < b.info.sortOrder;
        return strcasecmp(a.info.title, b.info.title) < 0;
    });
}

}  // namespace

bool load(const char *category, const char *folder, Game &out)
{
    out = Game();
    if (!folderOk(category) || !folderOk(folder)) return false;
    strlcpy(out.category, category, sizeof(out.category));
    strlcpy(out.folder, folder, sizeof(out.folder));
    char dir[300];
    snprintf(dir, sizeof(dir), "%s/%s/%s", kRoot, category, folder);
    if (!isDir(dir)) return false;

    char text[2048];
    char path[400];
    snprintf(path, sizeof(path), "%s/game.ini", dir);
    const bool haveIni = readFile(path, text, sizeof(text));
    GameIni::parseGame(haveIni ? text : "", folder, out.ini);
    GameIni::Game &g = out.ini;
    if (g.unknownKeys) ESP_LOGW(TAG, "%s/%s: unknown key '%s' (+%d)", category, folder, g.firstUnknown, g.unknownKeys - 1);
    if (g.clockRejected) ESP_LOGW(TAG, "%s/%s: clock outside 0.1-8.0 MIPS; using the default", category, folder);
    if (g.badFixes) ESP_LOGW(TAG, "%s/%s: unknown fix= name (%d)", category, folder, g.badFixes);
    if (g.pathRejected) ESP_LOGW(TAG, "%s/%s: execute/optimize path rejected", category, folder);

    if (!g.execute[0]) soleProgram(dir, g.execute, sizeof(g.execute));
    if (!g.type[0] && g.execute[0]) strlcpy(g.type, "dos", sizeof(g.type));   // guessed
    return haveIni || g.execute[0];
}

bool supported(const Game &g)
{
    if (!strcmp(g.ini.type, "chips")) return true;
    if (!strcmp(g.ini.type, "pc386")) return g.ini.img[0][0] || g.ini.img[1][0] || g.ini.img[2][0];
    if (!strcmp(g.ini.type, "keen")) return g.ini.version >= 1 && g.ini.version <= 3;
    if (!strcmp(g.ini.type, "scumm")) return g.ini.gameId[0] ? UiLoom::specGame(g.ini) : UiLoom::libraryGame(g.ini.engine);
    return !strcmp(g.ini.type, "dos") && g.ini.execute[0];
}

std::vector<Category> categories()
{
    std::vector<Category> out;
    DIR *d = opendir(kRoot);
    if (!d) return out;
    while (const dirent *e = readdir(d)) {
        if (!folderOk(e->d_name)) continue;
        char path[300];
        snprintf(path, sizeof(path), "%s/%s", kRoot, e->d_name);
        if (!isDir(path)) continue;
        bool any = false;
        if (DIR *sub = opendir(path)) {
            while (const dirent *s = readdir(sub)) {
                if (!folderOk(s->d_name)) continue;
                char sp[600];
                snprintf(sp, sizeof(sp), "%s/%s", path, s->d_name);
                if (isDir(sp)) { any = true; break; }
            }
            closedir(sub);
        }
        if (!any) continue;
        Category c;
        strlcpy(c.folder, e->d_name, sizeof(c.folder));
        char text[1024];
        char ini[600];
        snprintf(ini, sizeof(ini), "%s/category.ini", path);
        GameIni::parseCategory(readFile(ini, text, sizeof(text)) ? text : "", c.folder, c.info);
        if (c.info.unknownKeys) ESP_LOGW(TAG, "%s/category.ini: unknown key '%s' (+%d)", c.folder, c.info.firstUnknown, c.info.unknownKeys - 1);
        if (!c.info.hidden) out.push_back(c);
    }
    closedir(d);
    sortEntries(out);
    return out;
}

std::vector<Game> games(const char *category)
{
    std::vector<Game> out;
    if (!folderOk(category)) return out;
    char path[300];
    snprintf(path, sizeof(path), "%s/%s", kRoot, category);
    DIR *d = opendir(path);
    if (!d) return out;
    while (const dirent *e = readdir(d)) {
        if (!folderOk(e->d_name)) continue;
        // Game is ~4 KB and the LVGL task stack is small: keep it off the stack.
        std::unique_ptr<Game> g(new Game);
        if (!load(category, e->d_name, *g) || g->ini.hidden) continue;
        out.push_back(*g);
    }
    closedir(d);
    std::vector<size_t> order(out.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&out](size_t x, size_t y) {
        const Game &a = out[x], &b = out[y];
        if (a.ini.sortOrder != b.ini.sortOrder) return a.ini.sortOrder < b.ini.sortOrder;
        return strcasecmp(a.ini.title, b.ini.title) < 0;
    });
    std::vector<Game> sorted;
    sorted.reserve(out.size());
    for (size_t i : order) sorted.push_back(out[i]);
    return sorted;
}

void gameDir(const Game &g, char *out, size_t cap)
{
    snprintf(out, cap, "%s/%s/%s", kRoot, g.category, g.folder);
}

void bootId(const Game &g, char *out, size_t cap)
{
    snprintf(out, cap, "lib:%s/%s", g.category, g.folder);
}

bool parseBootId(const char *id, char *category, size_t catCap, char *folder, size_t folderCap)
{
    if (!id || strncmp(id, "lib:", 4) != 0) return false;
    const char *cat = id + 4;
    const char *slash = strchr(cat, '/');
    if (!slash || slash == cat || !slash[1] || strchr(slash + 1, '/')) return false;
    if (size_t(slash - cat) >= catCap || strlen(slash + 1) >= folderCap) return false;
    memcpy(category, cat, size_t(slash - cat));
    category[slash - cat] = '\0';
    strlcpy(folder, slash + 1, folderCap);
    return true;
}

bool start(const Game &g)
{
    if (!supported(g)) return false;
    char id[100];
    bootId(g, id, sizeof(id));
    return GameMode::enterFor(id);
}

bool run(const char *id)
{
    char cat[48], folder[48];
    if (!parseBootId(id, cat, sizeof(cat), folder, sizeof(folder))) return false;
    // Game and Options hold a whole Layout each (several KB): keep them off the small boot stack.
    std::unique_ptr<Game> gp(new (std::nothrow) Game);
    std::unique_ptr<UiTim::Options> op(new (std::nothrow) UiTim::Options);
    if (!gp || !op) return false;
    Game &g = *gp;
    if (!load(cat, folder, g) || !supported(g)) {
        ESP_LOGW(TAG, "cannot start %s", id);
        return false;
    }
    char dir[300];
    gameDir(g, dir, sizeof(dir));
    if (!strcmp(g.ini.type, "keen")) {
        UiKeen::show(g.ini.version, dir, id);
        return true;
    }
    if (!strcmp(g.ini.type, "scumm")) return g.ini.gameId[0] ? UiLoom::showSpec(g.ini, dir, id) : UiLoom::showLibrary(g.ini.engine, dir, id, &g.ini.layout);
    if (!strcmp(g.ini.type, "chips")) {
        UiChips::show(dir, id);
        return true;
    }
    if (!strcmp(g.ini.type, "pc386")) {
        static char path[3][340];
        for (int i = 0; i < 3; ++i) {
            path[i][0] = '\0';
            if (!g.ini.img[i][0]) continue;
            // Game folder first, then /sdcard/img; ".img" is added when the name has no extension.
            const char *ext = strchr(g.ini.img[i], '.') ? "" : ".img";
            struct stat st;
            snprintf(path[i], sizeof(path[i]), "%s/%s%s", dir, g.ini.img[i], ext);
            if (stat(path[i], &st) != 0) snprintf(path[i], sizeof(path[i]), "/sdcard/img/%s%s", g.ini.img[i], ext);
        }
        otr_pc386_set_images(path[0], path[1], path[2], g.ini.args);
        otr_pc386_set_view(UiPc386::view());
        return otr_pc386_start_test(0);
    }
    UiTim::Options &opt = *op;
    opt.clockIps = g.ini.clockIps;
    opt.fixes = g.ini.fixes;
    strlcpy(opt.args, g.ini.args, sizeof(opt.args));
    strlcpy(opt.optimize, g.ini.optimize, sizeof(opt.optimize));
    opt.buttons = !strcmp(g.ini.controls, "buttons");
    opt.hidePointer = g.ini.hidePointer;
    opt.logLevel = g.ini.logLevel;
    opt.showMips = g.ini.showMips;
    opt.mouseSpeed = g.ini.mouseSpeed;
    opt.extMouseSpeed = g.ini.extMouseSpeed;
    opt.layout = g.ini.layout;
    UiTim::showGame(id, dir, g.ini.execute, opt);
    return true;
}

}  // namespace GameLibrary
