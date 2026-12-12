/* dumb-frotz.h
 *
 * Frotz os functions for a standard C library and a dumb terminal.
 * Now you can finally play Zork Zero on your Teletype.
 *
 * Copyright 1997, 1998 Alembic Petrofsky <alembic@petrofsky.berkeley.ca.us>.
 * Any use permitted provided this notice stays intact.
 */
#include "../frotz/frotz.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include "otr_zcode.h"

/* The interpreter talks to the host instead of stdio. */
int zp_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int zp_putchar(int c);
int zp_puts(const char *s);
int zp_getchar(void);
void zp_exit(int code) __attribute__((noreturn));
#undef printf
#undef putchar
#undef puts
#undef fputs
#undef fprintf
#undef getchar
#undef fflush
#undef exit
#define printf zp_printf
#define putchar zp_putchar
#define puts zp_puts
#define fputs(s, f) zp_puts(s)
#define fprintf(f, ...) zp_printf(__VA_ARGS__)
#define getchar zp_getchar
#define fflush(f) ((void)0)
#define exit zp_exit

/* from ../common/setup.h */
extern f_setup_t f_setup;

extern bool do_more_prompts;

/* From input.c.  */
bool is_terminator (zchar);

/* dumb-input.c */
bool dumb_handle_setting(const char *setting, bool show_cursor, bool startup);
void dumb_init_input(void);

/* dumb-output.c */
void dumb_init_output(void);
bool dumb_output_handle_setting(const char *setting, bool show_cursor,
				bool startup);
void dumb_show_screen(bool show_cursor);
void dumb_show_prompt(bool show_cursor, char line_type);
void dumb_dump_screen(void);
void dumb_display_user_input(char *);
void dumb_discard_old_input(int num_chars);
void dumb_elide_more_prompt(void);
void dumb_set_picture_cell(int row, int col, char c);


