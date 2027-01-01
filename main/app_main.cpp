// MyEsp-OnTheRoad - Yatzy / Maxi-Yatzy travel console (Waveshare ESP32-P4 4.3" board)
// (ST77922 QSPI 320x480 + capacitive touch, WS2812 LED, Wi-Fi station + web UI).
// ESP-IDF 6.1 + LVGL 9. Build: `idf.py build` (see README.md).
//
// Task layout:
//   core 1  "lvgl"   LVGL timer handler + all UI code (Display::startTask)
//   core 0  "rgb"    LED effects; httpd (web server); Wi-Fi driver
//   main    app_main: boot sequence, then Wi-Fi state machine + clock (MyWifi::loop, MyTime::loop)
#include "otr_pc386.h"
#include "ui_pc386.h"
#include "esp_system.h"
#include "app_backup.h"
#include "ble_textkeys.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app_config.h"
#include "app_players.h"
#include "app_web.h"
#include "app_web_files.h"
#include "board_audio.h"
#include "board_battery.h"
#include "board_sd.h"
#include "otr_log.h"
#include "lang.h"
#include "board_backlight.h"
#include "board_display.h"
#include "board_pins.h"
#include "board_rgb.h"
#include "board_touch.h"
#include "battery_math.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "my_diag.h"
#include "my_log.h"
#include "my_ota.h"
#include "my_rtc.h"
#include "my_storage.h"
#include "my_sys.h"
#include "my_time.h"
#include "my_wifi.h"
#include "hw_profile.h"
#if defined(CONFIG_OTR_HW_PROFILE_P4_43)
#include "host_ota.h"
#endif
#include "ui_boot.h"
#include "fw_update.h"
#include "ui_ota.h"
#include "ui_screen_power.h"
#include "power_history.h"
#include "ui_settings.h"
#include "ui_wifi.h"
#include "ui_yatzy.h"
#include "ui_loom.h"
#include "game_library.h"
#include "screenshot.h"
#include "ui_update.h"
#include "ui_sky.h"
#include "game_mode.h"
#include "ui_multiplayer.h"
#include "my_theme.h"
#include "karaoke.h"

static const char *TAG = "main";

// Wi-Fi status -> RGB LED: pulsing blue = connecting, green = connected, red = failed, off = idle.
static void onWifiStatus(MyWifi::Status s)
{
    switch (s) {
    case MyWifi::Status::SEARCHING:
    case MyWifi::Status::CONNECTING:
        Rgb::setBase(0, 60, 200);
        Rgb::setPulse(true);
        break;
    case MyWifi::Status::CONNECTED:
        Rgb::setPulse(false);
        Rgb::setBase(0, 160, 40);
        MyTime::onNetworkUp();   // NTP
        break;
    case MyWifi::Status::FAILED:
    case MyWifi::Status::ERROR:
        Rgb::setPulse(false);
        Rgb::setBase(180, 0, 0);
        break;
    default:
        Rgb::setPulse(false);
        Rgb::setBase(0, 0, 0);
        break;
    }
}

// Full-screen colour test straight on the panel, synchronised with the LED.
static void colourTest(bool displayOk)
{
    struct Step { uint16_t rgb565; uint8_t r, g, b; };
    static const Step steps[] = {{0xF800, 255, 0, 0}, {0x07E0, 0, 255, 0}, {0x001F, 0, 0, 255}, {0xFFFF, 255, 255, 255}};
    for (const Step &s : steps) {
        Rgb::setBase(s.r, s.g, s.b);
        if (displayOk) Display::fillScreen(s.rgb565);
        MySys::delayMs(250);
    }
    Rgb::setBase(0, 0, 0);
    if (displayOk) Display::fillScreen(0x10C5);   // Theme background (#101B2B) in RGB565
}

// Background Wi-Fi roaming scans must not run during OTA or while files are being transferred
// Boot-time heap trace: shows which init step consumes internal RAM or splits the largest free block.
static void memMark(const char *step)
{
    ESP_LOGI("memstep", "%-14s internal free %u largest %u, DMA largest %u, PSRAM free %u", step,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

// One-off inventory of internal RAM vs PSRAM and of every task's stack placement, logged once after boot.
static void logMemoryInventory()
{
    const struct { const char *name; uint32_t caps; } kinds[] = {
        {"internal", MALLOC_CAP_INTERNAL}, {"DMA", MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL}, {"PSRAM", MALLOC_CAP_SPIRAM}};
    for (const auto &k : kinds)
        ESP_LOGI("meminv", "%s: total %u free %u largest %u min free %u", k.name,
                 (unsigned)heap_caps_get_total_size(k.caps), (unsigned)heap_caps_get_free_size(k.caps),
                 (unsigned)heap_caps_get_largest_free_block(k.caps), (unsigned)heap_caps_get_minimum_free_size(k.caps));
    const UBaseType_t count = uxTaskGetNumberOfTasks();
    auto *tasks = (TaskStatus_t *)heap_caps_malloc(count * sizeof(TaskStatus_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!tasks) return;
    const UBaseType_t n = uxTaskGetSystemState(tasks, count, nullptr);
    uint32_t internalStacks = 0;
    for (UBaseType_t i = 0; i < n; i++) {
        const bool internal = esp_ptr_internal(tasks[i].pxStackBase);
        char core[16];
        if (tasks[i].xCoreID == tskNO_AFFINITY) snprintf(core, sizeof(core), "any");
        else snprintf(core, sizeof(core), "%d", (int)tasks[i].xCoreID);
        ESP_LOGI("meminv", "task %-16s core %-3s prio %u stack %s, high-water free %u B", tasks[i].pcTaskName, core,
                 (unsigned)tasks[i].uxCurrentPriority, internal ? "internal" : "PSRAM",
                 (unsigned)tasks[i].usStackHighWaterMark);
        if (internal) internalStacks++;
    }
    ESP_LOGI("meminv", "%u tasks, %u with internal stack", (unsigned)n, (unsigned)internalStacks);
    free(tasks);
}

static bool otaBusy() { return MyOta::busy() || AppWebFiles::busy(); }

static Theme::BatteryIndicator batteryIndicator()
{
    const BoardBattery::Status status = BoardBattery::status();
    uint16_t batteryMv = 0;
    uint8_t percent = 0;
    const uint16_t scale = Config::get().batteryScalePermille;
    if (status.powerManaged)
        return {status.sampleValid && status.batteryConnected && status.pmicPercentValid, status.pmicPercent};
    const bool voltageValid = BoardBattery::voltageMillivolts(scale, batteryMv);
    return {voltageValid && BatteryMath::estimatePercent(batteryMv, Config::get().batteryFullMv, percent), percent};
}

static Theme::StatusInfo statusInfo()
{
    const MyWifi::Info wifi = MyWifi::info();
    return {Config::get().soundOn, wifi.status != MyWifi::Status::OFF, wifi.connected,
            (uint8_t)(wifi.connected ? MyWifi::signalBars(wifi.rssi) : 0)};
}

static void showStatusMessage(const char *text)
{
    lv_obj_t *box = lv_msgbox_create(nullptr);
    lv_msgbox_add_text(box, text);
    lv_msgbox_add_close_button(box);
    Theme::msgboxFonts(box);
}

static void showPowerMessage(UiScreenPower::PowerMessage message)
{
    const Str text = message == UiScreenPower::PowerMessage::CANCELLED ? Str::POWER_OFF_CANCELLED :
                     Str::POWER_OFF_FAILED;
    showStatusMessage(tr(text));
}

static void statusOpenMenu()
{
    UiSettings::prepareForMenuNavigation();
    UiSettings::show();
}
static void statusToggleSound()
{
    if (!UiSettings::toggleSound()) showStatusMessage(tr(Str::SET_SAVE_FAILED));
}
static void statusOpenSoundSettings()
{
    UiSettings::prepareForMenuNavigation();
    UiSettings::show();
}
static void statusOpenShare()
{
    Theme::setStatusShareAvailable(false);
    UiMultiplayer::show();
}
static void statusTogglePowerSaving()
{
    if (!UiSettings::togglePowerSaving()) {
        showStatusMessage(tr(Str::SET_SAVE_FAILED));
        return;
    }
    showStatusMessage(tr(Config::get().ecoSleep ? Str::STATUS_POWER_ON : Str::STATUS_POWER_OFF));
}

static void checkLowBatteryAlert(uint32_t now)
{
    static uint32_t lastBeep = 0;
    const Theme::BatteryIndicator battery = batteryIndicator();
    if (BatteryMath::lowBatteryAlertDue(battery.percentValid, battery.percent, Config::get().soundOn, now, lastBeep))
        Audio::play(Sound::Sfx::CLICK);
}

extern "C" void app_main(void)
{
    // --- Core services: NVS, log capture, filesystem, settings, clock, diagnostics ---
    MyNvs::initFlash();
    char gameId[100];   // a short id, or lib:<category>/<game> for the SD card game library
    const bool gameMode = GameMode::consumeBootFlag(gameId, sizeof(gameId));   // One-shot: a crash returns to normal mode
    const bool updateMode = gameMode && !strcmp(gameId, "update");   // Lean boot: Wi-Fi + web + OTA upload only
    const bool lean = gameMode && !updateMode;   // Game mode proper: no network at all
    memMark("boot start");
    MyLog::begin();
    memMark("after MyLog");
    otr_log_init();   // v0.13.7: 64 KB byte ring + SD rotation, chained after MyLog
    ESP_LOGI(TAG, "=== %s v%s ===", FW_NAME, FW_VERSION);
    bool fsOk = MyFat::mount("ffat", "/ffat", false);   // Never erase profiles on a mount failure.
    if (fsOk) MyLog::setEventFile("/ffat/events.log", 256 * 1024);
    const bool sdOk = BoardSd::begin();   // microSD at /sdcard (4-bit, 1-bit fallback); optional
    memMark("after BoardSd");
    if (sdOk) {   // Measurement run of the x86 PC track: a file /sdcard/otr/pc386.test (optionally holding the seconds) starts it once
        static const char *const marker = "/sdcard/otr/pc386.test";
        FILE *mf = fopen(marker, "rb");
        // The guest runs in game mode (no network, more free memory, a clean ESP part afterwards); the marker survives the reboot.
        if (mf && !gameMode) {
            fclose(mf);
            mf = nullptr;
            GameMode::enterFor("pc386");
        }
        if (mf) {
            int secs = 0;
            if (fscanf(mf, "%d", &secs) != 1 || secs < 10 || secs > 600) secs = 60;
            // Optional lines 2 and 3: floppy file name (B:) and the command to run from it
            char img[48] = "", cmd[32] = "";
            if (fscanf(mf, " %47[A-Za-z0-9_.-] %31[A-Za-z0-9_.-]", img, cmd) < 1) img[0] = 0;
            fclose(mf);
            otr_pc386_set_job(img, cmd);
            remove(marker);
            otr_pc386_set_view(UiPc386::view());
            otr_pc386_start_test(secs);
        }
    }
    // A moved FFat partition can leave unrelated old bytes there: with an SD backup at hand, format it so the restore can run.
    if (!fsOk && sdOk && AppBackup::hasBackup()) fsOk = MyFat::format();
    AppBackup::restoreIfNeeded(sdOk);   // New partition or erased NVS: refill from the SD backup first
    Config::begin();
    memMark("after Config");
    Theme::setBatteryIndicatorReader(batteryIndicator);
    Theme::setStatusInfoReader(statusInfo);
    Theme::setStatusActions({statusOpenMenu, statusToggleSound, statusOpenSoundSettings,
                             statusTogglePowerSaving, statusOpenShare});
    BoardBattery::begin();
    const AppConfig &cfg = Config::get();
    Lang::setLang(cfg.lang);
    MyTime::begin(CFG_NVS_NS, "clk_t", cfg.tz);   // Same key as the Arduino builds
    MyDiag::begin("otr_diag", FW_NAME, FW_VERSION);
    AppWeb::registerDiag();

    // --- Board ---
    Rgb::begin();
    Rgb::setBrightness(cfg.ledBrightness);
    Rgb::setEnabled(cfg.ledEnabled);
    Backlight::begin(0);   // Dark until the panel holds a defined image

    Display::setRotation(cfg.rotation == 180);   // Sent as MADCTL with the init sequence (v0.5.6)
    Touch::setRotation(cfg.rotation == 180);
    bool displayOk = Display::begin();
    BleTextKeys::init();
    memMark("after Display");
    const bool panelOk = Display::panelOk();
    ESP_LOGI(TAG, "display %s (panel %s%s%s)", displayOk ? "ok" : "FAILED", panelOk ? "ok" : "FAILED",
             displayOk ? "" : ", reason: ", Display::failReason());
    if (panelOk) {
        // Light the panel as soon as it accepted the init sequence, even if LVGL failed afterwards,
        // so the colour test below is visible.
        Display::fillScreen(0x0000);
        Backlight::set(cfg.brightness < 40 ? 40 : cfg.brightness);
    }
    // A software restart (entering or leaving a game, settings, update) skips the ~1 s colour test.
    const bool softReboot = esp_reset_reason() == ESP_RST_SW;
    if (!softReboot) colourTest(panelOk);
    else if (panelOk) Display::fillScreen(0x10C5);
    if (panelOk) Backlight::set(cfg.brightness);
    if (!displayOk) {
        // No usable display: blink a fault code on the LED (3 x red = panel, 3 x magenta = LVGL),
        // then light the backlight anyway so a dead panel shows as a lit grey/white screen.
        const bool lvglFault = panelOk;
        for (int i = 0; i < 3; i++) {
            Rgb::setBase(lvglFault ? 160 : 200, 0, lvglFault ? 160 : 0);
            MySys::delayMs(300);
            Rgb::setBase(0, 0, 0);
            MySys::delayMs(300);
        }
        Backlight::set(100);
        Rgb::setBase(lvglFault ? 40 : 60, 0, lvglFault ? 40 : 0);   // Stays dim red/magenta
    }
    if (displayOk) Rgb::setBase(0, 0, 25);   // Dim blue: touch / UI stage
    const bool touchOk = displayOk && Touch::begin();   // Registers the LVGL pointer device
    memMark("after Touch");
    ESP_LOGI(TAG, "touch %s", touchOk ? "ok" : "not found");
    if (displayOk && !Display::ok()) {
        displayOk = false;
        ESP_LOGE(TAG, "display failed during touch recovery: %s", Display::failReason());
    }

    if (displayOk) {
        UiSettings::applyTextSize();
        memMark("before UiBoot");
        UiBoot::show();
        memMark("after UiBoot");
        Display::startTask();
        memMark("after LVGL task");
    }

    // --- Self-test checklist ---
    {
        char buf[48];
        snprintf(buf, sizeof(buf), "%d x %d, %s, LVGL 9", LCD_H_RES, LCD_V_RES, LCD_BUS_DESC);
        UiBoot::set(UiBoot::Item::DISP, displayOk ? UiBoot::State::OK : UiBoot::State::FAIL,
                    displayOk ? buf : Display::failReason());
    }
    UiBoot::setProgress(20);
    {
        Touch::Info ti = Touch::info();
        char buf[48];
        snprintf(buf, sizeof(buf), "fw %u, %u x %u", ti.fwVersion, ti.maxX, ti.maxY);
        UiBoot::set(UiBoot::Item::TOUCH, touchOk ? UiBoot::State::OK : UiBoot::State::FAIL,
                    touchOk ? buf : tr(Str::BOOT_TOUCH_NO_REPLY));
    }
    UiBoot::setProgress(35);
    {
        const size_t total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
        char buf[48];
        snprintf(buf, sizeof(buf), tr(Str::BOOT_PSRAM_INFO), (unsigned)(total >> 10),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >> 10));
        UiBoot::set(UiBoot::Item::PSRAM, total ? UiBoot::State::OK : UiBoot::State::FAIL, total ? buf : tr(Str::BOOT_PSRAM_MISSING));
    }
    {
        uint8_t addrs[16];
        int n = Touch::scanResults(addrs, 16);
        char buf[64] = "";
        size_t used = 0;
        for (int i = 0; i < n && used < sizeof(buf) - 6; i++)
            used += snprintf(buf + used, sizeof(buf) - used, "%s0x%02X", i ? " " : "", addrs[i]);
        UiBoot::set(UiBoot::Item::I2C, n > 0 ? UiBoot::State::OK : UiBoot::State::FAIL, n > 0 ? buf : tr(Str::BOOT_NO_DEVICES));
    }
    // Board-selected RTC: function test, then it becomes the boot clock source.
    {
        time_t t = 0;
        const bool rtcOk = MyRtc::begin(Touch::bus(), &t);
        const MyRtc::Status rs = MyRtc::status();
        char buf[72];
        if (rtcOk) {
            MyTime::setFromRtc(t);
            struct tm tm;
            gmtime_r(&t, &tm);
            int n = snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d UTC", tm.tm_year + 1900, tm.tm_mon + 1,
                             tm.tm_mday, tm.tm_hour, tm.tm_min);
            if (MyRtc::temperatureAvailable() && n > 0 && n < (int)sizeof(buf))
                snprintf(buf + n, sizeof(buf) - n, ", %.1f °C", (double)rs.tempC);
        } else if (rs.state == MyRtc::State::MISSING) {
            snprintf(buf, sizeof(buf), "%s", tr(Str::BOOT_RTC_MISSING));
        } else {
            snprintf(buf, sizeof(buf), "%s", MyRtc::stateText(rs.state));
        }
        bool waiting = false;
#if defined(CONFIG_OTR_HW_PROFILE_P4_43)
        waiting = !MyRtc::temperatureAvailable() && rs.present && rs.ticking &&
                  rs.state == MyRtc::State::TIME_INVALID;
#endif
        UiBoot::set(UiBoot::Item::RTC, rtcOk ? UiBoot::State::OK :
                    waiting ? UiBoot::State::WAITING : UiBoot::State::FAIL, buf);
        if (!rtcOk && !waiting) {   // 2 x orange blink on the LED
            for (int i = 0; i < 2; i++) {
                Rgb::setBase(200, 70, 0);
                MySys::delayMs(180);
                Rgb::setBase(0, 0, 0);
                MySys::delayMs(180);
            }
            if (displayOk) Rgb::setBase(0, 0, 25);
        }
    }
    memMark("after RTC");
    // Sound: ES8311 on the same bus. Amplifier stays off unless the codec came up cleanly.
    {
        memMark("before Audio");
        const bool audioOk = Audio::begin(Touch::bus());
        memMark("after Audio");
        Audio::setVolumes(cfg.soundOn, cfg.sfxVol, cfg.musicOn, cfg.musicVol);
        Audio::setMasterVolume(cfg.masterVol);
        ESP_LOGI(TAG, "audio %s", audioOk ? "ok" : "not available");
    }
    UiBoot::setProgress(50);

    // Storage: FFat (mounted above) + player registry
    {
        bool ok = fsOk && Players::begin();
        memMark("after Players");
        char buf[64];
        int len = snprintf(buf, sizeof(buf), tr(Str::BOOT_FS_INFO),
                           (unsigned)((MyFat::totalBytes() - MyFat::usedBytes()) >> 10), Players::count());
        if (len > 0 && len < (int)sizeof(buf)) {
            if (sdOk) snprintf(buf + len, sizeof(buf) - len, tr(Str::BOOT_SD_FREE), (unsigned)(BoardSd::info().freeBytes >> 20));
            else snprintf(buf + len, sizeof(buf) - len, "%s", tr(Str::BOOT_SD_NONE));
        }
        if (!ok) {
            const BoardSd::Info sd = BoardSd::info();
            snprintf(buf, sizeof(buf), "%s", tr(Str::BOOT_FS_FAIL));
            const size_t n = strlen(buf);
            if (sd.mounted && n < sizeof(buf))
                snprintf(buf + n, sizeof(buf) - n, tr(Str::BOOT_SD_FREE), (unsigned)(sd.freeBytes >> 20));
        }
        UiBoot::set(UiBoot::Item::STORAGE, ok ? UiBoot::State::OK : UiBoot::State::FAIL, buf);
    }
    UiBoot::setProgress(55);

    if (displayOk) Rgb::setBase(25, 18, 0);   // Dim amber: Wi-Fi / web stage
    UiBoot::set(UiBoot::Item::WIFI, UiBoot::State::RUNNING);
    UiBoot::setStatus(tr(Str::BOOT_STARTING_WIFI));
    MyWifi::Hooks hooks;
    hooks.hostname = Config::hostname;
    hooks.loadNets = Config::loadNets;
    hooks.saveNets = Config::saveNets;
    hooks.busy = otaBusy;
    hooks.onStatus = onWifiStatus;
    hooks.mdnsTxtFw = FW_VERSION;
    const bool wifiOk = !lean && MyWifi::begin(hooks);   // STA only; connects to saved networks in the background
    memMark("after MyWifi");
#if defined(CONFIG_OTR_HW_PROFILE_P4_43)
    if (!lean && HwProfile::active().hasHostRadio) HostOta::cacheVersionInfo();
#endif
    if (lean) UiBoot::set(UiBoot::Item::WIFI, UiBoot::State::SKIP, tr(Str::BOOT_GAME_MODE));
    else {
        char buf[72];
        if (MyWifi::hasSavedCredentials()) snprintf(buf, sizeof(buf), tr(Str::BOOT_WIFI_SAVED), MyWifi::savedCount());
        else snprintf(buf, sizeof(buf), "%s", tr(Str::BOOT_WIFI_NONE));
        UiBoot::State wifiState = wifiOk ? UiBoot::State::OK : UiBoot::State::FAIL;
#if defined(CONFIG_OTR_HW_PROFILE_P4_43)
        if (wifiOk && HwProfile::active().hasHostRadio) {
            const HostOta::VersionInfo &versions = HostOta::versionInfo();
            if (versions.known) {
                snprintf(buf, sizeof(buf), "Host %.10s / C6 %.10s%s", versions.host, versions.coprocessor,
                         versions.match ? "" : " · Uppdatera → ESP32-C6 Host-radio");
                if (!versions.match) wifiState = UiBoot::State::WARN;
            } else {
                snprintf(buf, sizeof(buf), "Okänd · Uppdatera → ESP32-C6 Host-radio");
                wifiState = UiBoot::State::WARN;
            }
        }
#endif
        UiBoot::set(UiBoot::Item::WIFI, wifiState, wifiOk ? buf : tr(Str::BOOT_WIFI_FAIL));
    }
    UiBoot::setProgress(75);

    AppWeb::onConfigChanged(UiSettings::applyHardware);
    const bool webOk = wifiOk && AppWeb::begin();
    memMark("after AppWeb");
    if (lean) UiBoot::set(UiBoot::Item::WEB, UiBoot::State::SKIP, tr(Str::BOOT_GAME_MODE));
    else {
        char buf[64];
        snprintf(buf, sizeof(buf), tr(Str::BOOT_WEB_INFO), cfg.hostname);
        UiBoot::set(UiBoot::Item::WEB, webOk ? UiBoot::State::OK : UiBoot::State::FAIL, webOk ? buf : tr(Str::BOOT_WEB_FAIL));
    }
    UiBoot::setProgress(100);

    if (displayOk && !(wifiOk && MyWifi::hasSavedCredentials())) Rgb::setBase(0, 0, 0);   // Else Wi-Fi status owns the LED
    const int fails = UiBoot::failures();
    UiBoot::setStatus(fails ? tr(Str::BOOT_FAILURES) : tr(Str::BOOT_DONE));
    ESP_LOGI(TAG, "boot done in %u ms, %d failure(s)", (unsigned)MySys::millis(), fails);
    // A new OTA image confirms itself once the boot sequence completed without crashing
    // (a crash before this point makes the bootloader return to the previous image).
    if (MyOta::pendingVerify()) MyOta::markValid();
    if (gameMode) {
        // Measuring point for the memory the game gets without the network stack
        ESP_LOGI(TAG, "%s mode '%s': internal free %u largest %u, DMA largest %u, PSRAM free %u", updateMode ? "update" : "game", gameId,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    }
    MySys::delayMs(fails ? 5000 : (gameMode || softReboot) ? 300 : 1500);

    if (displayOk) {
        // Saved network -> connect screen (auto-connect already running), otherwise the network list.
        // Both lead to the main menu (Avbryt / success), so the games work without Wi-Fi.
        DisplayLock lock;
        Screenshot::begin();
        if (gameMode) {
            if (updateMode) {
                UiUpdate::show();
                UiOta::begin();
                memMark("after UiOta");
            }
            else if (!strcmp(gameId, "sky")) UiSky::show();
            else if (!strncmp(gameId, "lib:", 4)) { if (!GameLibrary::run(gameId)) UiYatzy::showMenu(); }
            else if (!strcmp(gameId, "loom")) UiLoom::show();
            else if (!strcmp(gameId, "tentacle")) UiLoom::showTentacle();
            else if (!strcmp(gameId, "monkey")) UiLoom::showMonkey(1);
            else if (!strcmp(gameId, "monkey2")) UiLoom::showMonkey(2);
            else if (!strcmp(gameId, "zak")) UiLoom::showZak();
            else if (!strcmp(gameId, "sq1")) UiLoom::showSq1();
            else if (!strcmp(gameId, "sq2")) UiLoom::showSq2();
            else if (!strcmp(gameId, "pq1")) UiLoom::showPq1();
            else if (!strcmp(gameId, "pq2")) UiLoom::showPq2();
        else if (!strcmp(gameId, "sq3")) UiLoom::showSq3();
    else if (!strcmp(gameId, "pq3")) UiLoom::showPq3();
    else if (!strcmp(gameId, "lb1")) UiLoom::showLb1();
    else if (!strcmp(gameId, "lb2")) UiLoom::showLb2();
    else if (!strcmp(gameId, "drbrain")) UiLoom::showDrb();
    else if (!strcmp(gameId, "mh1")) UiLoom::showMh1();
    else if (!strcmp(gameId, "mh2")) UiLoom::showMh2();
     else if (!strcmp(gameId, "goldrush")) UiLoom::showGoldRush();
    else if (!strcmp(gameId, "sq5")) UiLoom::showSq5();
    else if (!strcmp(gameId, "sq4")) UiLoom::showSq4();
    else if (!strcmp(gameId, "sq1vga")) UiLoom::showSq1Vga();
            else if (!strcmp(gameId, "pc386")) { /* the guest task started above opens its own screen and leaves game mode itself */ }
            else UiYatzy::showMenu();   // Unknown id: showMenu returns to normal mode
        } else {
            if (wifiOk && MyWifi::hasSavedCredentials()) UiWifi::showConnecting(MyWifi::savedSsid(), nullptr, true);
            else if (wifiOk) UiWifi::showNetworks();
            else UiYatzy::showMenu();
            UiOta::begin();
            FwUpdate::begin();
        }
        UiScreenPower::setPowerMessageHandler(showPowerMessage);
        UiScreenPower::begin();
    }

    PowerHistory::begin();
    uint32_t lastRtcCheck = MySys::millis();
    uint32_t lastBatteryAlertCheck = lastRtcCheck;
    uint32_t lastBatteryLog = lastRtcCheck - BatteryMath::LOG_INTERVAL_MS;
    uint32_t lastHeapLog = lastRtcCheck;
    bool inventoryLogged = false;
    uint32_t lastLoggedFree = 0, lastLoggedLargest = 0, lastLoggedDma = 0, lastLoggedMin = UINT32_MAX, heapQuietTicks = 0;
    for (;;) {
        if (!inventoryLogged && MySys::millis() > 45000) {
            inventoryLogged = true;
            logMemoryInventory();
        }
        if (MySys::millis() - lastHeapLog >= 30000) {   // Diagnostic: shows when internal/DMA RAM collapses before the C6 link stalls
            lastHeapLog = MySys::millis();
            const uint32_t freeNow = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
            const uint32_t largestNow = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
            const uint32_t dmaNow = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
            const uint32_t minNow = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
            auto moved = [](uint32_t a, uint32_t b) { return (a > b ? a - b : b - a) >= 4096; };
            // Quiet while stable: log on a change of 4 KB or more, a new low, or every 10 minutes
            if (moved(freeNow, lastLoggedFree) || moved(largestNow, lastLoggedLargest) || moved(dmaNow, lastLoggedDma) ||
                minNow < lastLoggedMin || ++heapQuietTicks >= 20) {
                heapQuietTicks = 0;
                lastLoggedFree = freeNow;
                lastLoggedLargest = largestNow;
                lastLoggedDma = dmaNow;
                lastLoggedMin = minNow;
                ESP_LOGI("heap", "internal free %u largest %u, DMA largest %u, min free %u", (unsigned)freeNow,
                         (unsigned)largestNow, (unsigned)dmaNow, (unsigned)minNow);
            }
        }
        if (!lean) MyWifi::loop();
        MyTime::loop();
        const uint32_t now = MySys::millis();
        const BoardBattery::Status battery = BoardBattery::status();
        uint16_t batteryMv = 0;
        const AppConfig &currentConfig = Config::get();
        const bool batteryVoltageValid =
            BoardBattery::voltageMillivolts(currentConfig.batteryScalePermille, batteryMv);
        if (BatteryMath::batteryLogDue(batteryVoltageValid, now, lastBatteryLog)) {
            lastBatteryLog = now;
            if (battery.powerManaged)
                MyLog::event("battery", "source=AXP2101 battery_mV=%u usb=%d charging=%d done=%d gauge_pct=%d",
                             static_cast<unsigned>(batteryMv), battery.usbPresent, battery.charging,
                             battery.chargeDone, battery.pmicPercentValid ? battery.pmicPercent : -1);
            else MyLog::event("battery", "battery_mV=%u adc_mV=%u raw=%ld scale_permille=%u",
                         static_cast<unsigned>(batteryMv), static_cast<unsigned>(battery.adcMillivolts),
                         static_cast<long>(battery.raw), static_cast<unsigned>(currentConfig.batteryScalePermille));
        }
        if (static_cast<uint32_t>(now - lastBatteryAlertCheck) >= 1000) {
            lastBatteryAlertCheck = now;
            checkLowBatteryAlert(now);
        }
        BoardSd::poll(now);   // Card removed / inserted
        // Keep the RTC in step with a certain clock: right after each NTP sync / manual set, otherwise every
        // 10 minutes (writes only for confirmed drift beyond sampling/second uncertainty).
        const bool changed = MyTime::takeClockChanged();
        if (changed || (MyTime::certain() && MySys::millis() - lastRtcCheck >= 10UL * 60 * 1000)) {
            lastRtcCheck = MySys::millis();
            if (MyTime::source() != MyTime::Source::RTC) MyRtc::syncFromSystem();
        }
        MySys::delayMs(20);
    }
}
