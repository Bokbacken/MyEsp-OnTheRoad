#include "app_config.h"
#include "lang.h"
#include "battery_math.h"
#include "board_pins.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "my_storage.h"
#include "my_sys.h"
#include "my_wifi.h"

static const char *TAG = "cfg";

namespace {
constexpr uint8_t CONFIG_SCHEMA = 1;
constexpr uint8_t NETS_SCHEMA = 1;
constexpr uint8_t KARA_VOICE_SCHEMA = 1;
constexpr const char *DEFAULT_TZ = "CET-1CEST,M3.5.0,M10.5.0/3";
AppConfig g_cfg;
}  // namespace

namespace Config {

void defaults(AppConfig &c)
{
    memset(&c, 0, sizeof(c));
    strcpy(c.hostname, "ontheroad");
    c.brightness = 80;
    c.textSize = TEXT_SIZE_DEFAULT;
    c.screenZoom = SCREEN_ZOOM_DEFAULT;
    c.ledBrightness = 40;
    c.ledEnabled = true;
    c.defaultVariant = 0;
    c.resultProtocolFirst = false;
    c.menuAnimations = true;
    c.rollAnimMs = 800;
    c.maxiSavedRolls = true;
    c.throwMode = 0;
    c.advMode = 0;
    c.soundOn = true;
    c.masterVol = 100;
    c.sfxVol = 60;
    c.musicOn = true;
    c.musicVol = 25;
    c.joyZones = 2;
    c.joySlowMs = 300;
    c.joyFastMs = 150;
    c.joyHoldMs = 300;
    c.joyDiag = 0;
    c.karaRev = 1;
    c.karaRevLvl = 50;
    c.karaCho = 1;
    c.karaChoLvl = 50;
    c.karaVoices = 96;
    c.karaWebStream = 1;
    c.batteryScalePermille = BAT_DEFAULT_SCALE_PERMILLE;
    c.batteryFullMv = BatteryMath::BATTERY_FULL_DEFAULT_MV;
    c.sudokuDeadZone = SUDOKU_DEAD_ZONE_DEFAULT;
    c.sudokuHelpHints = true;
    c.autoUpdateInterval = 2;
    strcpy(c.tz, DEFAULT_TZ);
    strcpy(c.lang, "sv");
}

void begin()
{
    defaults(g_cfg);
    bool migrateKaraVoices = false;
    {
        MyNvs::Handle p(CFG_NVS_NS, true);
        if (!p) {
            ESP_LOGI(TAG, "no stored settings, using defaults");
            return;
        }
        if (p.getU8("schema", 0) == CONFIG_SCHEMA) {
            p.getStr("host", g_cfg.hostname, sizeof(g_cfg.hostname));
            g_cfg.brightness = MySys::clamp<uint8_t>(p.getU8("bl", g_cfg.brightness), 5, 100);
            g_cfg.screenOffSeconds = p.getU16("screen_off", 0);
            g_cfg.ecoSleep = p.getBool("eco_sleep", false);
            g_cfg.powerLog = p.getBool("power_log", false);
            g_cfg.menuAnimations = p.getBool("menu_anim", true);
            g_cfg.textSize = p.getU8("text_size", TEXT_SIZE_DEFAULT);
            g_cfg.screenZoom = p.getU8("screen_zoom", SCREEN_ZOOM_DEFAULT);
            g_cfg.ledBrightness = p.getU8("led_bri", g_cfg.ledBrightness);
            g_cfg.ledEnabled = p.getBool("led_on", g_cfg.ledEnabled);
            g_cfg.defaultVariant = p.getU8("variant", 0);
            if (g_cfg.defaultVariant > 5) g_cfg.defaultVariant = 0;
            g_cfg.resultProtocolFirst = p.getBool("result_protocol", false);
            g_cfg.rollAnimMs = MySys::clamp<uint16_t>(p.getU16("roll_ms", g_cfg.rollAnimMs), 300, 2000);
            g_cfg.maxiSavedRolls = p.getBool("maxi_save", true);
            g_cfg.throwMode = p.getU8("throw_mode", 0) > 1 ? 0 : p.getU8("throw_mode", 0);
            p.getStr("admin_pin", g_cfg.adminPin, sizeof(g_cfg.adminPin));
            p.getStr("tz", g_cfg.tz, sizeof(g_cfg.tz));
            p.getStr("lang", g_cfg.lang, sizeof(g_cfg.lang));
            g_cfg.advMode = p.getU8("adv_mode", 0) > 1 ? 0 : p.getU8("adv_mode", 0);
            g_cfg.rotation = p.getU16("rotation", 0) == 180 ? 180 : 0;
            g_cfg.soundOn = p.getBool("snd_on", g_cfg.soundOn);
            g_cfg.masterVol = p.getU8("master_vol", g_cfg.masterVol);
            g_cfg.sfxVol = p.getU8("sfx_vol", g_cfg.sfxVol);
            g_cfg.musicOn = p.getBool("mus_on", g_cfg.musicOn);
            g_cfg.musicVol = p.getU8("mus_vol", g_cfg.musicVol);
            g_cfg.joyZones = p.getU8("joy_zones", g_cfg.joyZones);
            g_cfg.joySlowMs = p.getU16("joy_slow", g_cfg.joySlowMs);
            g_cfg.joyFastMs = p.getU16("joy_fast", g_cfg.joyFastMs);
            g_cfg.joyHoldMs = p.getU16("joy_hold", g_cfg.joyHoldMs);
            g_cfg.joyDiag = p.getU8("joy_diag", g_cfg.joyDiag);
            p.getStr("kara_sf2", g_cfg.karaFont, sizeof(g_cfg.karaFont));
            p.getStr("adv_sf2", g_cfg.advFont, sizeof(g_cfg.advFont));
            g_cfg.karaFlip = p.getU8("kara_flip", 0) ? 1 : 0;
            g_cfg.karaRev = p.getU8("kara_rev", g_cfg.karaRev);
            g_cfg.karaRevLvl = p.getU8("kara_revl", g_cfg.karaRevLvl);
            g_cfg.karaCho = p.getU8("kara_cho", g_cfg.karaCho);
            g_cfg.karaChoLvl = p.getU8("kara_chol", g_cfg.karaChoLvl);
            g_cfg.karaVoices = p.getU8("kara_voices", g_cfg.karaVoices);
            if (p.getU8("kara_vver", 0) < KARA_VOICE_SCHEMA && g_cfg.karaVoices == 32) {
                g_cfg.karaVoices = 96;
                migrateKaraVoices = true;
            }
            g_cfg.karaWebStream = p.getU8("kara_webstream", g_cfg.karaWebStream) ? 1 : 0;
            g_cfg.batteryScalePermille = p.getU16("bat_scale", g_cfg.batteryScalePermille);
            g_cfg.batteryFullMv = p.getU16("bat_full", BatteryMath::BATTERY_FULL_DEFAULT_MV);
            g_cfg.sudokuDeadZone = p.getU8("sud_dz", g_cfg.sudokuDeadZone);
            g_cfg.sudokuHelpHints = p.getBool("sud_help", g_cfg.sudokuHelpHints);
            g_cfg.autoUpdateInterval = p.getU8("fw_int", p.getBool("fw_chk", true) ? 2 : 0);
            if (g_cfg.autoUpdateInterval > 3) g_cfg.autoUpdateInterval = 2;
            // v0.10.0: the walking speed was halved. Settings saved by v0.9.0 with the
            // old defaults (150/75 ms) are upgraded; customised values are kept.
            if (p.getU8("joy_ver", 1) < 2 && g_cfg.joySlowMs == 150 && g_cfg.joyFastMs == 75) {
                g_cfg.joySlowMs = 300;
                g_cfg.joyFastMs = 150;
            }
        }
    }
    if (!validHostname(g_cfg.hostname)) strcpy(g_cfg.hostname, "ontheroad");
    if (!validAdminPin(g_cfg.adminPin, true)) g_cfg.adminPin[0] = 0;
    if (!validTz(g_cfg.tz)) strcpy(g_cfg.tz, DEFAULT_TZ);
    if (!Lang::valid(g_cfg.lang)) strcpy(g_cfg.lang, "sv");
    sanitize(g_cfg);
    if (migrateKaraVoices) save();
    ESP_LOGI(TAG, "loaded: host=%s bl=%u%% pin=%s", g_cfg.hostname, g_cfg.brightness, g_cfg.adminPin[0] ? "set" : "none");
}

AppConfig &get() { return g_cfg; }
const char *hostname() { return g_cfg.hostname; }

bool save()
{
    sanitize(g_cfg);
    MyNvs::Handle p(CFG_NVS_NS, false);
    if (!p) return false;
    bool ok = p.setU8("schema", CONFIG_SCHEMA);
    p.erase("ap_pass");   // Soft-AP removed in 0.2.0
    ok &= p.setStr("host", g_cfg.hostname);
    ok &= p.setU8("bl", g_cfg.brightness);
    ok &= p.setU16("screen_off", g_cfg.screenOffSeconds);
    ok &= p.setBool("eco_sleep", g_cfg.ecoSleep);
    ok &= p.setBool("power_log", g_cfg.powerLog);
    ok &= p.setBool("menu_anim", g_cfg.menuAnimations);
    ok &= p.setU8("text_size", g_cfg.textSize);
    ok &= p.setU8("screen_zoom", g_cfg.screenZoom);
    ok &= p.setU8("led_bri", g_cfg.ledBrightness);
    ok &= p.setBool("led_on", g_cfg.ledEnabled);
    ok &= p.setU8("variant", g_cfg.defaultVariant);
    ok &= p.setBool("result_protocol", g_cfg.resultProtocolFirst);
    ok &= p.setU16("roll_ms", g_cfg.rollAnimMs);
    ok &= p.setBool("maxi_save", g_cfg.maxiSavedRolls);
    ok &= p.setU8("throw_mode", g_cfg.throwMode);
    ok &= p.setStr("admin_pin", g_cfg.adminPin);
    ok &= p.setStr("tz", g_cfg.tz);
    ok &= p.setStr("lang", g_cfg.lang);
    ok &= p.setU8("adv_mode", g_cfg.advMode);
    ok &= p.setU16("rotation", g_cfg.rotation == 180 ? 180 : 0);
    ok &= p.setBool("snd_on", g_cfg.soundOn);
    ok &= p.setU8("master_vol", g_cfg.masterVol);
    ok &= p.setU8("sfx_vol", g_cfg.sfxVol);
    ok &= p.setBool("mus_on", g_cfg.musicOn);
    ok &= p.setU8("mus_vol", g_cfg.musicVol);
    ok &= p.setU8("joy_zones", g_cfg.joyZones);
    ok &= p.setU16("joy_slow", g_cfg.joySlowMs);
    ok &= p.setU16("joy_fast", g_cfg.joyFastMs);
    ok &= p.setU16("joy_hold", g_cfg.joyHoldMs);
    ok &= p.setU8("joy_diag", g_cfg.joyDiag);
    ok &= p.setU8("joy_ver", 2);
    ok &= p.setStr("kara_sf2", g_cfg.karaFont);
    ok &= p.setStr("adv_sf2", g_cfg.advFont);
    ok &= p.setU8("kara_flip", g_cfg.karaFlip);
    ok &= p.setU8("kara_rev", g_cfg.karaRev);
    ok &= p.setU8("kara_revl", g_cfg.karaRevLvl);
    ok &= p.setU8("kara_cho", g_cfg.karaCho);
    ok &= p.setU8("kara_chol", g_cfg.karaChoLvl);
    ok &= p.setU8("kara_voices", g_cfg.karaVoices);
    ok &= p.setU8("kara_vver", KARA_VOICE_SCHEMA);
    ok &= p.setU8("kara_webstream", g_cfg.karaWebStream);
    ok &= p.setU16("bat_scale", g_cfg.batteryScalePermille);
    ok &= p.setU16("bat_full", g_cfg.batteryFullMv);
    ok &= p.setU8("sud_dz", g_cfg.sudokuDeadZone);
    ok &= p.setBool("sud_help", g_cfg.sudokuHelpHints);
    ok &= p.setU8("fw_int", g_cfg.autoUpdateInterval);
    return p.commit() && ok;
}

bool loadNets(NetList &out)
{
    out.clear();
    bool migrate = false;
    {
        MyNvs::Handle p(CFG_NVS_NS, true);
        if (!p) return true;
        if (p.getU8("nets_v", 0) == NETS_SCHEMA && p.blobSize("nets") == sizeof(NetList)) {
            if (!p.getBlob("nets", &out, sizeof(NetList)) || out.count > NET_LIST_MAX) out.clear();
            for (int i = 0; i < out.count; i++) {   // Defensive termination
                out.items[i].ssid[32] = 0;
                out.items[i].pass[64] = 0;
            }
        } else {
            char ssid[33] = "", pass[65] = "";
            if (p.getStr("sta_ssid", ssid, sizeof(ssid)) && ssid[0]) {
                p.getStr("sta_pass", pass, sizeof(pass));
                out.upsert(ssid, pass);
                migrate = true;
            }
            memset(pass, 0, sizeof(pass));
        }
    }
    if (migrate && saveNets(out)) {
        MyNvs::Handle w(CFG_NVS_NS, false);
        if (w) {
            w.erase("sta_ssid");
            w.erase("sta_pass");
        }
        ESP_LOGI(TAG, "migrated the 0.2.0 network to the saved-network list");
    }
    ESP_LOGI(TAG, "%u saved network(s)", out.count);
    return true;
}

bool saveNets(const NetList &nets)
{
    MyNvs::Handle p(CFG_NVS_NS, false);
    if (!p) return false;
    bool ok = p.setBlob("nets", &nets, sizeof(NetList));
    ok &= p.setU8("nets_v", NETS_SCHEMA);
    return p.commit() && ok;
}

void resetToDefaults()
{
    {
        MyNvs::Handle p(CFG_NVS_NS, false);
        if (p) p.eraseAll();
    }
    defaults(g_cfg);
    MyWifi::forgetAll();
}

bool validWifiPass(const char *pass, bool allowEmpty) { return MyWifi::validPass(pass, allowEmpty); }

bool validHostname(const char *name)
{
    if (!name) return false;
    size_t n = strlen(name);
    if (n == 0 || n > 31 || name[0] == '-' || name[n - 1] == '-') return false;
    for (size_t i = 0; i < n; i++)
        if (!(isalnum((unsigned char)name[i]) || name[i] == '-')) return false;
    return true;
}

bool validAdminPin(const char *pin, bool allowEmpty)
{
    if (!pin) return false;
    size_t n = strlen(pin);
    if (n == 0) return allowEmpty;
    if (n < 4 || n > 8) return false;
    for (size_t i = 0; i < n; i++)
        if (!isdigit((unsigned char)pin[i])) return false;
    return true;
}

bool adminOk(const char *pin)
{
    const char *want = g_cfg.adminPin;
    if (!want[0]) return true;
    if (!pin) return false;
    size_t a = strlen(want), b = strlen(pin);
    uint8_t diff = (uint8_t)(a != b);
    for (size_t i = 0; i < a; i++) diff |= (uint8_t)(want[i] ^ (i < b ? pin[i] : 0));
    return diff == 0;
}

bool validTz(const char *tz)
{
    if (!tz) return false;
    size_t n = strlen(tz);
    if (n < 3 || n >= sizeof(AppConfig::tz)) return false;
    for (size_t i = 0; i < n; i++)
        if (tz[i] < 0x21 || tz[i] > 0x7E) return false;
    return true;
}

bool validScreenOffSeconds(uint16_t seconds)
{
    for (uint16_t option : SCREEN_OFF_SECONDS)
        if (option == seconds) return true;
    return false;
}

bool validKaraVoices(uint8_t voices)
{
    for (uint8_t option : KARA_VOICE_OPTIONS)
        if (option == voices) return true;
    return false;
}

void sanitize(AppConfig &c)
{
    if (!validScreenOffSeconds(c.screenOffSeconds)) {
        ESP_LOGW(TAG, "invalid screen-off timeout %u; disabling", (unsigned)c.screenOffSeconds);
        c.screenOffSeconds = 0;
    }
    if (c.textSize >= TEXT_SIZE_COUNT) c.textSize = TEXT_SIZE_DEFAULT;
    if (c.screenZoom >= SCREEN_ZOOM_COUNT) {
        ESP_LOGW(TAG, "invalid screen zoom %u; using Normal", (unsigned)c.screenZoom);
        c.screenZoom = SCREEN_ZOOM_DEFAULT;
    }
    if (c.sfxVol > 100) c.sfxVol = 100;
    if (c.masterVol > 100) c.masterVol = 100;
    if (c.musicVol > 100) c.musicVol = 100;
    c.joyZones = MySys::clamp<uint8_t>(c.joyZones, 1, 4);
    c.joySlowMs = MySys::clamp<uint16_t>(c.joySlowMs, JOY_MS_MIN, JOY_MS_MAX);
    c.joyFastMs = MySys::clamp<uint16_t>(c.joyFastMs, JOY_MS_MIN, JOY_MS_MAX);
    if (c.joyFastMs > c.joySlowMs) c.joyFastMs = c.joySlowMs;
    c.joyHoldMs = MySys::clamp<uint16_t>(c.joyHoldMs, JOY_HOLD_MIN, JOY_HOLD_MAX);
    if (c.joyDiag > 1) c.joyDiag = 0;
    if (c.karaFlip > 1) c.karaFlip = 0;
    c.karaRev = c.karaRev ? 1 : 0;
    c.karaCho = c.karaCho ? 1 : 0;
    if (c.karaRevLvl > 100) c.karaRevLvl = 50;
    if (c.karaChoLvl > 100) c.karaChoLvl = 50;
    if (!validKaraVoices(c.karaVoices)) c.karaVoices = 96;
    c.karaWebStream = c.karaWebStream ? 1 : 0;
    c.batteryScalePermille = BatteryMath::sanitizeScale(c.batteryScalePermille);
    if (!c.batteryScalePermille) c.batteryScalePermille = BAT_DEFAULT_SCALE_PERMILLE;
    c.batteryFullMv = BatteryMath::sanitizeFullVoltage(c.batteryFullMv);
    c.sudokuDeadZone = MySys::clamp<uint8_t>(c.sudokuDeadZone, SUDOKU_DEAD_ZONE_MIN, SUDOKU_DEAD_ZONE_MAX);
    c.karaFont[sizeof(c.karaFont) - 1] = 0;
    c.advFont[sizeof(c.advFont) - 1] = 0;
}

}  // namespace Config
