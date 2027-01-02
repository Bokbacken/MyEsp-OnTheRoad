// Platform layer and headless test runner for tiny386 (see docs/PC386.md).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_private/system_internal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "otr_pc386.h"
#include "pc.h"
#include "i386.h"

static const char *TAG = "pc386";

#define BIOS_PATH "/sdcard/bios/bios.bin"
#define VGABIOS_PATH "/sdcard/bios/vgabios.bin"
#define DISK_PATH "/sdcard/img/freedos.img"

#define FB_W 800
#define FB_H 600

// --- tiny386 platform HAL ---------------------------------------------------------------------------------------

// Not attached: tiny386 can also use the raw SD card as a disk (/dev/mmcblk0), which this port does not offer.
void *rawsd = NULL;

/* Inget nätverk: ne2000 läser pekaren men ingen sändare registreras. */
void (*_Atomic esp32_send_packet)(uint8_t *buf, int size) = NULL;

uint32_t get_uticks()
{
	return (uint32_t) esp_system_get_time();
}

void *bigmalloc(size_t size)
{
	return heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

// pc_new() makes the small device state from a pool inside the guest's memory hole below the VGA BIOS.
static char *pcram;
static long pcram_off;
static long pcram_len;

void *pcmalloc(long size)
{
	size = (size + 31) / 32 * 32;
	if (pcram_off + size > pcram_len) {
		ESP_LOGE(TAG, "pcram exhausted (%ld, %ld of %ld)", size, pcram_off, pcram_len);
		abort();
	}
	void *ret = pcram + pcram_off;
	pcram_off += size;
	return ret;
}

void pcmalloc_init(void *ptr, long len)
{
	pcram = ptr;
	pcram_len = len;
	pcram_off = 0;
}

int load_rom(void *phys_mem, const char *file, uword addr, int backward)
{
	FILE *fp = fopen(file, "rb");
	if (!fp) {
		ESP_LOGE(TAG, "cannot open %s", file);
		return 0;
	}
	fseek(fp, 0, SEEK_END);
	int len = (int) ftell(fp);
	rewind(fp);
	ESP_LOGI(TAG, "%s: %d bytes", file, len);
	char *dst = (char *) phys_mem + addr - (backward ? len : 0);
	if (fread(dst, 1, len, fp) != (size_t) len)
		ESP_LOGW(TAG, "short read of %s", file);
	fclose(fp);
	return len;
}

// --- Headless runner ---------------------------------------------------------------------------------------------

static bool g_dirty;
static unsigned g_redraws, g_presents;
static const Pc386View *g_view;
static int g_picX, g_picY, g_picW, g_picH;   // where the guest's picture is in the frame buffer (set by the VGA code, same task)

void otr_pc386_picture(int x, int y, int w, int h)
{
	g_picX = x;
	g_picY = y;
	g_picW = w;
	g_picH = h;
}

void otr_pc386_set_view(const Pc386View *view)
{
	g_view = view;
}

// Input from other tasks (BLE, touch): a small locked ring drained by the runner, which owns the guest.
typedef struct { int16_t a, b; int8_t c; uint8_t kind; } InEv;   // kind 0 key (a = linux code, b = down), 1 mouse (a = dx, b = dy, c = wheel, buttons in the next slot)
static InEv g_in[64];
static volatile unsigned g_inHead, g_inTail;
static portMUX_TYPE g_inMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool g_inOn;

// Sound: the guest's mixer (AdLib, Sound Blaster, PC speaker) is run here at 44.1 kHz in small blocks, in step with
// the wall clock, and downmixed to the app mixer's 22.05 kHz mono. The app's mixer task reads the ring through
// otr_pc386_audio_render(); one producer, one consumer.
#define AUD_RING 8192   // mono samples (16 KB, PSRAM), a power of two
#define AUD_BLOCK 256   // bytes per mixer_callback call: 64 stereo frames, the most the guest mixer takes
static int16_t *g_audRing;
static volatile unsigned g_audW, g_audR;
static volatile bool g_audOn;

static void audioProduce(PC *pc, int64_t now, int64_t *base, unsigned long *made)
{
	if (!g_audRing) return;
	// Samples due at 22.05 kHz since the start.
	unsigned long due = (unsigned long) ((now - *base) * 22050 / 1000000);
	for (int n = 0; n < 4 && due - *made >= AUD_BLOCK / 8; ++n) {
		if (g_audW - g_audR > AUD_RING / 2) {   // the consumer is behind: drop instead of building latency
			*made = due;
			return;
		}
		int16_t blk[AUD_BLOCK / 2];
		memset(blk, 0, sizeof(blk));
		mixer_callback(pc, (uint8_t *) blk, AUD_BLOCK);
		unsigned w = g_audW;
		for (int i = 0; i < AUD_BLOCK / 8; ++i) {
			const int s = (blk[4 * i] + blk[4 * i + 1] + blk[4 * i + 2] + blk[4 * i + 3]) / 4;
			g_audRing[w++ & (AUD_RING - 1)] = (int16_t) s;
		}
		g_audW = w;
		*made += AUD_BLOCK / 8;
	}
}

void otr_pc386_audio_render(int32_t *acc, int n, int gainQ8)
{
	if (!g_audOn || !g_audRing) return;
	unsigned r = g_audR;
	const unsigned w = g_audW;
	for (int i = 0; i < n && r != w; ++i, ++r)
		acc[i] += (g_audRing[r & (AUD_RING - 1)] * gainQ8) >> 9;
	g_audR = r;
}

static void inPush(InEv e)
{
	if (!g_inOn) return;
	portENTER_CRITICAL(&g_inMux);
	// A mouse event merges into a mouse event queued just before it, so a busy mouse cannot fill the ring
	// and make a key release disappear (the game would then keep walking).
	InEv *last = g_inHead != g_inTail ? &g_in[(g_inHead - 1) & 63] : NULL;
	if (e.kind && last && last->kind) {
		int dx = last->a + e.a, dy = last->b + e.b, w = last->c + e.c;
		last->a = (int16_t) (dx < -32768 ? -32768 : dx > 32767 ? 32767 : dx);
		last->b = (int16_t) (dy < -32768 ? -32768 : dy > 32767 ? 32767 : dy);
		last->c = (int8_t) (w < -128 ? -128 : w > 127 ? 127 : w);
		last->kind = e.kind;
	} else if (g_inHead - g_inTail < 64) {
		g_in[g_inHead++ & 63] = e;
	} else if (!e.kind) {
		// Full: a key event replaces the oldest mouse event if there is one.
		for (unsigned i = g_inTail; i != g_inHead; ++i)
			if (g_in[i & 63].kind) {
				for (unsigned j = i; j != g_inTail; --j) g_in[j & 63] = g_in[(j - 1) & 63];
				++g_inTail;
				g_in[g_inHead++ & 63] = e;
				break;
			}
	}
	portEXIT_CRITICAL(&g_inMux);
}

void otr_pc386_key(int linuxCode, bool down)
{
	InEv e = { (int16_t) linuxCode, down, 0, 0 };
	inPush(e);
}

void otr_pc386_mouse(int dx, int dy, int wheel, int buttons)
{
	InEv e = { (int16_t) dx, (int16_t) dy, (int8_t) wheel, (uint8_t) (1 | (buttons & 7) << 1) };
	inPush(e);
}

static void inDrain(PC *pc)
{
	static int buttons;
	static int64_t lastKey;
	for (;;) {
		InEv e;
		portENTER_CRITICAL(&g_inMux);
		bool have = g_inHead != g_inTail;
		if (have) e = g_in[g_inTail & 63];
		// The guest reads every scancode byte twice (its own handler and the BIOS one). A key sent while the
		// previous one is still unread makes the second read take the next byte, and a release goes missing.
		// So a key waits until the previous one has been read and a few ms have passed.
		if (have && !e.kind) {
			const int64_t now = esp_timer_get_time();
			if (!ps2_kbd_idle(pc->kbd) || now - lastKey < 4000) have = false;
			else lastKey = now;
		}
		if (have) ++g_inTail;
		portEXIT_CRITICAL(&g_inMux);
		if (!have) return;
		if (e.kind == 0) ps2_put_keycode(pc->kbd, e.b, e.a);
		else {
			buttons = (e.kind >> 1) & 7;
			ps2_mouse_event(pc->mouse, e.a, e.b, e.c, buttons);
		}
	}
}

static void redraw(void *opaque, int x, int y, int w, int h)
{
	(void) opaque; (void) x; (void) y; (void) w; (void) h;
	g_dirty = true;
	++g_redraws;
}

static void logDma(const char *what)
{
	ESP_LOGI(TAG, "%s: internal free %u (min %u), DMA free %u largest %u (min %u)", what,
		 (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
		 (unsigned) heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
		 (unsigned) heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
		 (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
		 (unsigned) heap_caps_get_minimum_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
	// The P4 has no separate IRAM (no MALLOC_CAP_EXEC): code can run from any internal block, so its largest free block is the room for hot code.
	ESP_LOGI(TAG, "%s: internal largest free block %u", what,
		 (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}

static bool fileExists(const char *p)
{
	struct stat st;
	return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

// The VGA RAM keeps the four planes interleaved; in text mode plane 0 holds the character, plane 1 the attribute.
// diagnostic: no native code is made while set (file /sdcard/pc386_nojit)
int jit_off;

// diagnostic: the picture as the emulation drew it, as a 24-bit BMP, to tell a wrong picture from a wrong screen
static void dumpFb(const u8 *fb, int px, int py, int pw, int ph, const char *name)
{
	FILE *f = fopen(name, "wb");
	if (!f) return;
	const uint32_t rowBytes = ((uint32_t) pw * 3 + 3) & ~3u;
	const uint32_t size = 54 + rowBytes * (uint32_t) ph;
	uint8_t h[54] = {'B', 'M'};
	memcpy(h + 2, &size, 4);
	h[10] = 54;
	h[14] = 40;
	const int32_t w32 = pw, h32 = ph;
	memcpy(h + 18, &w32, 4);
	memcpy(h + 22, &h32, 4);
	h[26] = 1;
	h[28] = 24;
	fwrite(h, 1, 54, f);
	uint8_t *row = malloc(rowBytes);
	if (row) {
		for (int y = ph - 1; y >= 0; --y) {
			const uint16_t *s = (const uint16_t *) fb + (size_t) (py + y) * FB_W + px;
			memset(row, 0, rowBytes);
			for (int x = 0; x < pw; ++x) {
				const uint16_t c = s[x];
				row[x * 3] = (uint8_t) ((c & 31) * 255 / 31);
				row[x * 3 + 1] = (uint8_t) (((c >> 5) & 63) * 255 / 63);
				row[x * 3 + 2] = (uint8_t) ((c >> 11) * 255 / 31);
			}
			fwrite(row, 1, rowBytes, f);
		}
		free(row);
	}
	fclose(f);
}

static void dumpText(const PC *pc)
{
	char line[81];
	bool any = false;
	for (int r = 0; r < 25; ++r) {
		int n = 0;
		for (int c = 0; c < 80; ++c) {
			const unsigned char ch = (unsigned char) pc->vga_mem[(r * 80 + c) * 4];
			line[n++] = (ch >= 32 && ch < 127) ? (char) ch : ' ';
		}
		while (n > 0 && line[n - 1] == ' ') --n;
		line[n] = 0;
		if (n) { any = true; ESP_LOGI(TAG, "|%s", line); }
	}
	if (!any) ESP_LOGI(TAG, "text screen is blank");
}

// Scripted keyboard input: only the game library's start command is typed (Linux input key codes; shift for ':').
struct ScriptStep { int atSec; const char *text; };
static const struct ScriptStep NO_SCRIPT[] = {{0, ""}};   // the measurement run sends no keys
static char g_floppyB[48];   // file name in /sdcard/img, empty: b.img
static char g_cmd[32];       // command typed on B: after boot, empty: the Landmark script
static char g_cmdLine[34];
static const struct ScriptStep *SCRIPT = NO_SCRIPT;
static size_t SCRIPT_N = 0;

// Game library mode: explicit image paths (A:, B:, and a third one that must be a hard disk), no time limit.
static bool g_game;
static char g_gameImg[3][340];
static struct ScriptStep g_gameScript[] = {{25, g_cmdLine}};

void otr_pc386_set_images(const char *a, const char *b, const char *c, const char *cmd)
{
	const char *src[3] = {a, b, c};
	for (int i = 0; i < 3; ++i) snprintf(g_gameImg[i], sizeof(g_gameImg[i]), "%s", src[i] ? src[i] : "");
	snprintf(g_cmd, sizeof(g_cmd), "%s", cmd ? cmd : "");
	g_game = true;
}

void otr_pc386_set_job(const char *floppyB, const char *cmd)
{
	snprintf(g_floppyB, sizeof(g_floppyB), "%s", floppyB ? floppyB : "");
	snprintf(g_cmd, sizeof(g_cmd), "%s", cmd ? cmd : "");
}

static bool charKey(char c, int *code, bool *shift)
{
	static const unsigned char letters[26] = {30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50,
						  49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44};
	*shift = false;
	if (c >= 'a' && c <= 'z') c -= 32;
	if (c == '.') { *code = 52; return true; }
	if (c >= 'A' && c <= 'Z') { *code = letters[c - 'A']; return true; }
	if (c >= '1' && c <= '9') { *code = 2 + (c - '1'); return true; }
	if (c == '0') { *code = 11; return true; }
	if (c == '\n') { *code = 28; return true; }
	if (c == ' ') { *code = 57; return true; }
	if (c == ':') { *code = 39; *shift = true; return true; }
	return false;
}

// Sends one queued character every 80 ms: press, hold, release.
struct KeyFeed { char q[64]; int head, tail, code; bool shift, down; int64_t next; };

static void feedText(struct KeyFeed *k, const char *s)
{
	while (*s && k->tail < (int) sizeof(k->q)) k->q[k->tail++] = *s++;
}

static void feedStep(struct KeyFeed *k, PC *pc, int64_t now)
{
	if (now < k->next) return;
	if (k->down) {
		ps2_put_keycode(pc->kbd, 0, k->code);
		if (k->shift) ps2_put_keycode(pc->kbd, 0, 42);
		k->down = false;
	} else if (k->head < k->tail) {
		if (charKey(k->q[k->head++], &k->code, &k->shift)) {
			if (k->shift) ps2_put_keycode(pc->kbd, 1, 42);
			ps2_put_keycode(pc->kbd, 1, k->code);
			k->down = true;
		}
	} else {
		k->head = k->tail = 0;
		return;
	}
	k->next = now + 80000;
}

// --- Profile build (-DPC386_PROF): where the time and the instructions go, reported every 5 s ---------------------

#ifdef PC386_PROF
int64_t prof_dev_us, prof_cpu_us;   // pc.c: devices before the CPU core, and the core itself
static int64_t prof_vga_us, prof_present_us, prof_yield_us;
extern unsigned long prof_vw8, prof_vw16, prof_vw32, prof_vws, prof_vwsb, prof_vr, prof_gr_calls, prof_gr_skipped;   // vga.c
#ifdef FAST_JIT
extern unsigned long jit_n_compiled, jit_n_refused, jit_n_failed, jit_n_dropped, jit_n_full, jit_code_bytes;
extern unsigned long jit_m_calls, jit_m_steps, jit_m_us;
#endif

#define HOT_N 256
static struct hotEntry { uint32_t sel, blk, n; uint8_t pm; } *g_hot;   // CS:IP in 64-byte blocks, allocated in PSRAM at the first sample
static unsigned g_hotTotal, g_hotLost;

// Samples where the guest is between two steps; the step length is fixed, so it is a fair picture of where the time goes.
static void profSample(PC *pc)
{
	if (!g_hot && !(g_hot = heap_caps_calloc(HOT_N, sizeof(*g_hot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))) return;
	CPUI386_State st;
	cpui386_get_state(pc->cpu, &st);
	const uint32_t sel = st.seg[1], blk = st.ip >> 6;
	const uint8_t pm = st.cr0 & 1;
	unsigned h = (sel * 31u + blk) & (HOT_N - 1);
	for (int i = 0; i < 8; ++i, h = (h + 1) & (HOT_N - 1)) {
		if (g_hot[h].n == 0) { g_hot[h].sel = sel; g_hot[h].blk = blk; g_hot[h].pm = pm; }
		if (g_hot[h].sel == sel && g_hot[h].blk == blk && g_hot[h].pm == pm) { ++g_hot[h].n; ++g_hotTotal; return; }
	}
	++g_hotLost;
}

static void profReport(const PC *pc, int64_t windowUs, long instr)
{
	static int64_t last[4];
	static unsigned long lv[6], lj[4];
	const int64_t cur[4] = {prof_dev_us, prof_cpu_us, prof_vga_us, prof_present_us};
	const double w = (double) windowUs;
	const int64_t yieldUs = prof_yield_us;
	static int64_t lastYield;
	const double cpu = (cur[1] - last[1]) / w * 100, dev = (cur[0] - last[0]) / w * 100, vga = (cur[2] - last[2]) / w * 100;
	const double pres = (cur[3] - last[3]) / w * 100, yld = (yieldUs - lastYield) / w * 100;
	ESP_LOGI(TAG, "prof time: cpu core %.0f%%, devices %.0f%%, vga refresh %.0f%%, present %.0f%%, yield %.0f%%, rest %.0f%%",
		 cpu, dev, vga, pres, yld, 100 - cpu - dev - vga - pres - yld);
	for (int i = 0; i < 4; ++i) last[i] = cur[i];
	lastYield = yieldUs;

	const double sec = w / 1e6;
	const unsigned long v[6] = {prof_vw8, prof_vw16, prof_vw32, prof_vws, prof_vwsb, prof_vr};
	ESP_LOGI(TAG, "prof vga/s: write8 %.0f, write16 %.0f, write32 %.0f, string %.0f (%.0f B), read8 %.0f",
		 (v[0] - lv[0]) / sec, (v[1] - lv[1]) / sec, (v[2] - lv[2]) / sec, (v[3] - lv[3]) / sec, (v[4] - lv[4]) / sec, (v[5] - lv[5]) / sec);
	for (int i = 0; i < 6; ++i) lv[i] = v[i];
	static unsigned long lg[2];
	ESP_LOGI(TAG, "prof vga refresh/s: asked %.1f, skipped by the cap %.1f, drawn %.1f",
		 (prof_gr_calls - lg[0]) / sec, (prof_gr_skipped - lg[1]) / sec, ((prof_gr_calls - lg[0]) - (prof_gr_skipped - lg[1])) / sec);
	lg[0] = prof_gr_calls; lg[1] = prof_gr_skipped;
#ifdef FAST_JIT
	const unsigned long j[4] = {jit_m_calls, jit_m_steps, jit_m_us, jit_n_compiled};
	ESP_LOGI(TAG, "prof jit: %.0f%% of instructions in native code (%.1f per run), compiled +%lu (%lu in all, %lu refused, %lu failed, %lu dropped, %lu full), compile time %lu ms, code %lu KB",
		 instr > 0 ? 100.0 * (j[1] - lj[1]) / instr : 0.0, (j[0] - lj[0]) ? (double) (j[1] - lj[1]) / (j[0] - lj[0]) : 0.0,
		 j[3] - lj[3], jit_n_compiled, jit_n_refused, jit_n_failed, jit_n_dropped, jit_n_full, (j[2] - lj[2]) / 1000, jit_code_bytes / 1024);
	for (int i = 0; i < 4; ++i) lj[i] = j[i];
#endif

	for (int k = 0; k < 4 && g_hotTotal; ++k) {
		int best = 0;
		for (int i = 1; i < HOT_N; ++i)
			if (g_hot[i].n > g_hot[best].n) best = i;
		if (!g_hot[best].n) break;
		char hex[3 * 16 + 1] = "";
		if (!g_hot[best].pm) {
			const uint32_t lin = (g_hot[best].sel << 4) + (g_hot[best].blk << 6);
			if (lin + 16 <= (uint32_t) pc->phys_mem_size) {
				int o = 0;
				for (int b = 0; b < 16; ++b) o += snprintf(hex + o, 4, "%02X ", (unsigned char) pc->phys_mem[lin + b]);
			}
		}
		ESP_LOGI(TAG, "prof hot %d: %04X:%04X %s %.1f%% %s", k + 1, (unsigned) g_hot[best].sel, (unsigned) (g_hot[best].blk << 6),
			 g_hot[best].pm ? "PM" : "RM", 100.0 * g_hot[best].n / g_hotTotal, hex);
		g_hot[best].n = 0;   // out of the ranking; the table is cleared below
		g_hot[best].sel = 0xFFFFFFFF;
	}
	if (g_hotLost) ESP_LOGI(TAG, "prof hot: %u samples did not fit the table", g_hotLost);
	if (g_hot) memset(g_hot, 0, HOT_N * sizeof(*g_hot));
	g_hotTotal = g_hotLost = 0;
}
#define PROF(x) x
#else
#define PROF(x)
#endif

static void runTest(void *arg)
{
	const int seconds = g_game ? 0 : (int) (intptr_t) arg;
	if (!g_game) vTaskDelay(pdMS_TO_TICKS(20000));   // let the normal boot settle first
	static const char *const files[] = {BIOS_PATH, VGABIOS_PATH, DISK_PATH};
	for (size_t i = 0; i < (g_game ? 2 : sizeof(files) / sizeof(files[0])); ++i) {
		if (!fileExists(files[i])) {
			ESP_LOGE(TAG, "missing %s, test not run", files[i]);
			vTaskDelete(NULL);
			return;
		}
	}
#ifdef FAST_JIT
	ESP_LOGI(TAG, "start: %d s, CPU core: pre-decoding + native code (JIT)", seconds);
#else
	ESP_LOGI(TAG, "start: %d s, CPU core: pre-decoding", seconds);
#endif
	ESP_LOGI(TAG, "PSRAM free before: %u, internal free: %u", (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
		 (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL));

	PCConfig conf;
	memset(&conf, 0, sizeof(conf));
	conf.bios = BIOS_PATH;
	conf.vga_bios = VGABIOS_PATH;
	conf.mem_size = 16 * 1024 * 1024;
	conf.vga_mem_size = 1024 * 1024;
	struct stat st;
	static char bPath[80];
	if (g_game) {
		int fl = 0, hd = 0;
		for (int i = 0; i < 3; ++i) {
			const char *p = g_gameImg[i];
			if (!p[0]) continue;
			if (stat(p, &st) != 0) {
				ESP_LOGW(TAG, "img-%c: %s not found", 'a' + i, p);
				continue;
			}
			if (st.st_size <= 2949120 && fl < 2) {
				conf.fdd[fl] = p;
				ESP_LOGI(TAG, "%s: floppy %c:", p, 'A' + fl++);
			} else if (st.st_size > 2949120 && hd < 4) {
				conf.disks[hd] = p;
				ESP_LOGI(TAG, "%s: hard disk %d", p, hd++);
			} else {
				ESP_LOGW(TAG, "%s ignored: at most two floppies", p);
			}
		}
		if (g_cmd[0]) {
			snprintf(g_cmdLine, sizeof(g_cmdLine), "%s\n", g_cmd);
			SCRIPT = g_gameScript;
			SCRIPT_N = sizeof(g_gameScript) / sizeof(g_gameScript[0]);
		}
	} else {
	// En diskett-avbild (högst 2,88 MB) kopplas som A:, annars som hårddisk.
	if (stat(DISK_PATH, &st) == 0 && st.st_size <= 2949120) {
		conf.fdd[0] = DISK_PATH;
		ESP_LOGI(TAG, "%s: %ld bytes, used as floppy A:", DISK_PATH, (long) st.st_size);
	} else {
		conf.disks[0] = DISK_PATH;
	}
	// Valfri andra diskett (B:), t.ex. gjord med tools/make_floppy_img.py.
	snprintf(bPath, sizeof(bPath), "/sdcard/img/%s", g_floppyB[0] ? g_floppyB : "b.img");
	if (fileExists(bPath)) {
		conf.fdd[1] = bPath;
		ESP_LOGI(TAG, "%s used as floppy B:", bPath);
	} else {
		ESP_LOGW(TAG, "%s not found", bPath);
	}
	}
	conf.fill_cmos = 1;
	conf.width = FB_W;
	conf.height = FB_H;
	conf.cpu_gen = 4;
	conf.fpu = 0;

	// 64-byte aligned: the PPA reads it for the panel.
	u8 *fb = heap_caps_aligned_calloc(64, 1, FB_W * FB_H * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
	PC *pc = fb ? pc_new(redraw, NULL, fb, &conf) : NULL;
	if (!pc) {
		ESP_LOGE(TAG, "out of memory");
		vTaskDelete(NULL);
		return;
	}
	logDma("before guest start");
	load_bios_and_reset(pc);
	pc->boot_start_time = get_uticks();

	const int64_t t0 = esp_timer_get_time();
	int64_t tLast = t0, tDump = t0, tYield = t0;
	int dumpStage = 0;
	long cycLast = 0;
	struct KeyFeed feed;
	memset(&feed, 0, sizeof(feed));
	size_t scriptNext = 0;
	uint32_t shownHash = 0;
	int64_t tPresent = t0;
	int64_t tVga = t0;
	g_inHead = g_inTail = 0;
	g_inOn = true;
	{
		extern int vga_force_full;
		struct stat st;
		vga_force_full = stat("/sdcard/pc386_fullredraw", &st) == 0;
		jit_off = stat("/sdcard/pc386_nojit", &st) == 0;
		ESP_LOGI(TAG, "jit: %s", jit_off ? "off (pc386_nojit)" : "on");
		ESP_LOGI(TAG, "vga: %s", vga_force_full ? "every picture drawn whole (pc386_fullredraw)" : "changed parts only");
	}
	if (!g_audRing) g_audRing = heap_caps_calloc(AUD_RING, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
	g_audW = g_audR = 0;
	int64_t audBase = esp_timer_get_time();
	unsigned long audMade = 0;
	g_audOn = g_audRing != NULL;
	if (g_view && g_view->show) g_view->show();
	while (pc->shutdown_state != 8) {
		pc_step(pc);
		PROF(profSample(pc));
		inDrain(pc);
		const int64_t now = esp_timer_get_time();
		if (g_audOn) audioProduce(pc, now, &audBase, &audMade);
		if (now - tVga >= 500) {   // nothing else drives the VGA refresh; the picture is taken at the start of each retrace
			pc_vga_step(pc);
			PROF(prof_vga_us += esp_timer_get_time() - now);
			tVga = now;
		}
		if (scriptNext < SCRIPT_N && now - t0 >= (int64_t) SCRIPT[scriptNext].atSec * 1000000) {
			ESP_LOGI(TAG, "keys: %s", SCRIPT[scriptNext].text[0] == ' ' ? "<space>" : SCRIPT[scriptNext].text);
			feedText(&feed, SCRIPT[scriptNext++].text);
		}
		feedStep(&feed, pc, now);
		if (dumpStage < 3 && now - t0 >= (dumpStage == 0 ? 20000000 : dumpStage == 1 ? 40000000 : 60000000)) {
			struct stat st;
			if (stat("/sdcard/pc386_dumpfb", &st) == 0) {
				char name[32];
				snprintf(name, sizeof(name), "/sdcard/pc386_fb%d.bmp", dumpStage + 1);
				int px = g_picX, py = g_picY, pw = g_picW, ph = g_picH;
				if (pw <= 0 || ph <= 0 || px < 0 || py < 0 || px + pw > FB_W || py + ph > FB_H) {
					px = py = 0;
					pw = FB_W;
					ph = FB_H;
				}
				dumpFb(fb, px, py, pw, ph, name);
				ESP_LOGI(TAG, "picture saved: %s (%dx%d)", name, pw, ph);
			}
			++dumpStage;
		}		if (now - tYield >= 100000) {   // lets the idle task run, otherwise the task watchdog fires
			PROF(const int64_t tyield0 = esp_timer_get_time());
			vTaskDelay(1);
			tYield = esp_timer_get_time();
			PROF(prof_yield_us += tYield - tyield0);
		}
		if (g_view && g_view->present && now - tPresent >= 50000) {
			if ((g_dirty || now - tPresent >= 1000000) && g_view->active && g_view->active()) {
				int px = g_picX, py = g_picY, pw = g_picW, ph = g_picH;
				if (pw <= 0 || ph <= 0 || px < 0 || py < 0 || px + pw > FB_W || py + ph > FB_H) {
					px = py = 0;
					pw = FB_W;
					ph = FB_H;
				}
				// only the rows of the picture, in whole cache lines (the PPA reads memory, not the CPU cache)
				uintptr_t from = ((uintptr_t) fb + (size_t) py * FB_W * 2) & ~(uintptr_t) 127;
				uintptr_t to = ((uintptr_t) fb + (size_t) (py + ph) * FB_W * 2 + 127) & ~(uintptr_t) 127;
				if (from < (uintptr_t) fb) from = (uintptr_t) fb;
				if (to > (uintptr_t) fb + (size_t) FB_W * FB_H * 2) to = (uintptr_t) fb + (size_t) FB_W * FB_H * 2;
				esp_cache_msync((void *) from, to - from, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
				g_view->present((const uint16_t *) fb, FB_W, FB_H, px, py, pw, ph);
				++g_presents;
				g_dirty = false;
				tPresent = esp_timer_get_time();
				PROF(prof_present_us += tPresent - now);
			} else if (now - tPresent >= 1000000) {
				tPresent = now;
			}
		}
		if (now - tLast >= (g_game ? 30000000 : 5000000)) {   // every line goes out over the serial port and stalls the guest
			const long cyc = cpui386_get_cycle(pc->cpu);
			ESP_LOGI(TAG, "%d s: %.2f M instr/s (counted by the core)", (int) ((now - t0) / 1000000),
				 (double) (cyc - cycLast) / (double) (now - tLast));
			PROF(profReport(pc, now - tLast, cyc - cycLast));
			tLast = now;
			cycLast = cyc;
			logDma("memory");
			unsigned nz = 0;
			for (int i = 0; i < FB_W * FB_H / 2; ++i) nz += ((const uint32_t *) fb)[i] != 0;
			ESP_LOGI(TAG, "picture: %u redraws, %u presented, %u of %d words non-black", g_redraws, g_presents, nz, FB_W * FB_H / 2);
		}
		if (!g_game && now - tDump >= 2000000) {   // not when playing: a graphics picture changes it all the time, 25 lines of serial output each
			tDump = now;
			uint32_t h = 2166136261u;   // dump only when the screen changed
			for (int i = 0; i < 80 * 25; ++i) h = (h ^ (unsigned char) pc->vga_mem[i * 4]) * 16777619u;
			if (h != shownHash) {
				shownHash = h;
				dumpText(pc);
			}
		}
		if (g_game) {
			if (g_view && g_view->active && !g_view->active() && now - t0 >= 3000000) break;   // Back pressed
		} else if (now - t0 >= (int64_t) seconds * 1000000) break;
	}
	dumpText(pc);
	ESP_LOGI(TAG, "done after %d s", seconds);
	g_audOn = false;
	if (g_view && g_view->done) g_view->done();
	vTaskDelete(NULL);
}

bool otr_pc386_start_test(int seconds)
{
	return xTaskCreatePinnedToCore(runTest, "pc386", 16384, (void *) (intptr_t) seconds, 1, NULL, 1) == pdPASS;
}
