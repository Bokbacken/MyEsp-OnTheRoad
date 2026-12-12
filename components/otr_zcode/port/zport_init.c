/* Frotz os_* glue for the on-device host.  Adapted from Frotz's dumb port
 * (Alembic Petrofsky / David Griffith, GPL-2+): text output and input are
 * redirected to callbacks, there is no blorb, graphics or sound. */
#include <setjmp.h>
#include <stdarg.h>
#include "zport_frotz.h"

bool do_more_prompts;
extern void reset_memory(void);
extern int zf_run(int argc, char *argv[]);
char zport_save_dir[200];

static const zport_host_t *g_host;
static jmp_buf g_exit;
static int g_status;
static int g_cols = 60, g_rows = 24;
static char *g_story;
static char g_name[64];

int zp_putchar(int c)
{
    char ch = (char)c;
    if (g_host && g_host->out)
        g_host->out(g_host->user, &ch, 1);
    return c;
}

int zp_puts(const char *s)
{
    if (g_host && g_host->out)
        g_host->out(g_host->user, s, strlen(s));
    return 0;
}

int zp_printf(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    zp_puts(buf);
    return n;
}

int zp_getchar(void)
{
    return (g_host && g_host->in) ? g_host->in(g_host->user) : EOF;
}

void zp_exit(int code)
{
    g_status = code;
    longjmp(g_exit, 1);
}

void os_quit(void) { zp_exit(0); }

void os_fatal(const char *s, ...)
{
    zp_printf("\nFatal error: %s\n", s);
    zp_exit(1);
}

void os_process_arguments(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    do_more_prompts = FALSE;
    f_setup.story_file = g_story;
    f_setup.story_name = g_name;
    f_setup.save_name = malloc(sizeof g_name + 8);
    sprintf(f_setup.save_name, "%s%s", g_name, EXT_SAVE);
    f_setup.script_name = malloc(sizeof g_name + 8);
    sprintf(f_setup.script_name, "%s%s", g_name, EXT_SCRIPT);
    f_setup.command_name = malloc(sizeof g_name + 8);
    sprintf(f_setup.command_name, "%s%s", g_name, EXT_COMMAND);
}

void os_init_screen(void)
{
    if (h_version >= V5 && f_setup.undo_slots == 0)
        h_flags &= ~UNDO_FLAG;
    h_screen_rows = g_rows;
    h_screen_cols = g_cols;
    h_interpreter_number = h_version == 6 ? INTERP_MSDOS : INTERP_DEC_20;
    h_interpreter_version = 'F';
    dumb_init_input();
    dumb_init_output();
    /* The settings echo a confirmation; keep it away from the player. */
    const zport_host_t *host = g_host;
    g_host = NULL;
    dumb_output_handle_setting("cm", FALSE, TRUE);
    dumb_output_handle_setting("lt0", FALSE, TRUE);
    g_host = host;
}

int os_random_seed(void) { return (int)(time(0) & 0x7fff); }
void os_restart_game(int stage) { (void)stage; }

FILE *os_load_story(void) { return fopen(f_setup.story_file, "rb"); }
int os_storyfile_seek(FILE *fp, long offset, int whence) { return fseek(fp, offset, whence); }
int os_storyfile_tell(FILE *fp) { return (int)ftell(fp); }

void os_init_setup(void)
{
    memset(&f_setup, 0, sizeof f_setup);
    f_setup.undo_slots = 4;
    f_setup.script_cols = 80;
    f_setup.sound = 0;
    f_setup.err_report_mode = ERR_REPORT_NEVER;
}

/* No pictures or colour queries. */
int os_picture_data(int num, int *height, int *width)
{
    (void)num;
    *height = 0;
    *width = 0;
    return 0;
}
void os_draw_picture(int num, int row, int col) { (void)num; (void)row; (void)col; }
int os_peek_colour(void) { return BLACK_COLOUR; }

int zport_run(const char *story_path, const char *save_dir, const zport_host_t *host, int cols, int rows)
{
    const char *base = story_path;
    for (const char *p = story_path; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;
    size_t n = strlen(base);
    const char *dot = strrchr(base, '.');
    if (dot)
        n = (size_t)(dot - base);
    if (n >= sizeof g_name)
        n = sizeof g_name - 1;
    memcpy(g_name, base, n);
    g_name[n] = 0;

    free(g_story);
    g_story = malloc(strlen(story_path) + 1);
    strcpy(g_story, story_path);
    snprintf(zport_save_dir, sizeof zport_save_dir, "%s", save_dir ? save_dir : "");
    g_host = host;
    g_cols = cols;
    g_rows = rows;
    g_status = 0;

    if (setjmp(g_exit) == 0) {
        char *argv[] = {(char *)"zport", NULL};
        zf_run(1, argv);
    } else {
        reset_memory();
    }
    free(f_setup.save_name);
    free(f_setup.script_name);
    free(f_setup.command_name);
    f_setup.save_name = f_setup.script_name = f_setup.command_name = NULL;
    free(g_story);
    g_story = NULL;
    g_host = NULL;
    return g_status;
}
