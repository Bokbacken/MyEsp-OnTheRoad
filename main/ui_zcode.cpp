#include "ui_zcode.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include "board_sd.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lang.h"
#include "my_textinput.h"
#include "my_theme.h"
#include "otr_zcode.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

namespace UiZcode {
namespace {

constexpr const char *TAG = "zcode";
constexpr const char *ROOT = "/sdcard/otr/zcode";
constexpr const char *SAVES = "/sdcard/otr/zcode/saves";
constexpr size_t LOG_MAX = 12000;

// Interpreter task <-> UI hand-over. The task only appends to s_pending (under s_mutex) and blocks on s_keys.
SemaphoreHandle_t s_mutex = nullptr;
QueueHandle_t s_keys = nullptr;
std::string s_pending;
std::string s_log;
volatile bool s_running = false;
volatile bool s_finished = false;
volatile int s_result = 0;
std::string s_path;
std::vector<std::string> s_games;

lv_obj_t *s_text = nullptr, *s_scroll = nullptr, *s_input = nullptr;

void hostOut(void *, const char *t, size_t n)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_pending.append(t, n);
    xSemaphoreGive(s_mutex);
}

int hostIn(void *)
{
    int c = 0;
    xQueueReceive(s_keys, &c, portMAX_DELAY);
    return c;
}

void gameTask(void *)
{
    const zport_host_t host = {nullptr, hostOut, hostIn};
    s_result = zport_run(s_path.c_str(), SAVES, &host, 60, 24);
    s_finished = true;
    s_running = false;
    vTaskDelete(nullptr);
}

void appendLog(const std::string &t)
{
    s_log += t;
    if (s_log.size() > LOG_MAX) {
        size_t cut = s_log.size() - LOG_MAX;
        const size_t nl = s_log.find('\n', cut);
        s_log.erase(0, nl == std::string::npos ? cut : nl + 1);
    }
}

// Moves new interpreter output into the visible log.
void drain()
{
    std::string got;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    got.swap(s_pending);
    xSemaphoreGive(s_mutex);
    if (got.empty() || !s_text) return;
    appendLog(got);
    lv_label_set_text(s_text, s_log.c_str());
    lv_obj_update_layout(s_scroll);
    lv_obj_scroll_to_y(s_scroll, LV_COORD_MAX, LV_ANIM_OFF);
}

void sendLine(const char *line)
{
    if (!s_running) return;
    drain();
    std::string echo = std::string(line) + "\n";
    appendLog(echo);
    if (s_text) {
        lv_label_set_text(s_text, s_log.c_str());
        lv_obj_update_layout(s_scroll);
        lv_obj_scroll_to_y(s_scroll, LV_COORD_MAX, LV_ANIM_OFF);
    }
    for (const char *p = line; *p; ++p) {
        int c = static_cast<unsigned char>(*p);
        xQueueSend(s_keys, &c, 0);
    }
    int nl = '\n';
    xQueueSend(s_keys, &nl, 0);
}

void stopGame()
{
    if (s_running) {
        int end = -1;
        xQueueReset(s_keys);
        xQueueSend(s_keys, &end, 0);
        for (int i = 0; i < 100 && s_running; ++i) vTaskDelay(pdMS_TO_TICKS(20));
        if (s_running) ESP_LOGW(TAG, "interpreter did not stop in time");
    }
}

bool hasZExt(const char *n)
{
    const size_t len = strlen(n);
    if (len < 4) return false;
    const char *e = n + len - 3;
    return strcasecmp(e, ".z3") == 0 || strcasecmp(e, ".z4") == 0 || strcasecmp(e, ".z5") == 0 ||
           strcasecmp(e, ".z8") == 0;
}

void scanGames()
{
    s_games.clear();
    BoardSd::Guard guard;
    DIR *d = opendir(ROOT);
    if (!d) return;
    while (const dirent *e = readdir(d))
        if (hasZExt(e->d_name) && s_games.size() < 40) s_games.emplace_back(e->d_name);
    closedir(d);
}

void playDone(const char *text, bool confirmed, void *)
{
    if (!confirmed) {
        s_input = nullptr;
        return;
    }
    TextInput::close(s_input);
    s_input = nullptr;
    sendLine(text ? text : "");
}

void quickCommand(lv_event_t *e)
{
    sendLine(static_cast<const char *>(lv_event_get_user_data(e)));
}

void play(const char *file);

void pick()
{
    Theme::setStatusShareAvailable(false);
    s_text = s_scroll = s_input = nullptr;
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::ZCODE_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    scanGames();
    if (s_games.empty()) {
        auto *msg = Theme::label(list, tr(Str::ZCODE_NO_GAMES), &my_font_14);
        lv_obj_set_width(msg, LV_PCT(100));
        lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    } else {
        auto *hint = Theme::label(list, tr(Str::ZCODE_PICK), &my_font_14, Theme::MUTED);
        lv_obj_set_width(hint, LV_PCT(100));
        for (size_t i = 0; i < s_games.size(); ++i) {
            auto *b = Theme::button(list, s_games[i].c_str(), LV_PCT(100), UiMetrics::buttonH(), Theme::GREEN);
            lv_obj_add_event_cb(b, [](lv_event_t *ev) {
                play(s_games[size_t(uintptr_t(lv_event_get_user_data(ev)))].c_str());
            }, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(i)));
        }
    }
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

void play(const char *file)
{
    if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
    if (!s_keys) s_keys = xQueueCreate(160, sizeof(int));
    if (!s_mutex || !s_keys) return;
    stopGame();
    xQueueReset(s_keys);
    s_pending.clear();
    s_log.clear();
    BoardSd::ensureDir(SAVES);
    s_path = std::string(ROOT) + "/" + file;
    s_finished = false;
    s_result = 0;

    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    auto *header = Theme::header(screen, file);
    const int w = UiMetrics::screenW(), h = UiMetrics::screenH();
    const int top = LV_MAX(UiMetrics::titleH(), Theme::headerHeight()) + 4;
    auto *back = Theme::button(header, LV_SYMBOL_LEFT, 32, 32, Theme::MUTED);
    lv_obj_set_pos(back, 6, 6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { stopGame(); pick(); }, LV_EVENT_CLICKED, nullptr);

    // Two rows of command buttons at the bottom, text view above.
    constexpr int COLS = 8, GAP = 3, BTN_H = 34;
    const int btnW = (w - 8 - GAP * (COLS - 1)) / COLS;
    const int rowsH = BTN_H * 2 + GAP + 6;
    s_scroll = lv_obj_create(screen);
    lv_obj_remove_style_all(s_scroll);
    lv_obj_set_pos(s_scroll, 4, top);
    lv_obj_set_size(s_scroll, w - 8, h - top - rowsH);
    lv_obj_add_flag(s_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_scroll, LV_DIR_VER);
    s_text = Theme::label(s_scroll, "", &my_font_14);
    lv_obj_set_width(s_text, w - 16);
    lv_label_set_long_mode(s_text, LV_LABEL_LONG_MODE_WRAP);

    struct Cmd { const char *label; const char *cmd; };
    static const Cmd ROW1[COLS] = {{"N", "n"}, {"S", "s"}, {"E", "e"}, {"W", "w"},
                                   {"Up", "u"}, {"Dn", "d"}, {"Look", "l"}, {"Inv", "i"}};
    static const Cmd ROW2[] = {{"Undo", "undo"}, {"Save", "save"}, {"Load", "restore"}};
    for (int i = 0; i < COLS; ++i) {
        auto *b = Theme::button(screen, ROW1[i].label, btnW, BTN_H, i < 6 ? Theme::TEAL : Theme::ACCENT);
        lv_obj_set_pos(b, 4 + i * (btnW + GAP), h - rowsH + 2);
        lv_obj_add_event_cb(b, quickCommand, LV_EVENT_CLICKED, const_cast<char *>(ROW1[i].cmd));
    }
    const int y2 = h - BTN_H - 4;
    for (int i = 0; i < 3; ++i) {
        auto *b = Theme::button(screen, ROW2[i].label, btnW, BTN_H, Theme::MUTED);
        lv_obj_set_pos(b, 4 + i * (btnW + GAP), y2);
        lv_obj_add_event_cb(b, quickCommand, LV_EVENT_CLICKED, const_cast<char *>(ROW2[i].cmd));
    }
    auto *enter = Theme::button(screen, tr(Str::ZCODE_ENTER), btnW * 2 + GAP, BTN_H, Theme::MUTED);
    lv_obj_set_pos(enter, 4 + 3 * (btnW + GAP), y2);
    lv_obj_add_event_cb(enter, quickCommand, LV_EVENT_CLICKED, const_cast<char *>(""));
    auto *type = Theme::button(screen, tr(Str::ZCODE_TYPE), btnW * 3 + GAP * 2, BTN_H, Theme::GREEN);
    lv_obj_set_pos(type, 4 + 5 * (btnW + GAP), y2);
    lv_obj_add_event_cb(type, [](lv_event_t *) {
        if (s_input) return;
        s_input = TextInput::open(lv_screen_active(), 0, 0, UiMetrics::screenW(), UiMetrics::screenH(),
                                  tr(Str::ZCODE_TYPE), "", 80, false, playDone, nullptr);
    }, LV_EVENT_CLICKED, nullptr);

    auto *timer = lv_timer_create([](lv_timer_t *) {
        drain();
        if (s_finished) {
            s_finished = false;
            appendLog(std::string("\n") + tr(s_result == 0 ? Str::ZCODE_ENDED : Str::ZCODE_LOAD_FAIL) + "\n");
            if (s_text) {
                lv_label_set_text(s_text, s_log.c_str());
                lv_obj_update_layout(s_scroll);
                lv_obj_scroll_to_y(s_scroll, LV_COORD_MAX, LV_ANIM_OFF);
            }
        }
    }, 50, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        auto *t = static_cast<lv_timer_t *>(lv_event_get_user_data(event));
        if (lv_event_get_code(event) == LV_EVENT_DELETE) lv_timer_delete(t);
        else if (lv_event_get_code(event) == LV_EVENT_SCREEN_UNLOAD_START &&
                 lv_event_get_target(event) == lv_event_get_current_target(event))
            s_text = s_scroll = s_input = nullptr;
    }, LV_EVENT_ALL, timer);

    s_running = true;
    if (xTaskCreate(gameTask, "zcode", 12288, nullptr, 3, nullptr) != pdPASS) {
        s_running = false;
        ESP_LOGE(TAG, "cannot start interpreter task");
        appendLog(std::string(tr(Str::ZCODE_LOAD_FAIL)) + "\n");
        lv_label_set_text(s_text, s_log.c_str());
    }
    Theme::loadScreen(screen);
}

}  // namespace

void show() { pick(); }

}  // namespace UiZcode