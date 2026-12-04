// fw_update_logic.h - pure helpers for the release update check (host-testable).
#pragma once

#include <stdint.h>
#include <string.h>

namespace FwUpdateLogic {

constexpr const char *MANIFEST_URL = "https://github.com/Bokbacken/MyEsp-OnTheRoad/releases/latest/download/update.json";
constexpr const char *ASSET_PREFIX = "https://github.com/Bokbacken/MyEsp-OnTheRoad/releases/download/";

// "1.2.3" (optional leading 'v', anything after the third number is ignored).
inline bool parseVersion(const char *text, uint32_t out[3])
{
    if (!text) return false;
    if (*text == 'v') text++;
    for (int part = 0; part < 3; part++) {
        if (*text < '0' || *text > '9') return false;
        uint32_t value = 0;
        while (*text >= '0' && *text <= '9') {
            value = value * 10 + (uint32_t)(*text - '0');
            if (value > 100000) return false;
            text++;
        }
        out[part] = value;
        if (part < 2) {
            if (*text != '.') return false;
            text++;
        }
    }
    return true;
}

// True only when both versions parse and remote is strictly greater than local.
inline bool isNewer(const char *remote, const char *local)
{
    uint32_t r[3], l[3];
    if (!parseVersion(remote, r) || !parseVersion(local, l)) return false;
    for (int i = 0; i < 3; i++)
        if (r[i] != l[i]) return r[i] > l[i];
    return false;
}

// Downloads are limited to this project's release assets over HTTPS.
inline bool trustedAssetUrl(const char *url)
{
    const size_t prefix = strlen(ASSET_PREFIX);
    if (!url || strlen(url) <= prefix || strlen(url) > 300 || strncmp(url, ASSET_PREFIX, prefix) != 0) return false;
    for (const char *p = url + prefix; *p; p++)
        if (*p <= ' ' || *p == '\\' || (*p == '.' && p[1] == '.')) return false;
    return true;
}

}  // namespace FwUpdateLogic
