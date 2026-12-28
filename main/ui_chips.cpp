#include "ui_chips.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "adv_game_geometry.h"
#include "app_config.h"
#include "game_mode.h"
#include "board_audio.h"
#include "board_sd.h"
#include "cc_game.h"
#include "cc_progress.h"
#include "cc_sets.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "karaoke.h"
#include "lang.h"
#include "my_storage.h"
#include "my_textinput.h"
#include "my_theme.h"
#include "otr_joystick.h"
#include "psram_static.h"
#include "ui_chips_art.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

namespace UiChips {
namespace {

char s_root[170] = "";                   // Game folder from the game library (level sets are subfolders)
constexpr int VIEW = 9;                  // Tiles visible in each direction
constexpr size_t MAX_FILE = 1024 * 1024;

uint8_t *s_file = nullptr;
EXT_RAM_BSS_ATTR Cc::SetInfo s_sets[Cc::MAX_SETS];
unsigned s_setCount = 0;
Cc::Status s_prevStatus = Cc::Status::PLAYING;   // For death/win sounds
uint32_t s_lastBump = 0;
// Background music: <set>/sounds/CHIP01.MID (odd levels) and CHIP02.MID (even), played by the karaoke
// synth with the Yamaha XG SoundFont (fallback chain of the karaoke engine when it is missing).
constexpr const char *MUSIC_FONT = "Yamaha_XG_Sound_Set.sf2";
constexpr uint8_t MUSIC_VOLUME = 60;
char s_soundsDir[170];
int s_musicTrack = -1;      // Track opened for the current level (-1 = none yet)
bool s_musicGaveUp = false;
uint32_t s_musicCheck = 0;
unsigned s_seenSaved = 0;     // Cheat-mode deaths already shown
uint32_t s_savedAt = 0;
bool s_cheat = false;           // Session only: never persisted
bool s_musicOn = true;         // Persisted in NVS namespace "chips", key "music"
int s_activeSet = -1;                    // Index in s_sets of the loaded level set (-1 = none)
Cc::Dat s_dat;
Cc::Game &s_game = psramStatic<Cc::Game>();   // PSRAM: 5.5 KB less internal RAM
Cc::Progress s_progress;           // Of the loaded set; saved next to its level file
bool s_recorded = false;               // The current win has been added to s_progress
unsigned s_index = 0;

lv_obj_t *s_board = nullptr, *s_info = nullptr, *s_message = nullptr, *s_prompt = nullptr;
lv_obj_t *s_joyKnob = nullptr, *s_joyArrow[4] = {};
int s_joyLit = -1;
Otr::JoyController s_joy;
int s_goalX = -1, s_goalY = -1;          // Tap-to-walk target (-1 = none)
uint32_t s_lastWalk = 0;
uint32_t s_clockMs = 0;                  // Time of the last accounted game tick (0 = not started)
constexpr uint32_t WALK_MS = 140;        // Step interval while walking to a tapped tile
int s_ts = 32, s_px = 0, s_py = 0;       // Tile size and pixel origin of the viewport inside the board
int s_vx = 0, s_vy = 0;                  // Map tile in the viewport's top-left corner

// Joystick direction (Up, Right, Down, Left) -> Chip direction (N, W, S, E).
const Cc::Dir JOY_TO_CC[4] = {Cc::N, Cc::E, Cc::S, Cc::WEST};

// Loads the level file of set `index` (replacing any earlier set) and its artwork folder.
void musicStop()
{
    Karaoke::close();
    Karaoke::unloadFont();
    s_musicTrack = -1;
    s_musicGaveUp = false;
}

// Called every tick; checks four times a second.
void musicUpdate()
{
    if (!s_musicOn) {
        if (s_musicTrack >= 0) musicStop();   // Switched off while playing
        return;
    }
    if (s_musicGaveUp || !s_soundsDir[0]) return;
    const uint32_t now = lv_tick_get();
    if (now - s_musicCheck < 250) return;
    s_musicCheck = now;
    const int want = int(s_index & 1);
    if (s_musicTrack != want) {
        if (Karaoke::fontState() == Karaoke::FontState::LOADING) return;
        Karaoke::SongFile f;
        char path[200];
        snprintf(path, sizeof(path), "%s/CHIP0%d.MID", s_soundsDir, want + 1);
        struct stat st;
        bool have;
        {
            BoardSd::Guard guard;
            have = stat(path, &st) == 0;
        }
        s_musicTrack = want;
        Karaoke::close();
        if (!have) return;
        f.path = path;
        f.size = uint32_t(st.st_size);
        if (Karaoke::openWithFont(f, MUSIC_FONT) != Karaoke::Err::OK) { s_musicGaveUp = true; return; }
        Karaoke::setSongVolume(MUSIC_VOLUME);
        Karaoke::ensureFont(false);
        return;
    }
    if (!Karaoke::isOpen()) return;
    switch (Karaoke::fontState()) {
    case Karaoke::FontState::READY:
        if (!Karaoke::playing()) Karaoke::play(true);   // Also restarts a finished song (loops)
        break;
    case Karaoke::FontState::FAILED:
        Karaoke::close();
        s_musicGaveUp = true;
        break;
    default:
        break;
    }
}

bool loadSet(unsigned index)
{
    if (index >= s_setCount) return false;
    musicStop();
    heap_caps_free(s_file);
    s_file = nullptr;
    s_activeSet = -1;
    s_dat = Cc::Dat();
    s_game = Cc::Game();
    s_progress = Cc::Progress();
    BoardSd::Guard guard;
    FILE *f = fopen(s_sets[index].dat, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 6 || size_t(n) > MAX_FILE) { fclose(f); return false; }
    auto *buf = static_cast<uint8_t *>(heap_caps_malloc(size_t(n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buf) { fclose(f); return false; }
    const bool ok = fread(buf, 1, size_t(n), f) == size_t(n);
    fclose(f);
    if (!ok || !s_dat.open(buf, size_t(n))) { heap_caps_free(buf); return false; }
    s_file = buf;
    s_activeSet = int(index);
    Cc::loadFile(s_sets[index].dat, s_progress);   // Missing file = fresh start
    ChipsArt::useTileset(s_sets[index].tiles);
    // Sounds live next to the level file: <set folder>/sounds (loose .dat files: <root>/sounds)
    char dir[160];
    snprintf(dir, sizeof(dir), "%s", s_sets[index].dat);
    if (char *slash = strrchr(dir, '/')) *slash = 0;
    snprintf(dir + strlen(dir), sizeof(dir) - strlen(dir), "/sounds");
    Audio::setSoundDir(dir);
    snprintf(s_soundsDir, sizeof(s_soundsDir), "%s", dir);
    return true;
}

bool loadLevel(unsigned index)
{
    EXT_RAM_BSS_ATTR static Cc::Level level;
    if (!s_dat.level(index, level)) return false;
    s_index = index;
    s_game.load(level);
    s_game.setGod(s_cheat);
    s_seenSaved = 0; s_savedAt = 0;
    s_game.takeEvents();
    s_prevStatus = Cc::Status::PLAYING;
    s_recorded = false;
    return true;
}

void rect(lv_layer_t *layer, int x, int y, int w, int h, uint32_t color, int radius = 0, int border = 0, uint32_t borderColor = 0)
{
    if (w <= 0 || h <= 0) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = Theme::c(color);
    d.bg_opa = LV_OPA_COVER;
    d.radius = radius;
    if (border) {
        d.border_width = border;
        d.border_color = Theme::c(borderColor);
        d.border_opa = LV_OPA_COVER;
    }
    lv_area_t a{x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &d, &a);
}

void text(lv_layer_t *layer, int x, int y, int w, int h, const char *s, uint32_t color)
{
    lv_draw_label_dsc_t t;
    lv_draw_label_dsc_init(&t);
    t.font = &my_font_14;
    t.color = Theme::c(color);
    t.align = LV_TEXT_ALIGN_CENTER;
    t.text = s;
    lv_area_t a{x, y + (h - my_font_14.line_height) / 2, x + w - 1, y + h};
    lv_draw_label(layer, &t, &a);
}

void drawBoard(lv_event_t *event)
{
    lv_obj_t *board = lv_event_get_current_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(board, &area);
    const int bw = lv_obj_get_width(board), bh = lv_obj_get_height(board);
    rect(layer, area.x1, area.y1, bw, bh, 0x0B1118);
    s_ts = LV_MAX(8, LV_MIN(bw, bh) / VIEW);
    const int span = s_ts * VIEW;
    const int px = area.x1 + (bw - span) / 2, py = area.y1 + (bh - span) / 2;
    const int vx = LV_CLAMP(0, s_game.chipX() - VIEW / 2, Cc::W - VIEW);
    const int vy = LV_CLAMP(0, s_game.chipY() - VIEW / 2, Cc::H - VIEW);
    for (int j = 0; j < VIEW; ++j) {
        for (int i = 0; i < VIEW; ++i) {
            const int mx = vx + i, my = vy + j;
            const int x = px + i * s_ts, y = py + j * s_ts;
            ChipsArt::drawTile(layer, x, y, s_ts, s_game.under(mx, my));
            if (s_game.block(mx, my)) ChipsArt::drawBlock(layer, x, y, s_ts);
        }
    }
    for (unsigned c = 0; c < s_game.creatureCount(); ++c) {
        const auto &m = s_game.creature(c);
        const int i = m.x - vx, j = m.y - vy;
        if (i < 0 || j < 0 || i >= VIEW || j >= VIEW) continue;
        ChipsArt::drawCreature(layer, px + i * s_ts, py + j * s_ts, s_ts, m.tile);
    }
    const int ci = s_game.chipX() - vx, cj = s_game.chipY() - vy;
    ChipsArt::drawChip(layer, px + ci * s_ts, py + cj * s_ts, s_ts, s_game.facing(), s_game.death());
    s_px = px - area.x1;
    s_py = py - area.y1;
    s_vx = vx;
    s_vy = vy;
    if (s_game.timed()) {
        char t[16];
        snprintf(t, sizeof(t), "%u", s_game.secondsLeft());
        const uint32_t col = s_game.secondsLeft() <= 15 ? 0xE03A3A : 0xFFFFFF;
        rect(layer, area.x1 + bw - 52, area.y1 + 2, 50, 20, 0x000000, 4);
        text(layer, area.x1 + bw - 52, area.y1 + 2, 50, 20, t, col);
    }
}

// Plays sounds for what the game core reported since the last call.
void playEvents()
{
    using Sound::Sfx;
    const unsigned ev = s_game.takeEvents();
    const Cc::Status st = s_game.status();
    if (st != Cc::Status::PLAYING && s_prevStatus == Cc::Status::PLAYING) {
        Sfx s = Sfx::CHIP_DIE;
        if (st == Cc::Status::WON) s = Sfx::CHIP_WIN;
        else if (s_game.death() == Cc::Death::DROWNED) s = Sfx::CHIP_WATER;
        else if (s_game.death() == Cc::Death::BOMB) s = Sfx::CHIP_BOMB;
        else if (s_game.death() == Cc::Death::TIME) s = Sfx::CHIP_TIMEOUT;
        s_prevStatus = st;
        Audio::play(s);
        return;
    }
    if (ev & Cc::Game::EV_TELEPORT) Audio::play(Sfx::CHIP_TELEPORT);
    else if (ev & Cc::Game::EV_CHIP) Audio::play(Sfx::CHIP_CHIP);
    else if (ev & Cc::Game::EV_SOCKET) Audio::play(Sfx::CHIP_SOCKET);
    else if (ev & Cc::Game::EV_DOOR) Audio::play(Sfx::CHIP_DOOR);
    else if (ev & Cc::Game::EV_ITEM) Audio::play(Sfx::CHIP_ITEM);
    else if (ev & Cc::Game::EV_BUTTON) Audio::play(Sfx::CHIP_BUTTON);
    else if (ev & Cc::Game::EV_PUSH) Audio::play(Sfx::CHIP_PUSH);
    else if (ev & Cc::Game::EV_BUMP) {
        const uint32_t now = lv_tick_get();
        if (now - s_lastBump >= 300) { s_lastBump = now; Audio::play(Sfx::CHIP_BUMP); }
    }
}

void refresh()
{
    playEvents();
    if (!s_board) return;
    char line[96];
    snprintf(line, sizeof(line), tr(Str::CHIPS_STATUS), unsigned(s_dat.number(s_index)), unsigned(s_game.chipsLeft()),
             s_game.key(0), s_game.key(1), s_game.key(2), s_game.key(3));
    lv_label_set_text(s_info, line);
    if (s_game.saved() != s_seenSaved) {
        s_seenSaved = s_game.saved();
        s_savedAt = lv_tick_get() | 1;
        Audio::play(Sound::Sfx::CHIP_TIMEOUT);
    }
    const bool warn = s_savedAt && lv_tick_get() - s_savedAt < 2500;
    if (!warn) lv_obj_set_style_text_color(s_message, Theme::c(Theme::TEXT), 0);
    if (s_savedAt && lv_tick_get() - s_savedAt < 2500) {
        lv_label_set_text(s_message, tr(Str::CHIPS_WOULD_DIE));
        lv_obj_set_style_text_color(s_message, Theme::c(Theme::RED), 0);
    } else if (s_game.showingHint()) lv_label_set_text(s_message, s_game.hint());
    else if (s_game.status() == Cc::Status::WON) {
        const auto *b = s_progress.find(s_index);
        char msg[96];
        snprintf(msg, sizeof(msg), tr(Str::CHIPS_SCORE), (unsigned long)Cc::levelScore(s_dat.number(s_index), s_game.secondsLeft()),
                 (unsigned long)(b ? b->score : 0));
        lv_label_set_text(s_message, msg);
    } else lv_label_set_text(s_message, s_game.level().title);
    if (s_game.status() == Cc::Status::WON && !s_recorded) {
        s_recorded = true;
        if (s_progress.complete(s_index, s_dat.number(s_index), s_game.secondsLeft(), s_dat.count()) && s_activeSet >= 0) {
            BoardSd::Guard guard;
            if (!Cc::saveFile(s_sets[s_activeSet].dat, s_progress)) ESP_LOGW("chips", "cannot save progress");
        }
    }
    if (s_prompt) {
        lv_obj_delete_async(s_prompt);
        s_prompt = nullptr;
    }
    if (s_game.status() != Cc::Status::PLAYING) {
        const bool won = s_game.status() == Cc::Status::WON;
        s_prompt = Theme::button(lv_obj_get_parent(s_board), tr(won ? Str::CHIPS_NEXT : Str::CHIPS_RETRY),
                                 LV_PCT(70), UiMetrics::buttonH(), won ? Theme::GREEN : Theme::RED);
        lv_obj_align(s_prompt, LV_ALIGN_CENTER, 0, 0);
        lv_obj_add_event_cb(s_prompt, [](lv_event_t *) {
            const bool won = s_game.status() == Cc::Status::WON;
            const unsigned next = won ? s_index + 1 : s_index;
            if (!loadLevel(next < s_dat.count() ? next : 0)) return;
            s_goalX = s_goalY = -1; s_clockMs = 0;
            refresh();
        }, LV_EVENT_CLICKED, nullptr);
    }
    lv_obj_invalidate(s_board);
}

void stopWalk()
{
    s_goalX = s_goalY = -1;
}

void doMove(Cc::Dir d)
{
    if (!s_board || s_game.status() != Cc::Status::PLAYING) return;
    s_game.move(d);
    if (s_game.status() != Cc::Status::PLAYING) { stopWalk(); s_joy.cancel(); }
    refresh();
}

// Called every 20 ms: joystick steps first, otherwise the tap-to-walk route (replanned each step).
void tick()
{
    if (!s_board) return;
    musicUpdate();
    if (s_game.status() != Cc::Status::PLAYING) return;
    const uint32_t now = lv_tick_get();
    // Game clock: 20 ticks per second, caught up from real time (capped so a stall cannot burn the clock)
    if (!s_clockMs) s_clockMs = now;
    unsigned due = (now - s_clockMs) / 50;
    if (due > 20) { due = 20; s_clockMs = now; }
    else s_clockMs += due * 50;
    const unsigned secs = s_game.secondsLeft();
    bool changed = false;
    // Steering on force floors: the held direction (joystick or tap-to-walk route) applies at the next slide step
    int steer = -1;
    if (s_game.sliding()) {
        if (s_joy.held() && s_joy.sample().moving) steer = int(JOY_TO_CC[int(s_joy.sample().dir)]);
        else if (!s_joy.held() && s_goalX >= 0) {
            Cc::Dir sd;
            if (s_game.nextStep(s_goalX, s_goalY, sd)) steer = int(sd);
        }
    }
    s_game.setSteer(steer);
    for (unsigned i = 0; i < due && s_game.status() == Cc::Status::PLAYING; ++i) changed |= s_game.tick();
    if (changed || s_game.secondsLeft() != secs || s_game.status() != Cc::Status::PLAYING) {
        if (s_game.status() != Cc::Status::PLAYING) { stopWalk(); s_joy.cancel(); }
        refresh();
        if (s_game.status() != Cc::Status::PLAYING) return;
    }
    Otr::Dir jd = Otr::Dir::UP;
    if (s_joy.poll(now, true, jd)) {
        stopWalk();
        doMove(JOY_TO_CC[int(jd)]);
    } else if (!s_joy.held() && s_goalX >= 0 && !s_game.inputLocked() && now - s_lastWalk >= WALK_MS) {
        s_lastWalk = now;
        Cc::Dir d = Cc::N;
        const int before = s_game.chipX() * 64 + s_game.chipY();
        if (!s_game.nextStep(s_goalX, s_goalY, d)) { stopWalk(); return; }
        doMove(d);
        if (s_game.chipX() * 64 + s_game.chipY() == before) stopWalk();   // Blocked: give up
        else if (s_game.chipX() == s_goalX && s_game.chipY() == s_goalY) stopWalk();
    }
}

// Tap on the board: walk to that tile along the shortest safe route.
void boardEvent(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_RELEASED || s_game.status() != Cc::Status::PLAYING) return;
    lv_indev_t *input = lv_indev_active();
    if (!input) return;
    lv_point_t p;
    lv_indev_get_point(input, &p);
    lv_area_t a;
    lv_obj_get_coords(s_board, &a);
    const int rx = p.x - a.x1 - s_px, ry = p.y - a.y1 - s_py;
    if (rx < 0 || ry < 0 || rx >= s_ts * VIEW || ry >= s_ts * VIEW) return;
    const int tx = s_vx + rx / s_ts, ty = s_vy + ry / s_ts;
    Cc::Dir d = Cc::N;
    if (!s_game.nextStep(tx, ty, d)) {
        if (tx != s_game.chipX() || ty != s_game.chipY()) lv_label_set_text(s_message, tr(Str::ADV_CANT_GO));
        return;
    }
    s_goalX = tx;
    s_goalY = ty;
    s_lastWalk = 0;
}

// Joystick: knob follows the finger, the active direction arrow lights up (same pad as the adventure).
void joyShow(bool down, int dx, int dy, const AdvUi::Game::JoyGeometry &j)
{
    if (!s_joyKnob) return;
    int lit = -1;
    if (down) {
        const float d = sqrtf(float(dx * dx + dy * dy));
        const float lim = float(j.radius - j.knobRadius / 2);
        if (d > lim) {
            dx = int(float(dx) * lim / d);
            dy = int(float(dy) * lim / d);
        }
        lv_obj_set_pos(s_joyKnob, j.cx + dx - j.knobRadius, j.cy + dy - j.knobRadius);
        const Otr::JoySample js = s_joy.sample();
        if (js.moving) lit = int(js.dir);
    }
    if (down) lv_obj_remove_flag(s_joyKnob, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_joyKnob, LV_OBJ_FLAG_HIDDEN);
    if (lit != s_joyLit) {
        for (int i = 0; i < 4; ++i)
            lv_obj_set_style_text_color(s_joyArrow[i], Theme::c(i == lit ? Theme::ACCENT : Theme::MUTED), 0);
        s_joyLit = lit;
    }
}

void joyEvent(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST)
        return;
    auto *area = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    lv_area_t a;
    lv_obj_get_coords(area, &a);
    const AdvUi::Game::Rect box{a.x1, a.y1, lv_obj_get_width(area), lv_obj_get_height(area)};
    const auto j = AdvUi::Game::joyGeometry(box);
    lv_point_t pt;
    lv_indev_get_point(lv_indev_active(), &pt);
    const auto delta = AdvUi::Game::joyDelta(box, {pt.x, pt.y});
    const uint32_t now = lv_tick_get();
    if (code == LV_EVENT_PRESSED) {
        stopWalk();
        s_joy.press(delta.x, delta.y, now);
    } else if (code == LV_EVENT_PRESSING) {
        s_joy.drag(delta.x, delta.y, now);
    } else {
        s_joy.release(now);
        joyShow(false, 0, 0, j);
        return;
    }
    joyShow(true, delta.x, delta.y, j);
}

lv_obj_t *circle(lv_obj_t *parent, int cx, int cy, int r, uint32_t bg, lv_opa_t opa, uint32_t border)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, 2 * r, 2 * r);
    lv_obj_set_pos(o, cx - r, cy - r);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, Theme::c(bg), 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_set_style_border_color(o, Theme::c(border), 0);
    lv_obj_set_style_border_width(o, 2, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

void buildJoystick(lv_obj_t *screen, int x, int y, int size)
{
    const AdvUi::Game::Rect box{0, 0, size, size};
    const auto j = AdvUi::Game::joyGeometry(box);
    lv_obj_t *area = lv_obj_create(screen);
    lv_obj_remove_style_all(area);
    lv_obj_set_size(area, size, size);
    lv_obj_set_pos(area, x, y);
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(area, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(area, joyEvent, LV_EVENT_ALL, nullptr);

    circle(area, j.cx, j.cy, j.radius, Theme::PANEL_RAISED, LV_OPA_COVER, Theme::LINE);
    lv_obj_t *mid = circle(area, j.cx, j.cy, (j.radius + j.stopRadius) / 2 + 4 * size / AdvUi::Game::JOY_SIZE,
                           Theme::PANEL, LV_OPA_COVER, Theme::LINE);
    lv_obj_set_style_border_width(mid, 1, 0);
    lv_obj_set_style_border_opa(mid, LV_OPA_50, 0);
    circle(area, j.cx, j.cy, j.stopRadius, 0x5A2328, LV_OPA_COVER, Theme::RED);

    static const char *const SYM[4] = {LV_SYMBOL_UP, LV_SYMBOL_RIGHT, LV_SYMBOL_DOWN, LV_SYMBOL_LEFT};
    static const int AX[4] = {0, 1, 0, -1}, AY[4] = {-1, 0, 1, 0};
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *l = Theme::label(area, SYM[i], &my_font_18, Theme::MUTED);
        const int off = j.radius - 14 * size / AdvUi::Game::JOY_SIZE;
        lv_obj_align(l, LV_ALIGN_TOP_LEFT, 0, 0);
        lv_obj_update_layout(l);
        lv_obj_set_pos(l, j.cx + AX[i] * off - lv_obj_get_width(l) / 2, j.cy + AY[i] * off - lv_obj_get_height(l) / 2);
        lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
        s_joyArrow[i] = l;
    }
    s_joyKnob = circle(area, j.cx, j.cy, j.knobRadius, Theme::ACCENT, LV_OPA_80, Theme::TEXT);
    lv_obj_add_flag(s_joyKnob, LV_OBJ_FLAG_HIDDEN);
    s_joyLit = -1;

    const AppConfig &c = Config::get();
    Otr::JoyConfig jc;
    jc.zones = c.joyZones;
    jc.slowMs = c.joySlowMs;
    jc.fastMs = c.joyFastMs;
    jc.holdMs = c.joyHoldMs;
    jc.diag = c.joyDiag;
    s_joy.configure(jc, j.radius, j.stopRadius);
    s_joy.cancel();
}

void play();

lv_obj_t *s_pwInput = nullptr;
bool s_badPassword = false;   // Shown once on the level list after an unknown password
void pickLevel();

// A known password unlocks its level (and the earlier ones) and starts it.
void passwordDone(const char *text, bool confirmed, void *)
{
    if (!confirmed) {
        s_pwInput = nullptr;
        return;
    }
    TextInput::close(s_pwInput);
    s_pwInput = nullptr;
    const int index = s_dat.findPassword(text);
    if (index < 0) {
        s_badPassword = true;
        pickLevel();
        return;
    }
    if (unsigned(index) > s_progress.reached && s_activeSet >= 0) {
        s_progress.reached = unsigned(index);
        if (!Cc::saveFile(s_sets[s_activeSet].dat, s_progress)) ESP_LOGW("chips", "cannot save progress");
    }
    loadLevel(unsigned(index));
    play();
}

// Lists the unlocked levels with their password and best score; a tap starts that level.
void pickLevel()
{
    Theme::setStatusShareAvailable(false);
    s_board = nullptr;
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::CHIPS_LEVELS));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 8);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    EXT_RAM_BSS_ATTR static Cc::Level level;
    const unsigned last = s_progress.reached < s_dat.count() ? s_progress.reached : s_dat.count() - 1;
    for (unsigned i = 0; i <= last; ++i) {
        if (!s_dat.level(i, level)) continue;
        char best[24] = "";
        if (const auto *b = s_progress.find(i)) snprintf(best, sizeof(best), tr(Str::CHIPS_BEST), (unsigned long)b->score);
        char row[200];
        snprintf(row, sizeof(row), tr(Str::CHIPS_LEVEL_ROW), unsigned(level.number), level.password, best);
        auto *b = Theme::button(list, row, LV_PCT(100), UiMetrics::buttonH(), i == s_index ? Theme::ACCENT : Theme::GREEN);
        lv_obj_add_event_cb(b, [](lv_event_t *e) {
            const unsigned index = unsigned(uintptr_t(lv_event_get_user_data(e)));
            if (index != s_index || s_game.status() != Cc::Status::PLAYING) loadLevel(index);
            play();
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(i)));
    }
    auto *back = Theme::screenBack(screen);
    lv_obj_add_event_cb(back, [](lv_event_t *) { play(); }, LV_EVENT_CLICKED, nullptr);
    if (s_badPassword) {
        s_badPassword = false;
        auto *note = Theme::label(screen, tr(Str::CHIPS_BAD_PASSWORD), &my_font_14);
        lv_obj_align(note, LV_ALIGN_BOTTOM_MID, 0, -52);
    }
    auto *pw = Theme::button(screen, tr(Str::CHIPS_PASSWORD), 140, 34, Theme::GOLD);
    lv_obj_align(pw, LV_ALIGN_BOTTOM_RIGHT, -8, -6);
    lv_obj_add_event_cb(pw, [](lv_event_t *) {
        s_pwInput = TextInput::open(lv_screen_active(), 0, 0, UiMetrics::screenW(), UiMetrics::screenH(),
                                    tr(Str::CHIPS_PASSWORD), "", 8, false, passwordDone, nullptr);
    }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

void play()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *screen = Theme::screen();
    lv_obj_t *header = Theme::header(screen, tr(Str::CHIPS_TITLE));
    s_info = lv_obj_get_child(header, 0);
    const int w = UiMetrics::screenW(), h = UiMetrics::screenH();
    const int top = LV_MAX(UiMetrics::titleH(), Theme::headerHeight()) + 4;
    const int bottomH = 40;
    auto *back = Theme::backButton(header);
    lv_obj_add_event_cb(back, [](lv_event_t *) {
        // In game mode the level list froze the display (watchdog in label drawing); leaving the game reboots instead
        if (GameMode::active()) UiYatzy::showMenu();
        else show(nullptr, nullptr);
    }, LV_EVENT_CLICKED, nullptr);
    auto *levels = Theme::button(header, LV_SYMBOL_LIST, Theme::backSize(), Theme::backSize(), Theme::MUTED);
    lv_obj_set_pos(levels, Theme::backContentX(), (Theme::headerHeight() - Theme::backSize()) / 2);
    lv_obj_add_event_cb(levels, [](lv_event_t *) { pickLevel(); }, LV_EVENT_CLICKED, nullptr);
    const int infoX = Theme::backContentX() + Theme::backSize() + 6;
    lv_obj_align(s_info, LV_ALIGN_LEFT_MID, infoX, 0);
    lv_obj_set_size(s_info, LV_MAX(1, w - Theme::statusReservedWidth() - infoX - 6), my_font_14.line_height);
    lv_obj_set_style_text_font(s_info, &my_font_14, 0);
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_MODE_DOTS);

    const int panel = LV_MIN(w / 2, h / 3);          // Square joystick panel at the bottom, as in the adventure
    const int msgY = h - panel - bottomH;
    s_board = lv_obj_create(screen);
    lv_obj_remove_style_all(s_board);
    lv_obj_set_pos(s_board, 0, top);
    lv_obj_set_size(s_board, w, msgY - top);
    lv_obj_add_flag(s_board, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_board, drawBoard, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_event_cb(s_board, boardEvent, LV_EVENT_RELEASED, nullptr);

    s_message = Theme::label(screen, "", &my_font_14);
    lv_obj_set_size(s_message, w - 8, bottomH);
    lv_label_set_long_mode(s_message, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_message, 4, msgY + 2);
    s_prompt = nullptr;
    s_musicTrack = -1;
    s_musicGaveUp = false;
    s_goalX = s_goalY = -1; s_clockMs = 0;
    buildJoystick(screen, (w - panel) / 2, h - panel, panel);

    auto *timer = lv_timer_create([](lv_timer_t *) { tick(); }, 20, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        auto *t = static_cast<lv_timer_t *>(lv_event_get_user_data(event));
        if (lv_event_get_code(event) == LV_EVENT_DELETE) lv_timer_delete(t);
        else if (lv_event_get_code(event) == LV_EVENT_SCREEN_UNLOAD_START &&
                 lv_event_get_target(event) == lv_event_get_current_target(event)) {
            s_board = s_info = s_message = s_prompt = s_joyKnob = nullptr;
            musicStop();
            s_goalX = s_goalY = -1;
            s_joy.cancel();
        }
    }, LV_EVENT_ALL, timer);
    refresh();
    Theme::loadScreen(screen);
}

}  // namespace

void show(const char *dir, const char *bootId)
{
    if (dir && strlen(dir) < sizeof(s_root)) strlcpy(s_root, dir, sizeof(s_root));
    if (bootId && GameMode::enterFor(bootId)) return;   // Reboots into the lean game mode first
    Theme::setStatusShareAvailable(false);
    s_board = nullptr;
    {
        MyNvs::Handle h("chips", true);
        if (h) s_musicOn = h.getBool("music", true);
    }
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::CHIPS_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 8);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    {
        BoardSd::Guard guard;
        s_setCount = Cc::scanSets(s_root, s_sets, Cc::MAX_SETS);
    }
    if (s_activeSet >= int(s_setCount)) s_activeSet = -1;
    if (!s_setCount) {
        auto *msg = Theme::label(list, tr(Str::CHIPS_NO_FILE), &my_font_14);
        lv_obj_set_width(msg, LV_PCT(100));
        lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    } else {
        if (s_activeSet >= 0 && s_game.level().number != 0) {
            char label[96];
            snprintf(label, sizeof(label), "%s: %s", tr(Str::CHIPS_RESUME), s_sets[s_activeSet].name);
            auto *resume = Theme::button(list, label, LV_PCT(100), UiMetrics::buttonH(), Theme::ACCENT);
            lv_obj_add_event_cb(resume, [](lv_event_t *) { play(); }, LV_EVENT_CLICKED, nullptr);
        }
        auto *music = Theme::button(list, tr(s_musicOn ? Str::CHIPS_MUSIC_ON : Str::CHIPS_MUSIC_OFF), LV_PCT(100),
                                    UiMetrics::buttonH(), Theme::MUTED);
        lv_obj_add_event_cb(music, [](lv_event_t *) {
            s_musicOn = !s_musicOn;
            MyNvs::Handle h("chips", false);
            if (!h || !h.setBool("music", s_musicOn) || !h.commit()) ESP_LOGE("chips", "cannot save music setting");
            show(nullptr, nullptr);
        }, LV_EVENT_CLICKED, nullptr);
        auto *cheat = Theme::button(list, tr(s_cheat ? Str::CHIPS_CHEAT_ON : Str::CHIPS_CHEAT_OFF), LV_PCT(100),
                                    UiMetrics::buttonH(), Theme::MUTED);
        lv_obj_add_event_cb(cheat, [](lv_event_t *) { s_cheat = !s_cheat; s_game.setGod(s_cheat); show(nullptr, nullptr); }, LV_EVENT_CLICKED, nullptr);
        auto *pick = Theme::label(list, tr(Str::CHIPS_PICK), &my_font_14, Theme::MUTED);
        lv_obj_set_width(pick, LV_PCT(100));
        for (unsigned i = 0; i < s_setCount; ++i) {
            auto *b = Theme::button(list, s_sets[i].name, LV_PCT(100), UiMetrics::buttonH(), Theme::GREEN);
            lv_obj_add_event_cb(b, [](lv_event_t *e) {
                const unsigned index = unsigned(uintptr_t(lv_event_get_user_data(e)));
                if (loadSet(index) && loadLevel(s_progress.reached < s_dat.count() ? s_progress.reached : 0)) play();
                else show(nullptr, nullptr);
            }, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(i)));
        }
    }
    auto *back = Theme::screenBack(screen);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

}  // namespace UiChips
