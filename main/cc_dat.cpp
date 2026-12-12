#include "cc_dat.h"

#include <ctype.h>
#include <string.h>

namespace Cc {

namespace {

uint16_t rd16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }

// Expands one run-length coded layer (0xFF count value) into CELLS bytes.
bool unpackLayer(const uint8_t *p, size_t len, uint8_t *out) {
    size_t n = 0, i = 0;
    while (i < len) {
        if (p[i] == 0xFF) {
            if (i + 2 >= len) return false;
            unsigned cnt = p[i + 1];
            uint8_t v = p[i + 2];
            if (n + cnt > size_t(CELLS)) return false;
            for (unsigned k = 0; k < cnt; ++k) out[n++] = v;
            i += 3;
        } else {
            if (n >= size_t(CELLS)) return false;
            out[n++] = p[i++];
        }
    }
    return n == size_t(CELLS);
}

void copyText(char *dst, size_t cap, const uint8_t *src, size_t len) {
    size_t n = 0;
    while (n < len && n + 1 < cap && src[n]) { dst[n] = char(src[n]); ++n; }
    dst[n] = 0;
}

}  // namespace

bool Dat::open(const uint8_t *data, size_t size) {
    m_offsets.clear();
    m_data = nullptr;
    if (!data || size < 6) return false;
    uint32_t magic = uint32_t(rd16(data)) | (uint32_t(rd16(data + 2)) << 16);
    if (magic != DAT_MAGIC && magic != DAT_MAGIC_LYNX) return false;
    m_lynx = magic == DAT_MAGIC_LYNX;
    unsigned count = rd16(data + 4);
    size_t pos = 6;
    for (unsigned i = 0; i < count; ++i) {
        if (pos + 2 > size) break;
        size_t len = rd16(data + pos);
        if (len < 8 || pos + 2 + len > size) break;   // Fixed header is 8 bytes
        m_offsets.push_back(uint32_t(pos));
        pos += 2 + len;
    }
    m_data = data;
    m_size = size;
    return !m_offsets.empty();
}

unsigned Dat::number(unsigned index) const {
    if (index >= m_offsets.size()) return 0;
    return rd16(m_data + m_offsets[index] + 2);
}

int Dat::findPassword(const char *password) const {
    if (!password) return -1;
    while (*password == ' ') ++password;
    char want[10] = "";
    size_t n = 0;
    while (password[n] && password[n] != ' ' && n < sizeof(want) - 1) {
        want[n] = char(toupper(static_cast<unsigned char>(password[n])));
        ++n;
    }
    if (n == 0) return -1;
    Level l;
    for (unsigned i = 0; i < m_offsets.size(); ++i) {
        if (level(i, l) && strcmp(l.password, want) == 0) return int(i);
    }
    return -1;
}

bool Dat::level(unsigned index, Level &out) const {
    if (index >= m_offsets.size()) return false;
    const uint8_t *rec = m_data + m_offsets[index];
    size_t len = rd16(rec);
    const uint8_t *p = rec + 2, *end = p + len;
    out = Level();
    out.number = rd16(p);
    out.timeLimit = rd16(p + 2);
    out.chipsNeeded = rd16(p + 4);
    p += 8;   // number, time, chips, map detail
    for (int layer = 0; layer < 2; ++layer) {
        if (p + 2 > end) return false;
        size_t n = rd16(p);
        p += 2;
        if (p + n > end) return false;
        if (!unpackLayer(p, n, layer == 0 ? out.top : out.bottom)) return false;
        p += n;
    }
    if (p + 2 > end) return true;   // No optional fields
    size_t optLen = rd16(p);
    p += 2;
    if (p + optLen > end) optLen = size_t(end - p);
    const uint8_t *o = p, *oEnd = p + optLen;
    while (o + 2 <= oEnd) {
        unsigned type = o[0], flen = o[1];
        const uint8_t *d = o + 2;
        if (d + flen > oEnd) break;
        switch (type) {
        case 3: copyText(out.title, sizeof(out.title), d, flen); break;
        case 7: copyText(out.hint, sizeof(out.hint), d, flen); break;
        case 8: copyText(out.password, sizeof(out.password), d, flen); break;
        case 6:
            if (!out.password[0]) {
                size_t k = 0;
                for (; k < flen && k + 1 < sizeof(out.password) && d[k]; ++k) out.password[k] = char(d[k] ^ 0x99);
                out.password[k] = 0;
            }
            break;
        case 4:
            for (unsigned k = 0; k + 10 <= flen && out.trapCount < MAX_LINKS; k += 10) {
                Link &l = out.traps[out.trapCount++];
                l = {uint8_t(rd16(d + k)), uint8_t(rd16(d + k + 2)), uint8_t(rd16(d + k + 4)), uint8_t(rd16(d + k + 6))};
            }
            break;
        case 5:
            for (unsigned k = 0; k + 8 <= flen && out.cloneCount < MAX_LINKS; k += 8) {
                Link &l = out.clones[out.cloneCount++];
                l = {uint8_t(rd16(d + k)), uint8_t(rd16(d + k + 2)), uint8_t(rd16(d + k + 4)), uint8_t(rd16(d + k + 6))};
            }
            break;
        case 10:
            for (unsigned k = 0; k + 2 <= flen && out.monsterCount < MAX_MONSTERS; k += 2) {
                out.monsters[out.monsterCount][0] = d[k];
                out.monsters[out.monsterCount][1] = d[k + 1];
                ++out.monsterCount;
            }
            break;
        default: break;
        }
        o = d + flen;
    }
    return true;
}

}  // namespace Cc
