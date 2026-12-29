#include "cover_art.h"

#include <stdio.h>
#include <string.h>

#include <new>

#include "cover_scale.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "lvgl_private.h"

#if !LV_USE_LODEPNG
#error "Cover images require LV_USE_LODEPNG"
#endif

static const char *TAG = "cover";

namespace CoverArt {
namespace {

constexpr size_t kMaxFile = 64 * 1024;
constexpr int kMaxSide = 128;

struct Anim {
    uint8_t *px[kMaxFrames] = {};
    lv_image_dsc_t dsc[kMaxFrames] = {};
    int count = 0;
    int cur = 0;
    lv_obj_t *picture = nullptr;
    lv_timer_t *timer = nullptr;
};

void *psram(size_t n)
{
    return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

uint32_t be32(const uint8_t *p)
{
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

// Decodes one PNG file into a box x box BGRA buffer (PSRAM, caller frees), or nullptr. A file that exists but
// cannot be used is logged with the reason.
uint8_t *loadFrame(const char *path, int box)
{
    FILE *f = fopen(path, "rb");
    if (!f) return nullptr;
    auto *data = static_cast<uint8_t *>(psram(kMaxFile + 1));
    const size_t size = data ? fread(data, 1, kMaxFile + 1, f) : 0;
    fclose(f);
    uint8_t *out = nullptr;
    const char *why = nullptr;
    static const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!data) why = "no memory";
    else if (size < 33 || memcmp(data, signature, 8) || memcmp(data + 12, "IHDR", 4)) why = "not a PNG";
    else if (size > kMaxFile) why = "file too large";
    else {
        // Bound the dimensions before the decoder can allocate its output.
        const uint32_t w = be32(data + 16), h = be32(data + 20);
        if (w < 1 || h < 1 || w > uint32_t(kMaxSide) || h > uint32_t(kMaxSide)) {
            why = "image too large";
        } else {
            lv_image_dsc_t image{};
            image.header.magic = LV_IMAGE_HEADER_MAGIC;
            image.header.cf = LV_COLOR_FORMAT_RAW_ALPHA;
            image.data = data;
            image.data_size = size;
            lv_image_decoder_dsc_t decoded{};
            lv_image_decoder_args_t args{};
            args.no_cache = true;
            if (lv_image_decoder_open(&decoded, &image, &args) != LV_RESULT_OK) {
                why = "decode failed";
            } else {
                const auto *buf = decoded.decoded;
                if (buf && buf->header.w == w && buf->header.h == h &&
                    (buf->header.cf == LV_COLOR_FORMAT_ARGB8888 || buf->header.cf == LV_COLOR_FORMAT_XRGB8888)) {
                    out = static_cast<uint8_t *>(psram(size_t(box) * box * 4));
                    if (out) CoverScale::fitBox(buf->data, int(w), int(h), int(buf->header.stride), out, box);
                    else why = "no memory";
                } else {
                    why = "unsupported pixel format";
                }
                lv_image_decoder_close(&decoded);
            }
        }
    }
    if (!out) ESP_LOGW(TAG, "cover %s: %s (%u bytes)", path, why ? why : "unusable", unsigned(size));
    heap_caps_free(data);
    return out;
}
void freeAnim(Anim *a)
{
    if (a->timer) lv_timer_delete(a->timer);
    for (uint8_t *p : a->px) heap_caps_free(p);
    delete a;
}

}  // namespace

bool applyFiles(lv_obj_t *card, const char *const *paths, int count)
{
    if (!card || !paths || count < 1) return false;
    lv_obj_t *iconBox = lv_obj_get_child(card, 0);
    if (!iconBox) return false;
    // A new object has width 0 until the layout runs; without this the box was always too small.
    lv_obj_update_layout(iconBox);
    const int box = int(lv_obj_get_width(iconBox)) - 2;
    if (box < 8) { ESP_LOGW(TAG, "cover %s: icon box too small (%d)", paths[0], box); return false; }
    Anim *a = new (std::nothrow) Anim;
    if (!a) return false;
    for (int p = 0; p < count && a->count < kMaxFrames; ++p) {
        const int i = a->count;
        a->px[i] = loadFrame(paths[p], box);
        if (!a->px[i]) continue;
        lv_image_dsc_t &d = a->dsc[i];
        d.header.magic = LV_IMAGE_HEADER_MAGIC;
        d.header.cf = LV_COLOR_FORMAT_ARGB8888;
        d.header.w = box;
        d.header.h = box;
        d.header.stride = box * 4;
        d.data = a->px[i];
        d.data_size = size_t(box) * box * 4;
        ++a->count;
    }
    if (!a->count) { freeAnim(a); return false; }
    ESP_LOGI(TAG, "cover %s: %d frame(s), box %d", paths[0], a->count, box);

    while (lv_obj_get_child_count(iconBox)) lv_obj_delete(lv_obj_get_child(iconBox, 0));
    lv_obj_t *picture = lv_image_create(iconBox);
    a->picture = picture;
    lv_image_set_src(picture, &a->dsc[0]);
    lv_obj_set_size(picture, box, box);
    lv_obj_center(picture);
    lv_obj_set_clickable(picture, false);
    if (a->count > 1) {
        a->timer = lv_timer_create([](lv_timer_t *t) {
            auto *anim = static_cast<Anim *>(lv_timer_get_user_data(t));
            anim->cur = (anim->cur + 1) % anim->count;
            lv_image_set_src(anim->picture, &anim->dsc[anim->cur]);
        }, kFrameMs, a);
    }
    lv_obj_add_event_cb(picture, [](lv_event_t *e) { freeAnim(static_cast<Anim *>(lv_event_get_user_data(e))); },
                        LV_EVENT_DELETE, a);
    return true;
}

bool apply(lv_obj_t *card, const char *dir)
{
    if (!dir) return false;
    static char names[kMaxFrames][320];   // LVGL task only; the paths are used before this returns
    const char *list[kMaxFrames];
    int n = 0;
    for (int i = 0; i < kMaxFrames; ++i) {
        if (i == 0) snprintf(names[i], sizeof(names[i]), "%s/cover.png", dir);
        else snprintf(names[i], sizeof(names[i]), "%s/cover%d.png", dir, i + 1);
        // Frames end at the first missing file.
        FILE *f = fopen(names[i], "rb");
        if (!f) break;
        fclose(f);
        list[n++] = names[i];
    }
    return n && applyFiles(card, list, n);
}

}  // namespace CoverArt
