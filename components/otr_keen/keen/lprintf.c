#include <stdio.h>
#include <stdarg.h>
#include "keen.h"
#include "lprintf.fdh"

#define CKLOGFILENAME            "ck.log"
EXT_RAM_ATTR char crash_reason[2048];

void lprintf(const char *str, ...)
{
va_list ar;
char buf[512];

	va_start(ar, str);
	vsnprintf(buf, sizeof(buf), str, ar);
	va_end(ar);
	otrKeenLog(0, buf);
}

void crash(const char *str, ...)
{
va_list ar;
char buf[512];

	va_start(ar, str);
	vsnprintf(buf, sizeof(buf), str, ar);
	va_end(ar);
	
	lprintf("> Crash! Kaboom! ** %s\n", buf);
	strncpy(crash_reason, buf, sizeof(crash_reason) - 1);
	otrKeenLog(1, buf);
	crashflag = 1;
}

// initilize the console that lprintf outputs to.
char lprintf_init(void)
{
	return 0;
}

void lprintf_close(void)
{
}
