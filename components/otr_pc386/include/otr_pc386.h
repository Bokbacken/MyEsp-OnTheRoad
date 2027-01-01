#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

// Headless measurement run of the x86 PC track: boots /sdcard/bios/bios.bin + vgabios.bin + /sdcard/img/freedos.img
// for `seconds`, logs the guest's text screen and approximate instructions per second to the serial log.
// Starts its own task and returns at once; false if it could not be started.
bool otr_pc386_start_test(int seconds);

#ifdef __cplusplus
}
#endif
