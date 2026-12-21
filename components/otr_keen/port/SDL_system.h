/* CloneKeen file access: every path is relative to the episode folder on the SD card. */
#ifndef OTR_KEEN_SDL_SYSTEM_H
#define OTR_KEEN_SDL_SYSTEM_H

#include "SDL.h"

#ifdef __cplusplus
extern "C" {
#endif

FILE *__fopen(const char *path, const char *mode);
#define __fclose fclose
#define __fgetc fgetc
#define __fputc fputc
#define __fread fread
#define __fwrite fwrite
#define __fseek fseek
#define __ftell ftell
#define __feof feof
#define __stat(...) 0

unsigned char **alloc2D(int row, int col);
void free2D(unsigned char **ptr, int row, int col);

#ifdef __cplusplus
}
#endif

#endif
