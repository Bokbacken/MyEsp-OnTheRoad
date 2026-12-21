/* Minimal SDL 1.2 subset used by CloneKeen, implemented in keen_sdl.c on top of the device's own
 * frame/audio/input plumbing. Only what CloneKeen calls exists here. */
#ifndef OTR_KEEN_SDL_H
#define OTR_KEEN_SDL_H

#include <stdint.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int16_t Sint16;
typedef int32_t Sint32;

#define SDL_INIT_TIMER 0x1u
#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_VIDEO 0x20u
#define SDL_HWSURFACE 0x1u
#define SDL_HWPALETTE 0x2u
#define SDL_FULLSCREEN 0x4u
#define SDL_ENABLE 1
#define SDL_DISABLE 0
#define SDL_MIX_MAXVOLUME 128
#define AUDIO_U8 0x0008
#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_RIGHT 3

typedef struct {
    Uint8 r, g, b, unused;
} SDL_Color;

typedef struct {
    Sint16 x, y;
    Uint16 w, h;
} SDL_Rect;

typedef struct {
    Uint32 Rmask, Gmask, Bmask, Amask;
} SDL_PixelFormat;

typedef struct {
    int w, h;
    int pitch;
    void *pixels;
    SDL_PixelFormat *format;
    SDL_Color palette[256];
    int ownsPixels;
} SDL_Surface;

typedef int SDLKey;
enum {
    SDLK_BACKSPACE = 8, SDLK_TAB = 9, SDLK_RETURN = 13, SDLK_ESCAPE = 27, SDLK_SPACE = 32,
    SDLK_QUOTE = 39, SDLK_COMMA = 44, SDLK_MINUS = 45, SDLK_PERIOD = 46,
    SDLK_0 = 48, SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9,
    SDLK_SEMICOLON = 59, SDLK_EQUALS = 61, SDLK_UNDERSCORE = 95,
    SDLK_a = 97, SDLK_b, SDLK_c, SDLK_d, SDLK_e, SDLK_f, SDLK_g, SDLK_h, SDLK_i, SDLK_j, SDLK_k,
    SDLK_l, SDLK_m, SDLK_n, SDLK_o, SDLK_p, SDLK_q, SDLK_r, SDLK_s, SDLK_t, SDLK_u, SDLK_v,
    SDLK_w, SDLK_x, SDLK_y, SDLK_z,
    SDLK_DELETE = 127,
    SDLK_KP_MINUS = 269, SDLK_KP_PLUS = 270,
    SDLK_UP = 273, SDLK_DOWN = 274, SDLK_RIGHT = 275, SDLK_LEFT = 276,
    SDLK_F1 = 282, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8, SDLK_F9, SDLK_F10,
    SDLK_RSHIFT = 303, SDLK_LSHIFT = 304, SDLK_RCTRL = 305, SDLK_LCTRL = 306, SDLK_RALT = 307,
    SDLK_LALT = 308,
    SDLK_LAST = 323
};

enum { SDL_NOEVENT = 0, SDL_KEYDOWN = 2, SDL_KEYUP = 3, SDL_MOUSEMOTION = 4, SDL_MOUSEBUTTONDOWN = 5,
       SDL_MOUSEBUTTONUP = 6, SDL_QUIT = 12 };

typedef union {
    Uint8 type;
    struct { Uint8 type; struct { SDLKey sym; } keysym; } key;
    struct { Uint8 type; Uint16 x, y; } motion;
    struct { Uint8 type; Uint8 button; Uint16 x, y; } button;
} SDL_Event;

typedef struct SDL_AudioSpec {
    int freq;
    Uint16 format;
    Uint8 channels;
    Uint8 silence;
    Uint16 samples;
    Uint32 size;
    void (*callback)(void *userdata, Uint8 *stream, int len);
    void *userdata;
} SDL_AudioSpec;

int SDL_Init(Uint32 flags);
void SDL_Quit(void);
void SDL_Delay(Uint32 ms);
Uint32 SDL_GetTicks(void);
const char *SDL_GetError(void);
char *SDL_getenv(const char *name);
void SDL_WM_SetCaption(const char *title, const char *icon);
int SDL_ShowCursor(int toggle);
SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags);
SDL_Surface *SDL_CreateRGBSurfaceFrom(void *pixels, int width, int height, int depth, int pitch, Uint32 rmask,
                                      Uint32 gmask, Uint32 bmask, Uint32 amask);
void SDL_FreeSurface(SDL_Surface *surface);
int SDL_SetColors(SDL_Surface *surface, SDL_Color *colors, int firstcolor, int ncolors);
int SDL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect);
int SDL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color);
int SDL_Flip(SDL_Surface *screen);
int SDL_PollEvent(SDL_Event *event);
const char *SDL_GetKeyName(SDLKey key);
int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained);
void SDL_PauseAudio(int pause_on);
void SDL_CloseAudio(void);
void SDL_MixAudio(Uint8 *dst, const Uint8 *src, Uint32 len, int volume);

/* Hooks into the device side (keen_port.cpp). */
void otrKeenPublishFrame(const uint8_t *pixels, int pitch, int w, int h, const SDL_Color *palette);
int otrKeenPollKey(int *sym, int *down);
void otrKeenLog(int level, const char *msg);
void otrKeenMessage(const char *msg);

#ifdef __cplusplus
}
#endif

#endif

#include "SDL_system.h"
