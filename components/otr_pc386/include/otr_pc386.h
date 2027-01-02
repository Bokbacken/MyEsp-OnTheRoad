#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Headless measurement run of the x86 PC track: boots /sdcard/bios/bios.bin + vgabios.bin + /sdcard/img/freedos.img
// for `seconds`, logs the guest's text screen and approximate instructions per second to the serial log.
// Starts its own task and returns at once; false if it could not be started.
// Optional: floppy file in /sdcard/img for B: and the command typed on B: after boot (empty: Landmark test).
void otr_pc386_set_job(const char *floppyB, const char *cmd);
bool otr_pc386_start_test(int seconds);
// Game library start: full paths of up to three images (empty = none). Images up to 2.88 MB are floppies (A:, then B:),
// larger ones hard disks (C:); a third floppy is ignored. `cmd` is typed after boot (empty: nothing). Runs until the view
// reports inactive (Back). Starts at once, no settle delay; follow with otr_pc386_start_test(0).
void otr_pc386_set_images(const char *a, const char *b, const char *c, const char *cmd);

// Input for the running guest, callable from any task: Linux input keycode (KEY_A = 30 ...) and pressed state;
// relative mouse movement (y down), wheel and buttons (bit 0 left, 1 right, 2 middle). Ignored when no guest runs.
void otr_pc386_key(int linuxCode, bool down);
void otr_pc386_mouse(int dx, int dy, int wheel, int buttons);
// Sound for the app mixer: adds n mono samples (22.05 kHz) to `acc`, scaled by gainQ8 (256 = unity). Any task.
void otr_pc386_audio_render(int32_t *acc, int n, int gainQ8);

// Optional screen for the test: show() is called once when the guest starts, present() with the guest's RGB565 frame
// (width x height, stride width) whenever it changed, and done() when the test ends. active() says whether present() may be called.
typedef struct {
	void (*show)(void);
	void (*present)(const uint16_t *fb, int width, int height, int picX, int picY, int picW, int picH);
	bool (*active)(void);
	void (*done)(void);
} Pc386View;
void otr_pc386_set_view(const Pc386View *view);

#ifdef __cplusplus
}
#endif
