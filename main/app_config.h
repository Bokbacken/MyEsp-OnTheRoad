// app_config.h - persistent application settings (NVS namespace "otr", same keys and encoding
// as the Arduino builds 0.2.x/0.3.x, so settings and saved networks survive the IDF migration).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "net_list.h"

#define FW_NAME "MyEsp-OnTheRoad"
#ifndef FW_VERSION
#define FW_VERSION "0.0.0"   // Set from PROJECT_VER by main/CMakeLists.txt
#endif

constexpr const char *CFG_NVS_NS = "otr";
constexpr uint8_t KARA_VOICE_OPTIONS[] = {32, 48, 64, 96, 128, 160, 192};
constexpr uint8_t KARA_VOICE_OPTION_COUNT = sizeof(KARA_VOICE_OPTIONS) / sizeof(KARA_VOICE_OPTIONS[0]);

struct AppConfig {
    char hostname[32];       // mDNS name without ".local"
    uint8_t brightness;      // Backlight 5..100 %
    uint16_t screenOffSeconds; // 0 = disabled; otherwise one of SCREEN_OFF_SECONDS
    bool ecoSleep;           // Stop Wi-Fi and audio during idle screen-off; touch restores them
    bool powerLog;           // Five-minute usage/battery CSV on SD
    bool menuAnimations;     // Animated artwork on the home screen
    uint8_t textSize;        // 0 small, 1 normal (default), 2 large, 3 extra large (MyFonts::TextSize)
    uint8_t screenZoom;      // 0 small (85%), 1 normal P4 physical size, 2 large (115%)
    uint8_t ledBrightness;   // RGB LED 0..255
    bool ledEnabled;
    uint8_t defaultVariant;  // 0 Yatzy, 1 Maxi, 2/3 ordered, 4 Midi, 5 Midi ordered
    bool resultProtocolFirst; // Show the Yatzy score protocol before the ranking
    uint16_t rollAnimMs;     // Dice roll animation length, 300..2000 ms
    bool maxiSavedRolls;     // Maxi-Yatzy: unused rolls are saved for later turns
    uint8_t throwMode;       // 0 = dice cup gesture (default), 1 = [Kasta] button
    char adminPin[9];        // 4-8 digits; empty = no admin protection (OTA, reset, deletions)
    char tz[48];             // POSIX TZ string for the clock (default Sweden CET/CEST)
    char lang[4];            // UI language code ("sv" default, "en"); see main/lang/lang.h
    uint8_t advMode;         // Adventure tap-to-walk: 0 = assistant (default), 1 = pro (v0.8.0)
    uint16_t rotation;       // Display rotation in degrees: 0 (USB down, default) or 180 (v0.5.6)
    // v0.9.0: sound (ES8311)
    bool soundOn;            // Master switch (default on)
    uint8_t masterVol;       // Hardware DAC master volume 0..100 (default 100)
    uint8_t sfxVol;          // Effects volume 0..100 (default 60)
    bool musicOn;            // Background music (default on)
    uint8_t musicVol;        // Music volume 0..100 (default 25)
    // v0.9.0: Chip's Challenge joystick (see main/otr_joystick.h)
    uint8_t joyZones;        // Speed zones 1..4 (default 2)
    uint16_t joySlowMs;      // Step interval of the inner zone, 60..600 ms (default 300)
    uint16_t joyFastMs;      // Step interval of the outer zone, 60..600 ms (default 150, <= slow)
    uint16_t joyHoldMs;      // Hold time before auto-repeat, 100..600 ms (default 300)
    uint8_t joyDiag;         // Diagonal: 0 = dominant axis (default), 1 = alternate axes
    // v0.13.1: karaoke
    char advFont[48];        // SoundFont for the adventure games ("" = default.sf2 / first)
    char karaFont[48];       // Default SoundFont file name in /sdcard/otr/sf2 ("" = default.sf2 / first)
    uint8_t karaFlip;        // Landscape direction: 0 = rotated 90 degrees (default), 1 = 270 degrees
    // v0.13.2: karaoke send effects (the song's CC91/CC93 decide how much each channel sends)
    uint8_t karaRev;         // Reverb on (default 1)
    uint8_t karaRevLvl;      // Reverb level 0..100 (default 50)
    uint8_t karaCho;         // Chorus on (default 1)
    uint8_t karaChoLvl;      // Chorus level 0..100 (default 50)
    // Karaoke voice limit: KARA_VOICE_OPTIONS (default 96; NVS "kara_voices")
    uint8_t karaVoices;
    // v0.13.5: web karaoke stream /ws/karaoke (default 1; NVS "kara_webstream", no UI). 0 = the
    // endpoint is never registered (limited bandwidth)
    uint8_t karaWebStream;
    // Battery divider calibration: battery mV / ADC mV in permille; 0 = not calibrated.
    uint16_t batteryScalePermille;
    // Approximate battery-full point for the generic LiPo percentage curve (mV).
    uint16_t batteryFullMv;
    uint8_t sudokuDeadZone;    // Inactive edge width in pixels (0..8, default 2)
    uint8_t autoUpdateInterval; // Scheduled GitHub release check: 0 manual only, 1 daily, 2 weekly, 3 monthly (NVS fw_int, default weekly; old fw_chk=0 maps to 0)
    bool sudokuHelpHints;      // Legacy persisted preference; control hints are no longer shown
};

// Joystick limits shared by the UI and the web API.
constexpr uint16_t JOY_MS_MIN = 60, JOY_MS_MAX = 600, JOY_HOLD_MIN = 100, JOY_HOLD_MAX = 600;
constexpr uint16_t SCREEN_OFF_SECONDS[] = {0, 30, 60, 120, 300, 600, 1800, 3600};
constexpr uint8_t TEXT_SIZE_COUNT = 4, TEXT_SIZE_DEFAULT = 1;
constexpr uint8_t SCREEN_ZOOM_COUNT = 3, SCREEN_ZOOM_DEFAULT = 1;
constexpr uint8_t SUDOKU_DEAD_ZONE_MIN = 0, SUDOKU_DEAD_ZONE_MAX = 8, SUDOKU_DEAD_ZONE_DEFAULT = 2;

namespace Config {
// Loads settings from NVS, falling back to defaults (MyNvs::initFlash() must have run).
void begin();
// Live settings. Modify, then call save(). Not locked: callers are the LVGL task and the
// web server; fields are small and writes are rare, so last-writer-wins is acceptable.
AppConfig &get();
bool save();
void resetToDefaults();      // Resets RAM copy and clears NVS (incl. saved networks)
void defaults(AppConfig &c);

// Saved Wi-Fi networks: MyWifi owns the list, these are its persistence hooks (one NVS blob,
// migrates the single 0.2.0 sta_ssid/sta_pass network).
bool loadNets(NetList &out);
bool saveNets(const NetList &nets);
const char *hostname();      // For MyWifi::Hooks

// Validation helpers shared by the UI and the web API.
bool validWifiPass(const char *pass, bool allowEmpty);
bool validHostname(const char *name);
bool validAdminPin(const char *pin, bool allowEmpty);
// True if no PIN is set or `pin` matches it (constant-time compare).
bool adminOk(const char *pin);
bool validTz(const char *tz);
// Clamps the sound / joystick fields into range (fast <= slow).
void sanitize(AppConfig &c);
bool validScreenOffSeconds(uint16_t seconds);
bool validKaraVoices(uint8_t voices);
}  // namespace Config
