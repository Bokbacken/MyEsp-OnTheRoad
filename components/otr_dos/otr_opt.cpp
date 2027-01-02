#include "otr_opt.h"

#include <cstdlib>
#include <cstring>
#include <utility>

namespace otr_dos {
namespace {

struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    double n = 0;
    std::string s;
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;
    const J *get(const char *k) const {
        for (const auto &kv : o) if (kv.first == k) return &kv.second;
        return nullptr;
    }
};

struct P {
    const char *p, *e;
    bool ok = true;
    void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p; }
    bool lit(const char *w) {
        const size_t n = strlen(w);
        if ((size_t)(e - p) < n || memcmp(p, w, n)) return false;
        p += n;
        return true;
    }
    bool str(std::string &out) {
        if (p >= e || *p != '"') return false;
        ++p;
        while (p < e && *p != '"') {
            if (*p == '\\' && p + 1 < e) {
                ++p;
                out += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p;   // \uXXXX is not needed here
            } else out += *p;
            ++p;
        }
        if (p >= e) return false;
        ++p;
        return true;
    }
    bool val(J &v, int depth) {
        if (depth > 8) return false;
        ws();
        if (p >= e) return false;
        if (*p == '{') {
            v.t = J::Obj;
            ++p;
            ws();
            if (p < e && *p == '}') { ++p; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!str(k)) return false;
                ws();
                if (p >= e || *p != ':') return false;
                ++p;
                J c;
                if (!val(c, depth + 1)) return false;
                v.o.emplace_back(std::move(k), std::move(c));
                ws();
                if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == '}') { ++p; return true; }
                return false;
            }
        }
        if (*p == '[') {
            v.t = J::Arr;
            ++p;
            ws();
            if (p < e && *p == ']') { ++p; return true; }
            for (;;) {
                J c;
                if (!val(c, depth + 1)) return false;
                v.a.push_back(std::move(c));
                ws();
                if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == ']') { ++p; return true; }
                return false;
            }
        }
        if (*p == '"') { v.t = J::Str; return str(v.s); }
        if (lit("true")) { v.t = J::Bool; v.n = 1; return true; }
        if (lit("false")) { v.t = J::Bool; return true; }
        if (lit("null")) return true;
        char *end = nullptr;
        std::string num(p, (size_t)(e - p) < 32 ? (size_t)(e - p) : 32);
        v.n = strtod(num.c_str(), &end);
        if (end == num.c_str()) return false;
        v.t = J::Num;
        p += end - num.c_str();
        return true;
    }
};

int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Hex bytes; "??" (or "..") is a wildcard. Spaces are ignored.
bool parseMatch(const std::string &s, std::vector<uint8_t> &bytes, std::vector<uint8_t> &mask) {
    std::string t;
    for (char c : s) if (c != ' ') t += c;
    if (t.empty() || t.size() % 2 || t.size() > 128) return false;
    for (size_t i = 0; i < t.size(); i += 2) {
        if ((t[i] == '?' && t[i + 1] == '?') || (t[i] == '.' && t[i + 1] == '.')) { bytes.push_back(0); mask.push_back(0); continue; }
        const int h = hexv(t[i]), l = hexv(t[i + 1]);
        if (h < 0 || l < 0) return false;
        bytes.push_back((uint8_t)(h << 4 | l));
        mask.push_back(1);
    }
    return true;
}

bool intField(const J &o, const char *k, int lo, int hi, int &out) {
    const J *f = o.get(k);
    if (!f || f->t != J::Num || f->n < lo || f->n > hi) return false;
    out = (int)f->n;
    return true;
}

}  // namespace

bool parseOpt(const char *text, size_t len, OptFile &out) {
    out = OptFile();
    J root;
    P p{text, text + len};
    if (!p.val(root, 0) || root.t != J::Obj) { out.error = "invalid JSON"; return false; }
    int fmt = 0;
    if (!intField(root, "format", 1, 1000000, fmt)) { out.error = "missing format"; return false; }
    out.format = fmt;
    if (fmt > kOptMaxFormat) { out.error = "format too new"; return false; }
    const J *pats = root.get("patterns");
    if (!pats) return true;
    if (pats->t != J::Arr) { out.error = "patterns is not a list"; return false; }
    for (const J &pat : pats->a) {
        const J *type = pat.t == J::Obj ? pat.get("type") : nullptr;
        if (type && type->t == J::Str && type->s == "counter-wait-loop") {
            CounterWaitLoop c;
            const J *m = pat.get("match"), *at = pat.get("ipAt");
            int counterAt = 0, lastAt = 0, limitAt = 0;
            bool good = m && m->t == J::Str && parseMatch(m->s, c.bytes, c.mask) && intField(pat, "counterAt", 0, 126, counterAt) &&
                        intField(pat, "lastAt", 0, 126, lastAt) && intField(pat, "limitAt", 0, 126, limitAt) &&
                        counterAt + 2 <= (int)c.bytes.size() && lastAt + 2 <= (int)c.bytes.size() && limitAt + 1 <= (int)c.bytes.size() &&
                        at && at->t == J::Arr && !at->a.empty() && at->a.size() <= 16;
            if (good) {
                for (const J &v : at->a) {
                    if (v.t != J::Num || v.n < 0 || v.n >= (double)c.bytes.size()) { good = false; break; }
                    c.ipAt.push_back((int)v.n);
                }
            }
            if (!good) { ++out.ignored; continue; }
            c.counterAt = counterAt;
            c.lastAt = lastAt;
            c.limitAt = limitAt;
            out.counterLoops.push_back(std::move(c));
            continue;
        }
        if (type && type->t == J::Str && type->s == "tick-wait-loop") {
            TickWaitLoop t;
            const J *m = pat.get("match"), *at = pat.get("ipAt");
            int lastAt = 0, limitAt = 0;
            bool good = m && m->t == J::Str && parseMatch(m->s, t.bytes, t.mask) && intField(pat, "lastAt", 0, 126, lastAt) &&
                        intField(pat, "limitAt", 0, 126, limitAt) && lastAt + 2 <= (int)t.bytes.size() && limitAt + 2 <= (int)t.bytes.size() &&
                        at && at->t == J::Arr && !at->a.empty() && at->a.size() <= 16;
            if (good) {
                for (const J &v : at->a) {
                    if (v.t != J::Num || v.n < 0 || v.n >= (double)t.bytes.size()) { good = false; break; }
                    t.ipAt.push_back((int)v.n);
                }
            }
            if (!good) { ++out.ignored; continue; }
            t.lastAt = lastAt;
            t.limitAt = limitAt;
            out.tickLoops.push_back(std::move(t));
            continue;
        }
        if (!type || type->t != J::Str || type->s != "wait-flag-loop") { ++out.ignored; continue; }
        WaitFlagLoop w;
        const J *m = pat.get("match");
        int flagAt = 0, value = 0xFF, per = 4;
        const J *at = pat.get("ipAt");
        bool good = m && m->t == J::Str && parseMatch(m->s, w.bytes, w.mask) && intField(pat, "flagAt", 0, 126, flagAt) &&
                    flagAt + 2 <= (int)w.bytes.size() && at && at->t == J::Arr && !at->a.empty() && at->a.size() <= 16;
        if (good && pat.get("value")) good = intField(pat, "value", 0, 255, value);
        if (good && pat.get("perRound")) good = intField(pat, "perRound", 1, 64, per);
        if (good) {
            for (const J &v : at->a) {
                if (v.t != J::Num || v.n < 0 || v.n >= (double)w.bytes.size()) { good = false; break; }
                w.ipAt.push_back((int)v.n);
            }
        }
        if (!good) { ++out.ignored; continue; }
        w.flagAt = flagAt;
        w.value = (uint8_t)value;
        w.perRound = per;
        out.loops.push_back(std::move(w));
    }
    return true;
}

WaitFlagLoop lemmingsWaitLoop() {
    // dec cx ; jnz +5 ; and dx,dx ; jz out ; dec dx ; cmp byte [X],0FFh ; jnz back
    WaitFlagLoop w;
    w.bytes = {0x49, 0x75, 0x05, 0x23, 0xD2, 0x74, 0x0A, 0x4A, 0x80, 0x3E, 0, 0, 0xFF, 0x75, 0xF1};
    w.mask = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1};
    w.flagAt = 10;
    w.value = 0xFF;
    w.perRound = 4;
    w.ipAt = {0, 1, 8, 13};
    return w;
}

}  // namespace otr_dos
