/* SDL 1.2 subset for CloneKeen (see SDL.h). The engine thread calls these; the UI reads the published frame
 * and feeds keys through otrKeenPollKey(). */
#include "SDL.h"
#include "SDL_system.h"

#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern const char *otrKeenBaseDir(void);
extern void otrKeenAudioCallback(Uint8 *stream, int len);

static SDL_PixelFormat s_fmt8 = {0, 0, 0, 0};
static SDL_AudioSpec s_audio;
static int s_audioOpen = 0;

int SDL_Init(Uint32 flags)
{
    (void)flags;
    return 0;
}

void SDL_Quit(void) {}

void SDL_Delay(Uint32 ms)
{
    TickType_t t = pdMS_TO_TICKS(ms);
    if (!t) t = 1;
    vTaskDelay(t);
}

Uint32 SDL_GetTicks(void) { return (Uint32)(esp_timer_get_time() / 1000); }

const char *SDL_GetError(void) { return ""; }

char *SDL_getenv(const char *name)
{
    (void)name;
    return NULL;
}

void SDL_WM_SetCaption(const char *title, const char *icon)
{
    (void)title;
    (void)icon;
}

int SDL_ShowCursor(int toggle) { return toggle; }

SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags)
{
    (void)bpp;
    (void)flags;
    SDL_Surface *s = (SDL_Surface *)heap_caps_calloc(1, sizeof(SDL_Surface), MALLOC_CAP_8BIT);
    if (!s) return NULL;
    s->w = width;
    s->h = height;
    s->pitch = width;
    s->format = &s_fmt8;
    s->pixels = heap_caps_calloc((size_t)width * height, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s->pixels) s->pixels = heap_caps_calloc((size_t)width * height, 1, MALLOC_CAP_8BIT);
    s->ownsPixels = 1;
    if (!s->pixels) {
        heap_caps_free(s);
        return NULL;
    }
    return s;
}

SDL_Surface *SDL_CreateRGBSurfaceFrom(void *pixels, int width, int height, int depth, int pitch, Uint32 rmask,
                                      Uint32 gmask, Uint32 bmask, Uint32 amask)
{
    (void)depth;
    (void)rmask;
    (void)gmask;
    (void)bmask;
    (void)amask;
    SDL_Surface *s = (SDL_Surface *)heap_caps_calloc(1, sizeof(SDL_Surface), MALLOC_CAP_8BIT);
    if (!s) return NULL;
    s->w = width;
    s->h = height;
    s->pitch = pitch;
    s->format = &s_fmt8;
    s->pixels = pixels;
    return s;
}

void SDL_FreeSurface(SDL_Surface *s)
{
    if (!s) return;
    if (s->ownsPixels) heap_caps_free(s->pixels);
    heap_caps_free(s);
}

int SDL_SetColors(SDL_Surface *s, SDL_Color *colors, int first, int n)
{
    if (!s || !colors || first < 0 || first + n > 256) return 0;
    memcpy(&s->palette[first], colors, (size_t)n * sizeof(SDL_Color));
    return 1;
}

int SDL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
    int sx = srcrect ? srcrect->x : 0, sy = srcrect ? srcrect->y : 0;
    int w = srcrect ? srcrect->w : src->w, h = srcrect ? srcrect->h : src->h;
    int dx = dstrect ? dstrect->x : 0, dy = dstrect ? dstrect->y : 0;
    if (sx < 0) { w += sx; dx -= sx; sx = 0; }
    if (sy < 0) { h += sy; dy -= sy; sy = 0; }
    if (dx < 0) { w += dx; sx -= dx; dx = 0; }
    if (dy < 0) { h += dy; sy -= dy; dy = 0; }
    if (sx + w > src->w) w = src->w - sx;
    if (sy + h > src->h) h = src->h - sy;
    if (dx + w > dst->w) w = dst->w - dx;
    if (dy + h > dst->h) h = dst->h - dy;
    if (w <= 0 || h <= 0) return 0;
    const Uint8 *sp = (const Uint8 *)src->pixels + (size_t)sy * src->pitch + sx;
    Uint8 *dp = (Uint8 *)dst->pixels + (size_t)dy * dst->pitch + dx;
    for (int y = 0; y < h; ++y, sp += src->pitch, dp += dst->pitch) memcpy(dp, sp, (size_t)w);
    return 0;
}

int SDL_FillRect(SDL_Surface *dst, SDL_Rect *r, Uint32 color)
{
    int x = r ? r->x : 0, y = r ? r->y : 0, w = r ? r->w : dst->w, h = r ? r->h : dst->h;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > dst->w) w = dst->w - x;
    if (y + h > dst->h) h = dst->h - y;
    for (int j = 0; j < h; ++j) memset((Uint8 *)dst->pixels + (size_t)(y + j) * dst->pitch + x, (int)color, (size_t)(w > 0 ? w : 0));
    return 0;
}

int SDL_Flip(SDL_Surface *screen)
{
    otrKeenPublishFrame((const uint8_t *)screen->pixels, screen->pitch, screen->w, screen->h, screen->palette);
    return 0;
}

int SDL_PollEvent(SDL_Event *ev)
{
    int sym, down;
    int r = otrKeenPollKey(&sym, &down);
    if (!r) return 0;
    memset(ev, 0, sizeof(*ev));
    if (r < 0) { ev->type = SDL_QUIT; return 1; }
    ev->type = down ? SDL_KEYDOWN : SDL_KEYUP;
    ev->key.type = ev->type;
    ev->key.keysym.sym = sym;
    return 1;
}

const char *SDL_GetKeyName(SDLKey key)
{
    static char buf[8];
    if (key > 32 && key < 127) {
        buf[0] = (char)key;
        buf[1] = 0;
    } else {
        snprintf(buf, sizeof(buf), "#%d", (int)key);
    }
    return buf;
}

int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained)
{
    s_audio = *desired;
    s_audio.size = desired->samples;
    if (obtained) *obtained = s_audio;
    desired->size = s_audio.size;
    s_audioOpen = 1;
    return 0;
}

void SDL_PauseAudio(int pause_on) { (void)pause_on; }

void SDL_CloseAudio(void) { s_audioOpen = 0; }

/* U8 mix with the 128 midpoint as silence. */
void SDL_MixAudio(Uint8 *dst, const Uint8 *src, Uint32 len, int volume)
{
    for (Uint32 i = 0; i < len; ++i) {
        int v = (int)dst[i] + (((int)src[i] - 128) * volume) / SDL_MIX_MAXVOLUME;
        dst[i] = (Uint8)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
}

/* Called from the mixer thread: runs the engine's waveform callback at its own 44.1 kHz rate. */
void otrKeenRunAudio(Uint8 *stream, int len)
{
    if (!s_audioOpen || !s_audio.callback) {
        memset(stream, 128, (size_t)len);
        return;
    }
    memset(stream, 128, (size_t)len);
    s_audio.callback(s_audio.userdata, stream, len);
}

int otrKeenAudioFreq(void) { return s_audioOpen ? s_audio.freq : 0; }

/* ---- files: everything lives under /sdcard/otr/keenN ---- */

static void ensureParents(char *path)
{
    for (char *p = path + 1; *p; ++p) {
        if (*p != '/') continue;
        *p = 0;
        mkdir(path, 0777);
        *p = '/';
    }
}

FILE *__fopen(const char *path, const char *mode)
{
    char full[300];
    const char *base = otrKeenBaseDir();
    if (!path || !base) return NULL;
    snprintf(full, sizeof(full), "%s/%s", base, path);
    FILE *f = fopen(full, mode);
    if (f) return f;
    if (mode[0] == 'r' && !strncmp(path, "data/", 5)) {
        // The original game files may sit directly in the episode folder
        snprintf(full, sizeof(full), "%s/%s", base, path + 5);
        return fopen(full, mode);
    }
    if (mode[0] != 'r') {
        snprintf(full, sizeof(full), "%s/%s", base, path);
        ensureParents(full);
        return fopen(full, mode);
    }
    return NULL;
}

unsigned char **alloc2D(int row, int col)
{
    unsigned char **ptr = (unsigned char **)heap_caps_calloc((size_t)row, sizeof(unsigned char *), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ptr) return NULL;
    for (int i = 0; i < row; ++i) {
        ptr[i] = (unsigned char *)heap_caps_malloc((size_t)col, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!ptr[i]) {
            free2D(ptr, row, col);
            return NULL;
        }
    }
    return ptr;
}

void free2D(unsigned char **ptr, int row, int col)
{
    (void)col;
    if (!ptr) return;
    for (int i = 0; i < row; ++i) free(ptr[i]);
    free(ptr);
}
