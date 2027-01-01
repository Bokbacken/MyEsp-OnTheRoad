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

// Optional screen for the test: show() is called once when the guest starts, present() with the guest's RGB565 frame
// (width x height, stride width) whenever it changed, and done() when the test ends. active() says whether present() may be called.
typedef struct {
	void (*show)(void);
	void (*present)(const uint16_t *fb, int width, int height);
	bool (*active)(void);
	void (*done)(void);
} Pc386View;
void otr_pc386_set_view(const Pc386View *view);

#ifdef __cplusplus
}
#endif
