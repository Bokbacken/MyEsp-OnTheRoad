#include "game_mode.h"

#include <stdio.h>

#include "esp_log.h"
#include "esp_system.h"
#include "my_storage.h"
#include "my_sys.h"

static const char *TAG = "gamemode";

namespace {
const char *NS = "otr_boot";
const char *KEY = "gm";
bool s_active = false;

void reboot()
{
    ESP_LOGI(TAG, "rebooting");
    MySys::delayMs(150);   // Lets the log and the SD writes settle; runs inside the LVGL handler, so no message is drawn
    esp_restart();
}
}  // namespace

namespace GameMode {

bool consumeBootFlag(char *game, size_t cap)
{
    if (!game || !cap) return false;
    game[0] = '\0';
    MyNvs::Handle h(NS, false);
    if (!h) return false;
    const bool have = h.getStr(KEY, game, cap) && game[0];
    if (have) {
        h.erase(KEY);
        h.commit();
    }
    s_active = have;
    return have;
}

bool active() { return s_active; }

bool enterFor(const char *game)
{
    if (s_active) return false;
    MyNvs::Handle h(NS, false);
    if (!h || !h.setStr(KEY, game) || !h.commit()) {
        ESP_LOGW(TAG, "cannot store the boot flag; starting in normal mode");
        return false;
    }
    ESP_LOGI(TAG, "entering game mode: %s", game);
    reboot();
    return true;
}

void leaveToNormal()
{
    if (!s_active) return;
    reboot();
}

}  // namespace GameMode
