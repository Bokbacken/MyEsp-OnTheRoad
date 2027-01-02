// game_ini.h - parser for category.ini and game.ini of the game library (see docs/GAME_LIBRARY.md).
// Pure C++ without ESP dependencies; host-tested by tests/test_game_ini.cpp.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace GameIni {

constexpr int kDefaultSort = 1000;

// Fields shared by category.ini and game.ini.
struct Entry {
    char title[64] = "";
    char description[96] = "";
    int sortOrder = kDefaultSort;
    bool hidden = false;
    int unknownKeys = 0;       // keys the parser does not know (ignored; the caller may log them)
    char firstUnknown[24] = "";
};

constexpr int kMaxButtons = 24;

// One touch button. Positions and sizes are tenths of a percent of the screen (0-1000), so a layout does not
// depend on the panel resolution.
struct ButtonDef {
    char label[12] = "";
    char keys[80] = "";    // key name (held / tapped), "a+b+c" (pulsed in order), ">macro" (see compileMacro), "@back" or "@rightclick"
    char color[8] = "";    // blue red green gold teal accent muted (default muted)
    int16_t x = 0, y = 0, w = 0, h = 0;
};

// Round touch joystick: a direction holds the keys bound to it (any spec the buttons accept, but at most two keys joined
// by "+" are held together; a ">" macro runs once when the direction is entered). Position and size as for a button.
enum JoyDir { JoyUp, JoyDown, JoyLeft, JoyRight, JoyUpLeft, JoyUpRight, JoyDownLeft, JoyDownRight, JoyCenter, JoyDirs };
struct JoyDef {
    bool present = false;
    bool diagonals = true;             // false = four directions only
    int16_t x = 0, y = 0, w = 0, h = 0;
    int deadzone = 25;                 // percent of the radius where nothing is held
    char keys[JoyDirs][40] = {};       // empty = default (arrows; a diagonal holds its two straight directions)
};

// Screen use of a DOS game: the picture is the largest `aspect` rectangle that fits inside the screen minus the
// margins, centred there; buttons are placed freely.
struct Layout {
    int aspectW = 0, aspectH = 0;      // 0 = preset default
    bool hasMargin = false;
    int margin[4] = {0, 0, 0, 0};      // left, top, right, bottom (tenths of a percent of the screen)
    char preset[12] = "";              // "platformer", "mouse" or "none"; used when no button= line is given
    int nButtons = 0;
    ButtonDef buttons[kMaxButtons];
    JoyDef joy;
    struct Pad { bool present = false; int16_t x = 0, y = 0, w = 0, h = 0; } pad;   // SCUMM touch pad (pad=x|y|w|h)
    int badLines = 0;                  // margin/aspect/button/joystick lines that could not be used
};

// Decoded keys of a ButtonDef.
struct KeySpec {
    enum Kind { Key, Macro, Sequence, Back, RightClick } kind = Key;
    uint8_t sc[3] = {0, 0, 0};         // PC/XT set 1 scan codes
    int n = 0;
};

// Action of a button in a type=scumm layout (see resolveScumm). Key codes are the engine's: ASCII, arrows 17-20 (up, down,
// right, left), 21 = stop.
struct ScummAct {
    enum Kind { Key, Back, Skip, Pause, Menu, LClick, RClick, Type, DraftFwd, DraftRev, Note } kind = Key;
    int code = 0;
};
bool resolveScumm(const char *spec, ScummAct &out);

enum DosFix : uint32_t { FixEga64 = 1, FixNoPageSelect = 2, FixCgaPorts = 4, FixIdleSkip = 8, FixNoBlaster = 16 };
// "ega64,nopageselect" -> DosFix bits; unknown names are counted in `bad`.
uint32_t parseFixes(const char *text, int &bad);

struct Game : Entry {
    char type[8] = "";         // "dos", "scumm" or "esp"; empty = not given
    char execute[64] = "";     // start file, relative to the game folder
    int mouseSpeed = 100;      // sensitivity: percent of the default touch-to-mouse speed (25..400)
    int extMouseSpeed = 100;   // extmouse: BLE/external mouse, percent
    bool showMips = true;      // mips=off: hide the MIPS counter in game mode (dos)
    int logLevel = 0;          // log=off|basic|debug: run log on the SD card (dos); 0 off, 1 basic, 2 debug
    bool hidePointer = false;  // pointer=off: hide our touchpad pointer overlay (dos)
    char args[64] = "";        // command-line parameters for the start file (DOS command tail, e.g. "/e")
    char optimize[64] = "";    // .opt file, relative to the game folder
    char img[3][32] = {"", "", ""};   // pc386: img-a, img-b, img-c, file names (".img" optional) in the game folder or /sdcard/img
    char controls[12] = "";    // "mouse" (default) or "buttons" (dos)
    char engine[16] = "";      // scumm sub engine
    // Data-driven SCUMM game (type=scumm with gameid=): replaces the compiled-in entry of engine=<game>. See GAME_LIBRARY.md.
    char gameId[24] = "";
    char pattern[32] = "";
    char index[16] = "";
    char features[96] = "";
    char platform[12] = "";
    char music[12] = "";
    char files[160] = "";
    char variant[16] = "";
    char group[32] = "";       // games with the same group are shown as one expandable entry; empty = ungrouped
    char groupDescription[96] = "";   // text of that entry; one game of the group is enough
    int version = 0;
    uint32_t clockIps = 0;     // emulated clock in instructions per second; 0 = engine default
    bool clockRejected = false;   // clock was given but is outside 0.1-8.0 MIPS or not a number
    uint32_t fixes = 0;        // DosFix bits from fix=a,b (dos)
    int badFixes = 0;          // unknown names in fix=
    bool pathRejected = false;    // execute/optimize contained ".." or an absolute path
    Layout layout;
};

// "2.7" or "2,7" (MIPS) -> instructions per second. False outside 0.1-8.0 MIPS or on malformed text.
bool parseMips(const char *text, uint32_t &ips);

// True if `rel` is a non-empty relative path without "..", drive letters, backslashes or leading '/'.
bool safeRelPath(const char *rel);

// "12.5" or "12,5" (percent of the screen, 0-100) -> tenths of a percent.
bool parsePercent(const char *text, int &tenths);

// Key sequence macro (spec starts with '>'): see docs/GAME_LIBRARY.md. Compiled to timed key events.
constexpr int kMaxMacroSteps = 64;
struct MacroStep {
    uint8_t sc, ascii;
    bool down;
    uint16_t delayMs;      // wait after this event
};
struct Macro {
    int n = 0;
    MacroStep steps[kMaxMacroSteps];
};
bool compileMacro(const char *spec, Macro &out);
// Decodes a key spec ("ctrl", "c+0+f10", "@back"). False for unknown names or more than three keys.
bool resolveKeys(const char *spec, KeySpec &out);

// Keys of one joystick direction: up to four scan codes to hold (`n`), or `macro` set to a ">" spec to run once.
// False when nothing is bound (a diagonal with a macro in one of its straight directions).
bool joyBinding(const JoyDef &j, int dir, uint8_t sc[4], int &n, const char *&macro);

// Fills in the preset's picture area and buttons where the game.ini gave none. `buttonsControls` selects the
// default preset (platformer for touch buttons, mouse otherwise).
void applyPreset(Layout &l, bool buttonsControls);

// Parses the text of a category.ini. Missing title falls back to `folder`.
void parseCategory(const char *text, const char *folder, Entry &out);

// Parses the text of a game.ini. Missing title falls back to `folder`.
void parseGame(const char *text, const char *folder, Game &out);

}  // namespace GameIni
