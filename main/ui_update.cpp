#include "ui_update.h"

#include <stdio.h>
#include "esp_heap_caps.h"
#include "game_mode.h"
#include "lang.h"
#include "my_theme.h"
#include "my_wifi.h"
#include "ui_metrics.h"

namespace UiUpdate {
namespace {

lv_obj_t *s_status = nullptr;

void refresh(lv_timer_t *)
{
    if (!s_status) return;
    const MyWifi::Info w = MyWifi::info();
    char buf[200];
    snprintf(buf, sizeof(buf), tr(Str::UPDATE_MODE_STATUS), MyWifi::statusText(w.status), w.ip,
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >> 10),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) >> 10),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) >> 10),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >> 10));
    lv_label_set_text(s_status, buf);
}

}  // namespace

void show()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *scr = Theme::screen();
    Theme::header(scr, tr(Str::UPDATE_MODE_TITLE));
    const int32_t m = UiMetrics::marginNormal();
    const int32_t w = UiMetrics::screenW() - 2 * m;
    int32_t y = UiMetrics::headerH() + m;

    lv_obj_t *info = Theme::label(scr, tr(Str::UPDATE_MODE_INFO), &my_font_18, Theme::TEXT);
    lv_label_set_long_mode(info, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(info, w);
    lv_obj_set_pos(info, m, y);
    lv_obj_update_layout(scr);
    y += lv_obj_get_height(info) + m;

    s_status = Theme::label(scr, "", &my_font_18, Theme::ACCENT);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(s_status, w);
    lv_obj_set_pos(s_status, m, y);

    lv_obj_t *exit = Theme::button(scr, tr(Str::UPDATE_MODE_EXIT), w, 56, Theme::MUTED);
    lv_obj_align(exit, LV_ALIGN_BOTTOM_MID, 0, -m);
    lv_obj_add_event_cb(exit, [](lv_event_t *) { GameMode::leaveToNormal(); }, LV_EVENT_CLICKED, nullptr);

    refresh(nullptr);
    lv_timer_create(refresh, 1000, nullptr);
    Theme::loadScreen(scr);
}

lv_obj_t *addEntryButton(lv_obj_t *parent, lv_align_t align, int32_t x, int32_t y)
{
    lv_obj_t *b = Theme::button(parent, tr(Str::UPDATE_MODE_BTN), 170, 40, Theme::GOLD);
    lv_obj_align(b, align, x, y);
    lv_obj_add_event_cb(b, [](lv_event_t *) { GameMode::enterFor("update"); }, LV_EVENT_CLICKED, nullptr);
    return b;
}

}  // namespace UiUpdate
