#include "game_ini.h"

#include <ctype.h>
#include <memory>
#include <new>
#include <string.h>
#include <strings.h>

namespace GameIni {
namespace {

void copy(char *dst, size_t cap, const char *src, size_t len)
{
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

bool parseInt(const char *s, int &out)
{
    if (!*s) return false;
    int sign = 1;
    if (*s == '-') { sign = -1; ++s; }
    if (!*s) return false;
    long v = 0;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return false;
        v = v * 10 + (*s - '0');
        if (v > 1000000) return false;
    }
    out = int(sign * v);
    return true;
}

bool parseBool(const char *s)
{
    return !strcmp(s, "1") || !strcasecmp(s, "true") || !strcasecmp(s, "yes") || !strcasecmp(s, "on");
}

// One "key=value" line. `key` is lower-cased; both are trimmed.
struct Line { char key[24]; char val[128]; };

bool nextLine(const char *&p, Line &ln)
{
    while (*p) {
        const char *end = p;
        while (*end && *end != '\n') ++end;
        const char *a = p;
        const char *b = end;
        p = *end ? end + 1 : end;
        while (a < b && (isspace((unsigned char)*a))) ++a;
        while (b > a && isspace((unsigned char)b[-1])) --b;
        if (a == b || *a == '#' || *a == ';') continue;
        const char *eq = (const char *)memchr(a, '=', size_t(b - a));
        if (!eq) continue;
        const char *ke = eq;
        while (ke > a && isspace((unsigned char)ke[-1])) --ke;
        const char *vs = eq + 1;
        while (vs < b && isspace((unsigned char)*vs)) ++vs;
        if (b - vs >= 2 && ((*vs == '"' && b[-1] == '"'))) { ++vs; --b; }
        if (ke == a) continue;
        copy(ln.key, sizeof(ln.key), a, size_t(ke - a));
        for (char *c = ln.key; *c; ++c) *c = char(tolower((unsigned char)*c));
        copy(ln.val, sizeof(ln.val), vs, size_t(b - vs));
        return true;
    }
    return false;
}

const char *skipBom(const char *t)
{
    return (uint8_t(t[0]) == 0xEF && uint8_t(t[1]) == 0xBB && uint8_t(t[2]) == 0xBF) ? t + 3 : t;
}

// Handles the keys common to both files; returns false if the key is not one of them.
bool commonKey(Entry &e, const Line &ln)
{
    if (!strcmp(ln.key, "title")) copy(e.title, sizeof(e.title), ln.val, strlen(ln.val));
    else if (!strcmp(ln.key, "description")) copy(e.description, sizeof(e.description), ln.val, strlen(ln.val));
    else if (!strcmp(ln.key, "sortorder")) { int v; if (parseInt(ln.val, v)) e.sortOrder = v; }
    else if (!strcmp(ln.key, "hidden")) e.hidden = parseBool(ln.val);
    else return false;
    return true;
}

void unknown(Entry &e, const Line &ln)
{
    if (!e.unknownKeys++) copy(e.firstUnknown, sizeof(e.firstUnknown), ln.key, strlen(ln.key));
}

void defaults(Entry &e, const char *folder)
{
    if (!e.title[0]) copy(e.title, sizeof(e.title), folder, strlen(folder));
}

}  // namespace

// Decimal with '.' or ',' -> value * `unit` (unit 10: tenths, 1000000: millionths), at most `maxWhole` whole units.
static bool parseFixed(const char *text, uint32_t maxWhole, uint32_t unit, uint32_t &out)
{
    if (!text || !*text) return false;
    uint32_t whole = 0, frac = 0, scale = 1;
    bool seenSep = false, digits = false;
    for (const char *s = text; *s; ++s) {
        if ((*s == '.' || *s == ',') && !seenSep) { seenSep = true; continue; }
        if (*s < '0' || *s > '9') return false;
        digits = true;
        if (!seenSep) {
            whole = whole * 10 + uint32_t(*s - '0');
            if (whole > maxWhole) return false;
        } else if (scale < unit) {   // surplus decimals are dropped
            frac = frac * 10 + uint32_t(*s - '0');
            scale *= 10;
        }
    }
    if (!digits) return false;
    out = whole * unit + frac * (unit / scale);
    return true;
}

uint32_t parseFixes(const char *text, int &bad)
{
    uint32_t bits = 0;
    const char *p = text ? text : "";
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '+') ++p;
        char w[20];
        size_t n = 0;
        while (*p && *p != ',' && *p != ' ' && *p != '+') { if (n < sizeof(w) - 1) w[n++] = char(tolower((unsigned char)*p)); ++p; }
        w[n] = 0;
        if (!n) continue;
        if (!strcmp(w, "ega64")) bits |= FixEga64;
        else if (!strcmp(w, "nopageselect")) bits |= FixNoPageSelect;
        else if (!strcmp(w, "cgaports")) bits |= FixCgaPorts;
        else if (!strcmp(w, "idle")) bits |= FixIdleSkip;
        else if (!strcmp(w, "noblaster")) bits |= FixNoBlaster;
        else ++bad;
    }
    return bits;
}

bool parseMips(const char *text, uint32_t &ips)
{
    uint32_t v = 0;
    if (!parseFixed(text, 1000, 1000000, v) || v < 100000u || v > 8000000u) return false;
    ips = v;
    return true;
}

bool parsePercent(const char *text, int &tenths)
{
    uint32_t v = 0;
    if (!parseFixed(text, 100, 10, v)) return false;
    tenths = int(v);
    return true;
}

namespace {
struct KeyName { const char *name; uint8_t sc; };
const KeyName kKeys[] = {
    {"esc", 0x01}, {"1", 0x02}, {"2", 0x03}, {"3", 0x04}, {"4", 0x05}, {"5", 0x06}, {"6", 0x07}, {"7", 0x08},
    {"8", 0x09}, {"9", 0x0A}, {"0", 0x0B}, {"bksp", 0x0E}, {"tab", 0x0F},
    {"q", 0x10}, {"w", 0x11}, {"e", 0x12}, {"r", 0x13}, {"t", 0x14}, {"y", 0x15}, {"u", 0x16}, {"i", 0x17},
    {"o", 0x18}, {"p", 0x19}, {"enter", 0x1C}, {"ctrl", 0x1D},
    {"a", 0x1E}, {"s", 0x1F}, {"d", 0x20}, {"f", 0x21}, {"g", 0x22}, {"h", 0x23}, {"j", 0x24}, {"k", 0x25},
    {"l", 0x26}, {"shift", 0x2A}, {"z", 0x2C}, {"x", 0x2D}, {"c", 0x2E}, {"v", 0x2F}, {"b", 0x30},
    {"n", 0x31}, {"m", 0x32}, {"alt", 0x38}, {"space", 0x39},
    {"f1", 0x3B}, {"f2", 0x3C}, {"f3", 0x3D}, {"f4", 0x3E}, {"f5", 0x3F}, {"f6", 0x40}, {"f7", 0x41},
    {"f8", 0x42}, {"f9", 0x43}, {"f10", 0x44}, {"f11", 0x57}, {"f12", 0x58},
    {"home", 0x47}, {"up", 0x48}, {"pgup", 0x49}, {"left", 0x4B}, {"right", 0x4D}, {"end", 0x4F},
    {"down", 0x50}, {"pgdn", 0x51}, {"ins", 0x52}, {"del", 0x53},
};

bool keyCode(const char *s, size_t n, uint8_t &sc)
{
    for (const KeyName &k : kKeys)
        if (strlen(k.name) == n && !strncasecmp(k.name, s, n)) { sc = k.sc; return true; }
    return false;
}
}  // namespace

namespace {
struct MKey { uint8_t sc, ascii; bool shift; };

struct Row { uint8_t first; const char *plain, *shifted; };
const Row kRows[] = {
    {0x02, "1234567890-=", "!@#$%^&*()_+"},
    {0x10, "qwertyuiop[]", "QWERTYUIOP{}"},
    {0x1E, "asdfghjkl;'`", "ASDFGHJKL:\"~"},
    {0x2B, "\\zxcvbnm,./", "|ZXCVBNM<>?"},
};

bool charKey(char c, MKey &k)
{
    for (const Row &r : kRows) {
        for (int i = 0; r.plain[i]; ++i) {
            if (r.plain[i] == c) { k = {uint8_t(r.first + i), uint8_t(c), false}; return true; }
            if (r.shifted[i] == c) { k = {uint8_t(r.first + i), uint8_t(c), true}; return true; }
        }
    }
    return false;
}

uint8_t asciiOfSc(uint8_t sc)
{
    for (const Row &r : kRows)
        if (sc >= r.first && sc < r.first + strlen(r.plain)) return uint8_t(r.plain[sc - r.first]);
    switch (sc) {
    case 0x01: return 27;
    case 0x0E: return 8;
    case 0x0F: return 9;
    case 0x1C: return 13;
    case 0x39: return 32;
    default: return 0;
    }
}

struct MacroBuilder {
    Macro &m;
    int h = 60, g = 60;                 // wait after a key down / after a key up (ms)
    MKey grp[6]; int nGrp = 0;          // keys of the unit being built
    bool join = false;                  // '{&}' seen: the next key joins the unit
    MKey held[4]; int nHeld = 0;        // '{+}' keys, released at the end
    int unitStart = 0, unitEnd = 0;     // steps of the last plain unit (for '{*N}')
    bool repeatable = false;

    explicit MacroBuilder(Macro &out) : m(out) { m.n = 0; }

    bool emit(const MKey &k, bool down, int delay)
    {
        if (m.n >= kMaxMacroSteps) return false;
        m.steps[m.n++] = {k.sc, down ? k.ascii : uint8_t(0), down, uint16_t(delay)};
        return true;
    }
    bool shiftActive() const
    {
        for (int i = 0; i < nGrp; ++i) if (grp[i].sc == 0x2A) return true;
        for (int i = 0; i < nHeld; ++i) if (held[i].sc == 0x2A) return true;
        return false;
    }
    bool addKey(MKey k)
    {
        if (nGrp + 2 > 6) return false;
        if (k.shift && !shiftActive()) grp[nGrp++] = {0x2A, 0, false};
        grp[nGrp++] = k;
        return true;
    }
    bool flush(bool hold)
    {
        if (!nGrp) return true;
        if (join) return false;
        const int start = m.n;
        for (int i = 0; i < nGrp; ++i) {
            if (!emit(grp[i], true, h)) return false;
            if (hold) {
                if (nHeld >= 4) return false;
                held[nHeld++] = grp[i];
            }
        }
        if (!hold)
            for (int i = nGrp - 1; i >= 0; --i) if (!emit(grp[i], false, g)) return false;
        unitStart = start; unitEnd = m.n; repeatable = !hold;
        nGrp = 0;
        return true;
    }
    bool finish()
    {
        if (!flush(false)) return false;
        for (int i = nHeld - 1; i >= 0; --i) if (!emit(held[i], false, g)) return false;
        return m.n > 0;
    }
};

bool number(const char *s, int &v)
{
    if (!*s || strlen(s) > 5) return false;
    v = 0;
    for (; *s; ++s) { if (*s < '0' || *s > '9') return false; v = v * 10 + (*s - '0'); }
    return true;
}
}  // namespace

bool compileMacro(const char *spec, Macro &out)
{
    out.n = 0;
    if (!spec || *spec != '>') return false;
    MacroBuilder b(out);
    for (const char *s = spec + 1; *s;) {
        MKey k;
        if (*s == '{') {
            const char *e = strchr(s, '}');
            if (!e || e == s + 1 || e - s > 8) return false;
            char body[8];
            copy(body, sizeof(body), s + 1, size_t(e - s - 1));
            s = e + 1;
            int v = 0;
            switch (body[0]) {
            case '&':
                if (body[1] || !b.nGrp || b.join) return false;
                b.join = true;
                break;
            case '+':
                if (body[1] || !b.nGrp || b.join || !b.flush(true)) return false;
                break;
            case 'd':
                if (!number(body + 1, v) || v > 10000 || !b.flush(false) || !out.n) return false;
                if (out.steps[out.n - 1].delayMs + v > 65535) return false;
                out.steps[out.n - 1].delayMs = uint16_t(out.steps[out.n - 1].delayMs + v);
                break;
            case 'g':
            case 'h':
                if (!number(body + 1, v) || v > 5000 || !b.flush(false)) return false;
                (body[0] == 'g' ? b.g : b.h) = v;
                break;
            case '*': {
                if (!number(body + 1, v) || v < 1 || v > 99 || !b.flush(false) || !b.repeatable) return false;
                const int len = b.unitEnd - b.unitStart;
                for (int r = 1; r < v; ++r) {
                    if (out.n + len > kMaxMacroSteps) return false;
                    memcpy(&out.steps[out.n], &out.steps[b.unitStart], size_t(len) * sizeof(MacroStep));
                    out.n += len;
                }
                break;
            }
            default:
                return false;
            }
            continue;
        }
        if (*s == '[') {
            const char *e = strchr(s, ']');
            if (!e || e == s + 1 || e - s > 8 || !keyCode(s + 1, size_t(e - s - 1), k.sc)) return false;
            k.ascii = asciiOfSc(k.sc);
            k.shift = false;
            s = e + 1;
        } else {
            char c = *s++;
            if (c == '\\') {
                c = *s++;
                if (!c) return false;
            } else if (c == ']' || c == '}') {
                return false;
            }
            if (!charKey(c, k)) return false;
        }
        if (b.nGrp && !b.join && !b.flush(false)) return false;
        b.join = false;
        if (!b.addKey(k)) return false;
    }
    return !b.join && b.finish();
}

bool resolveKeys(const char *spec, KeySpec &out)
{
    out = KeySpec();
    if (!spec || !*spec) return false;
    if (*spec == '>' && spec[1]) {
        std::unique_ptr<Macro> m(new (std::nothrow) Macro);   // keep ~400 bytes off the stack
        out.kind = KeySpec::Sequence;
        return m && compileMacro(spec, *m);
    }
    if (!strcasecmp(spec, "@back")) { out.kind = KeySpec::Back; return true; }
    if (!strcasecmp(spec, "@rightclick")) { out.kind = KeySpec::RightClick; return true; }
    for (const char *s = spec;;) {
        // A lone "+" is the plus key itself; any other split is on "+".
        const char *plus = (s[0] == '+' && (!s[1] || s[1] == '+')) ? s + 1 : strchr(s, '+');
        if (plus && *plus != '+') plus = nullptr;
        const size_t n = plus ? size_t(plus - s) : strlen(s);
        MKey ck;
        if (out.n < 3 && !keyCode(s, n, out.sc[out.n]) && n == 1 && charKey(s[0], ck)) {
            // A single character such as "<", "!" or ",": shifted ones hold shift together with the key.
            if (ck.shift) {
                if (out.n >= 2) return false;
                out.sc[out.n++] = 0x2A;
            }
            out.sc[out.n] = ck.sc;
        } else if (out.n >= 3 || !keyCode(s, n, out.sc[out.n])) {
            return false;
        }
        ++out.n;
        if (!plus) break;
        s = plus + 1;
    }
    out.kind = out.n > 1 ? KeySpec::Macro : KeySpec::Key;
    return true;
}

bool resolveScumm(const char *spec, ScummAct &out)
{
    out = ScummAct();
    if (!spec || !*spec) return false;
    struct Named { const char *name; ScummAct::Kind kind; };
    static const Named kActs[] = {{"@back", ScummAct::Back}, {"@skip", ScummAct::Skip}, {"@pause", ScummAct::Pause},
                                  {"@menu", ScummAct::Menu}, {"@lclick", ScummAct::LClick}, {"@rclick", ScummAct::RClick},
                                  {"@rightclick", ScummAct::RClick}, {"@type", ScummAct::Type},
                                  {"@draft+", ScummAct::DraftFwd}, {"@draft-", ScummAct::DraftRev}};
    for (const Named &a : kActs)
        if (!strcasecmp(spec, a.name)) { out.kind = a.kind; return true; }
    if (!strncasecmp(spec, "note:", 5) && spec[5] && !spec[6]) { out.kind = ScummAct::Note; out.code = spec[5]; return true; }
    struct Key { const char *name; int code; };
    static const Key kNames[] = {{"up", 17}, {"down", 18}, {"right", 19}, {"left", 20}, {"stop", 21}, {"bksp", 8},
                                 {"tab", 9}, {"enter", 13}, {"esc", 27}, {"space", 32}};
    for (const Key &k : kNames)
        if (!strcasecmp(spec, k.name)) { out.code = k.code; return true; }
    if (spec[0] >= 32 && spec[0] < 127 && !spec[1]) { out.code = spec[0]; return true; }
    return false;
}
namespace {
const char *const kJoyNames[JoyDirs] = {"up", "down", "left", "right", "upleft", "upright", "downleft", "downright", "center"};
const char *const kJoyDefault[4] = {"up", "down", "left", "right"};

bool joyKeySpecOk(const char *spec)
{
    KeySpec k;
    if (!resolveKeys(spec, k)) return false;
    return k.kind == KeySpec::Sequence || ((k.kind == KeySpec::Key || k.kind == KeySpec::Macro) && k.n <= 2);
}
}  // namespace

bool joyBinding(const JoyDef &j, int dir, uint8_t sc[4], int &n, const char *&macro)
{
    n = 0;
    macro = nullptr;
    if (dir < 0 || dir >= JoyDirs) return false;
    const char *spec = j.keys[dir][0] ? j.keys[dir] : (dir < 4 ? kJoyDefault[dir] : nullptr);
    if (spec) {
        KeySpec k;
        if (!resolveKeys(spec, k)) return false;
        if (k.kind == KeySpec::Sequence) { macro = spec; return true; }
        for (int i = 0; i < k.n; ++i) sc[n++] = k.sc[i];
        return n > 0;
    }
    if (dir == JoyCenter) return false;   // no default: the dead zone only acts when `joy.center` is set
    const int vert = dir == JoyUpLeft || dir == JoyUpRight ? JoyUp : JoyDown;
    const int horz = dir == JoyUpLeft || dir == JoyDownLeft ? JoyLeft : JoyRight;
    uint8_t a[4], b[4];
    int na = 0, nb = 0;
    const char *ma = nullptr, *mb = nullptr;
    if (!joyBinding(j, vert, a, na, ma) || !joyBinding(j, horz, b, nb, mb) || ma || mb) return false;
    for (int i = 0; i < na && n < 4; ++i) sc[n++] = a[i];
    for (int i = 0; i < nb && n < 4; ++i) sc[n++] = b[i];
    return n > 0;
}

namespace {
struct Preset { const char *label, *keys, *color; int16_t x, y, w, h; };

// Reference panel 800x480. Touch buttons (platformer): picture 4:3 between two button columns, cheat strip below.
const Preset kPlatformer[] = {
    {"<", "@back", "muted", 5, 8, 174, 100}, {"Menu", "esc", "muted", 821, 8, 174, 100},
    {"^", "up", "blue", 5, 113, 174, 141}, {"v", "down", "blue", 5, 258, 174, 141},
    {"Bomb", "alt", "red", 5, 403, 174, 141}, {"Jump", "ctrl", "green", 5, 548, 174, 141},
    {"Enter", "enter", "muted", 5, 693, 174, 141},
    {"^", "up", "blue", 821, 113, 174, 141}, {"v", "down", "blue", 821, 258, 174, 141},
    {"Bomb", "alt", "red", 821, 403, 174, 141}, {"Jump", "ctrl", "green", 821, 548, 174, 141},
    {"Enter", "enter", "muted", 821, 693, 174, 141},
    {"<", "left", "blue", 5, 842, 174, 150}, {">", "right", "blue", 821, 842, 174, 150},
    {"Life", "c+0+f10", "muted", 184, 842, 156, 150}, {"Debug", "tab+f12+del", "muted", 343, 842, 156, 150},
    {"God", "f10+shift+g", "muted", 502, 842, 156, 150}, {"Warp", "f10+shift+w", "muted", 661, 842, 156, 150},
};
// Mouse emulation (touch pad): button column on the left, picture fills the rest.
const Preset kMouse[] = {
    {"<", "@back", "muted", 5, 8, 120, 150}, {"R", "@rightclick", "muted", 5, 167, 120, 150},
    {"Esc", "esc", "muted", 5, 325, 120, 150},
};

void fill(Layout &l, const Preset *p, int n)
{
    for (int i = 0; i < n && l.nButtons < kMaxButtons; ++i) {
        ButtonDef &b = l.buttons[l.nButtons++];
        copy(b.label, sizeof(b.label), p[i].label, strlen(p[i].label));
        copy(b.keys, sizeof(b.keys), p[i].keys, strlen(p[i].keys));
        copy(b.color, sizeof(b.color), p[i].color, strlen(p[i].color));
        b.x = p[i].x; b.y = p[i].y; b.w = p[i].w; b.h = p[i].h;
    }
}
}  // namespace

void applyPreset(Layout &l, bool buttonsControls)
{
    if (!l.preset[0]) { const char *d = buttonsControls ? "platformer" : "mouse"; copy(l.preset, sizeof(l.preset), d, strlen(d)); };
    const bool plat = !strcasecmp(l.preset, "platformer");
    const bool mouse = !strcasecmp(l.preset, "mouse");
    if (!plat && !mouse) return;   // "none" or unknown: only what the game.ini says
    if (!l.aspectW) { l.aspectW = plat ? 4 : 10; l.aspectH = plat ? 3 : 7; }
    if (!l.hasMargin) {
        l.hasMargin = true;
        if (plat) { l.margin[0] = 184; l.margin[1] = 0; l.margin[2] = 184; l.margin[3] = 208; }
        else { l.margin[0] = 125; l.margin[1] = l.margin[2] = l.margin[3] = 0; }
    }
    if (l.nButtons == 0) {
        if (plat) fill(l, kPlatformer, int(sizeof(kPlatformer) / sizeof(kPlatformer[0])));
        else fill(l, kMouse, int(sizeof(kMouse) / sizeof(kMouse[0])));
    }
}

bool safeRelPath(const char *rel)
{
    if (!rel || !*rel || rel[0] == '/' || rel[0] == '\\') return false;
    if (strchr(rel, '\\') || strchr(rel, ':')) return false;
    for (const char *s = rel; *s;) {
        const char *e = strchr(s, '/');
        const size_t n = e ? size_t(e - s) : strlen(s);
        if (n == 2 && s[0] == '.' && s[1] == '.') return false;
        if (!e) break;
        s = e + 1;
    }
    return true;
}

void parseCategory(const char *text, const char *folder, Entry &out)
{
    out = Entry();
    Line ln;
    const char *p = skipBom(text ? text : "");
    while (nextLine(p, ln))
        if (!commonKey(out, ln)) unknown(out, ln);
    defaults(out, folder);
}

void parseGame(const char *text, const char *folder, Game &out)
{
    out = Game();
    Line ln;
    const char *p = skipBom(text ? text : "");
    while (nextLine(p, ln)) {
        if (commonKey(out, ln)) continue;
        if (!strcmp(ln.key, "type")) {
            copy(out.type, sizeof(out.type), ln.val, strlen(ln.val));
            for (char *c = out.type; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "execute")) {
            if (safeRelPath(ln.val)) copy(out.execute, sizeof(out.execute), ln.val, strlen(ln.val));
            else out.pathRejected = true;
        } else if (!strcmp(ln.key, "args")) {
            copy(out.args, sizeof(out.args), ln.val, strlen(ln.val));
        } else if (!strcmp(ln.key, "pointer")) {
            out.hidePointer = !strcasecmp(ln.val, "off") || !strcmp(ln.val, "0") || !strcasecmp(ln.val, "no");
        } else if (!strcmp(ln.key, "sensitivity")) {
            int v;
            if (parseInt(ln.val, v)) out.mouseSpeed = v < 25 ? 25 : (v > 400 ? 400 : v);
        } else if (!strcmp(ln.key, "extmouse")) {
            int v;
            if (parseInt(ln.val, v)) out.extMouseSpeed = v < 25 ? 25 : (v > 400 ? 400 : v);
        } else if (!strcmp(ln.key, "mips")) {
            out.showMips = !(!strcasecmp(ln.val, "off") || !strcmp(ln.val, "0") || !strcasecmp(ln.val, "no"));
        } else if (!strcmp(ln.key, "log")) {
            out.logLevel = !strcasecmp(ln.val, "debug") ? 2 : (!strcasecmp(ln.val, "basic") || !strcasecmp(ln.val, "on") ? 1 : 0);
        } else if (!strcmp(ln.key, "optimize")) {
            if (safeRelPath(ln.val)) copy(out.optimize, sizeof(out.optimize), ln.val, strlen(ln.val));
            else out.pathRejected = true;
        } else if (!strncmp(ln.key, "img-", 4) && ln.key[4] >= 'a' && ln.key[4] <= 'c' && !ln.key[5]) {
            if (safeRelPath(ln.val) && !strchr(ln.val, '/') && strlen(ln.val) < sizeof(out.img[0]))
                copy(out.img[ln.key[4] - 'a'], sizeof(out.img[0]), ln.val, strlen(ln.val));
            else out.pathRejected = true;
        } else if (!strcmp(ln.key, "fix")) {
            out.fixes |= parseFixes(ln.val, out.badFixes);
        } else if (!strcmp(ln.key, "clock")) {
            if (!parseMips(ln.val, out.clockIps)) out.clockRejected = true;
        } else if (!strcmp(ln.key, "controls")) {
            copy(out.controls, sizeof(out.controls), ln.val, strlen(ln.val));
            for (char *c = out.controls; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "gameid")) {
            copy(out.gameId, sizeof(out.gameId), ln.val, strlen(ln.val));
            for (char *c = out.gameId; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "pattern")) {
            copy(out.pattern, sizeof(out.pattern), ln.val, strlen(ln.val));
        } else if (!strcmp(ln.key, "index")) {
            copy(out.index, sizeof(out.index), ln.val, strlen(ln.val));
            for (char *c = out.index; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "features")) {
            copy(out.features, sizeof(out.features), ln.val, strlen(ln.val));
            for (char *c = out.features; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "platform")) {
            copy(out.platform, sizeof(out.platform), ln.val, strlen(ln.val));
            for (char *c = out.platform; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "music")) {
            copy(out.music, sizeof(out.music), ln.val, strlen(ln.val));
            for (char *c = out.music; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "files")) {
            copy(out.files, sizeof(out.files), ln.val, strlen(ln.val));
        } else if (!strcmp(ln.key, "variant")) {
            copy(out.variant, sizeof(out.variant), ln.val, strlen(ln.val));
        } else if (!strcmp(ln.key, "group")) {
            copy(out.group, sizeof(out.group), ln.val, strlen(ln.val));
        } else if (!strcmp(ln.key, "groupdescription")) {
            copy(out.groupDescription, sizeof(out.groupDescription), ln.val, strlen(ln.val));
        } else if (!strcmp(ln.key, "engine")) {
            copy(out.engine, sizeof(out.engine), ln.val, strlen(ln.val));
            for (char *c = out.engine; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "layout")) {
            copy(out.layout.preset, sizeof(out.layout.preset), ln.val, strlen(ln.val));
            for (char *c = out.layout.preset; *c; ++c) *c = char(tolower((unsigned char)*c));
        } else if (!strcmp(ln.key, "aspect")) {
            const char *colon = strchr(ln.val, ':');
            int w = 0, h = 0;
            char a[8], b[8];
            if (colon) { copy(a, sizeof(a), ln.val, size_t(colon - ln.val)); copy(b, sizeof(b), colon + 1, strlen(colon + 1)); }
            if (colon && parseInt(a, w) && parseInt(b, h) && w > 0 && h > 0) { out.layout.aspectW = w; out.layout.aspectH = h; }
            else ++out.layout.badLines;
        } else if (!strcmp(ln.key, "margin")) {
            int m[4] = {0, 0, 0, 0}, n = 0;
            bool ok = true;
            for (const char *s = ln.val; ok;) {
                const char *bar = strchr(s, '|');
                char f[12];
                copy(f, sizeof(f), s, bar ? size_t(bar - s) : strlen(s));
                if (n >= 4 || !parsePercent(f, m[n])) ok = false;
                else ++n;
                if (!bar) break;
                s = bar + 1;
            }
            if (ok && n == 4 && m[0] + m[2] < 1000 && m[1] + m[3] < 1000) {
                out.layout.hasMargin = true;
                for (int i = 0; i < 4; ++i) out.layout.margin[i] = m[i];
            } else {
                ++out.layout.badLines;
            }
        } else if (!strcmp(ln.key, "button")) {
            // label|keys|x|y|w|h[|color]
            char f[7][28], keysField[80];
            int n = 0;
            for (const char *s = ln.val; n < 7;) {
                const char *bar = strchr(s, '|');
                char *dst = n == 1 ? keysField : f[n];
                copy(dst, n == 1 ? sizeof(keysField) : sizeof(f[n]), s, bar ? size_t(bar - s) : strlen(s));
                for (char *q = dst; *q; ++q) if (*q == ' ') memmove(q, q + 1, strlen(q));
                ++n;
                if (!bar) break;
                s = bar + 1;
            }
            ButtonDef b;
            KeySpec ks;
            int v[4] = {0, 0, 0, 0};
            ScummAct sa;
            bool ok = (n == 6 || n == 7) && (resolveKeys(keysField, ks) || resolveScumm(keysField, sa));
            for (int i = 0; ok && i < 4; ++i) ok = parsePercent(f[2 + i], v[i]);
            if (ok && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= 1000 && v[1] + v[3] <= 1000 && out.layout.nButtons < kMaxButtons) {
                copy(b.label, sizeof(b.label), f[0], strlen(f[0]));
                copy(b.keys, sizeof(b.keys), keysField, strlen(keysField));
                if (n == 7) copy(b.color, sizeof(b.color), f[6], strlen(f[6]));
                b.x = int16_t(v[0]); b.y = int16_t(v[1]); b.w = int16_t(v[2]); b.h = int16_t(v[3]);
                out.layout.buttons[out.layout.nButtons++] = b;
            } else {
                ++out.layout.badLines;
            }
        } else if (!strcmp(ln.key, "pad")) {
            // x|y|w|h (SCUMM touch pad)
            char f[4][12];
            int n = 0, v[4] = {0, 0, 0, 0};
            for (const char *s = ln.val; n < 4;) {
                const char *bar = strchr(s, '|');
                copy(f[n], sizeof(f[n]), s, bar ? size_t(bar - s) : strlen(s));
                ++n;
                if (!bar) break;
                s = bar + 1;
            }
            bool ok = n == 4;
            for (int i = 0; ok && i < 4; ++i) ok = parsePercent(f[i], v[i]);
            if (ok && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= 1000 && v[1] + v[3] <= 1000) {
                out.layout.pad.present = true;
                out.layout.pad.x = int16_t(v[0]); out.layout.pad.y = int16_t(v[1]);
                out.layout.pad.w = int16_t(v[2]); out.layout.pad.h = int16_t(v[3]);
            } else {
                ++out.layout.badLines;
            }
        } else if (!strcmp(ln.key, "joystick")) {
            // x|y|w|h
            char f[4][12];
            int n = 0, v[4] = {0, 0, 0, 0};
            for (const char *s = ln.val; n < 4;) {
                const char *bar = strchr(s, '|');
                copy(f[n], sizeof(f[n]), s, bar ? size_t(bar - s) : strlen(s));
                ++n;
                if (!bar) break;
                s = bar + 1;
            }
            bool ok = n == 4;
            for (int i = 0; ok && i < 4; ++i) ok = parsePercent(f[i], v[i]);
            if (ok && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= 1000 && v[1] + v[3] <= 1000) {
                JoyDef &j = out.layout.joy;
                j.present = true;
                j.x = int16_t(v[0]); j.y = int16_t(v[1]); j.w = int16_t(v[2]); j.h = int16_t(v[3]);
            } else {
                ++out.layout.badLines;
            }
        } else if (!strncmp(ln.key, "joy.", 4)) {
            JoyDef &j = out.layout.joy;
            const char *name = ln.key + 4;
            int dir = -1;
            for (int i = 0; i < JoyDirs; ++i) if (!strcmp(name, kJoyNames[i])) dir = i;
            char spec[40];
            copy(spec, sizeof(spec), ln.val, strlen(ln.val));
            for (char *q = spec; *q; ++q) if (*q == ' ') memmove(q, q + 1, strlen(q));
            int v = 0;
            if (dir >= 0 && strlen(ln.val) < sizeof(spec) && joyKeySpecOk(spec)) memcpy(j.keys[dir], spec, strlen(spec) + 1);
            else if (!strcmp(name, "deadzone") && parseInt(ln.val, v) && v >= 0 && v <= 80) j.deadzone = v;
            else if (!strcmp(name, "diag") && (!strcasecmp(ln.val, "on") || !strcasecmp(ln.val, "off"))) j.diagonals = !strcasecmp(ln.val, "on");
            else ++out.layout.badLines;
        } else if (!strcmp(ln.key, "version")) {
            int v; if (parseInt(ln.val, v)) out.version = v;
        } else {
            unknown(out, ln);
        }
    }
    defaults(out, folder);
    if (strcmp(out.type, "scumm")) applyPreset(out.layout, !strcmp(out.controls, "buttons"));   // SCUMM: only what the file says
}

}  // namespace GameIni
