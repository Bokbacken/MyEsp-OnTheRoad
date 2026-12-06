#pragma once
#include <cstddef>
#include <cstdint>
#include <stdio.h>
#include "esp_log.h"
#include "lang.h"
#include "my_storage.h"

// Per-player overrides of game settings. The guest (id 0) holds the device default, which each
// game keeps in its own storage; a player stores only the values they changed, every other
// field is INHERIT and follows the guest default.
namespace PlayerPrefs {
constexpr uint8_t INHERIT = 0xFF;

template <size_t N>
void load(char game, uint16_t id, uint8_t (&own)[N])
{
    for (auto &v : own) v = INHERIT;
    if (!id) return;
    char key[12];
    snprintf(key, sizeof(key), "%c%u", game, unsigned(id));
    MyNvs::Handle h("plprefs", true);
    uint8_t stored[N];
    if (h && h.blobSize(key) == N && h.getBlob(key, stored, N)) {
        for (size_t i = 0; i < N; ++i) own[i] = stored[i];
    }
}

template <size_t N>
void save(char game, uint16_t id, const uint8_t (&own)[N])
{
    if (!id) return;
    char key[12];
    snprintf(key, sizeof(key), "%c%u", game, unsigned(id));
    MyNvs::Handle h("plprefs", false);
    if (!h || !h.setBlob(key, own, N) || !h.commit()) ESP_LOGE("plprefs", "cannot save player settings");
}

// "Applies to: ..." line shown above a game's settings.
inline void appliesTo(char *out, size_t cap, uint16_t id, const char *name)
{
    if (!id) snprintf(out, cap, "%s", tr(Str::SETTINGS_APPLIES_GUEST));
    else snprintf(out, cap, tr(Str::SETTINGS_APPLIES_PLAYER), name);
}
}  // namespace PlayerPrefs
