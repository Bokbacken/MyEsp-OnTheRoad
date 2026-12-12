// Z-machine (Infocom / Inform) interpreter, based on Frotz (GPL-2+).
// Text-only: the host receives screen text and supplies typed characters.
#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void *user;
    // Text for the player, one or more lines.
    void (*out)(void *user, const char *text, size_t len);
    // Next input character (Enter = '\n'); blocks. Return -1 to end the game.
    int (*in)(void *user);
} zport_host_t;

// Runs the story to completion (z_quit, fatal error, or in() == -1).
// save_dir holds the one save slot per story (may be empty = working dir).
// Returns 0 on a normal end, nonzero on a fatal story error.
int zport_run(const char *story_path, const char *save_dir, const zport_host_t *host, int cols, int rows);

#ifdef __cplusplus
}
#endif