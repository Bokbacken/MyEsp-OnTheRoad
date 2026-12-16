// Save/restore for the Sky port: the ScummVM revision-6 save layout (Control::prepareSaveData/parseSaveData)
// without the control panel. Data is validated before anything in the engine is changed, and the engine's
// error() macro (which aborts) is never used.
#include "common/scummsys.h"
#include "sky/sky.h"
#include "sky/disk.h"
#include "sky/screen.h"
#include "sky/logic.h"
#include "sky/mouse.h"
#include "sky/text.h"
#include "sky/sound.h"
#include "sky/compact.h"
#include "sky/skydefs.h"
#include "sky/control.h"
#include "sky/music/musicbase.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sky_save.h"
#include "sky_port.h"
#include <errno.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

using namespace Sky;

namespace OtrSkyPort {
namespace {

constexpr uint32_t BLK = 4096;
constexpr uint32_t MAX_SAVE = 0x20000;
constexpr size_t HEADER_BYTES = 32 + (size_t)NUM_SKY_SCRIPTVARS * 4 + 60 * 4;

uint8_t *s_dma = nullptr;

void putD(uint8_t *&p, uint32_t v) { memcpy(p, &v, 4); p += 4; }
void putW(uint8_t *&p, uint16_t v) { memcpy(p, &v, 2); p += 2; }
uint32_t getD(const uint8_t *&p) { uint32_t v; memcpy(&v, p, 4); p += 4; return v; }
uint16_t getW(const uint8_t *&p) { uint16_t v; memcpy(&v, p, 2); p += 2; return v; }

size_t expectedSize(const SaveCtx &c)
{
	// size, rev, version, 2 sounds (u16), music, charset, mouse, palette, scriptvars, file list, compacts
	size_t n = 4 + 4 + 4 + 2 + 2 + 4 + 4 + 4 + 4 + (size_t)NUM_SKY_SCRIPTVARS * 4 + 60 * 4;
	for (uint16 i = 0; i < c.compact->_numSaveIds; i++) {
		uint16 numElems = 0;
		c.compact->fetchCptInfo(c.compact->_saveIds[i], &numElems, nullptr, nullptr);
		n += (size_t)numElems * 2;
	}
	return n;
}

size_t prepare(const SaveCtx &c, uint8_t *dest)
{
	uint8_t *p = dest;
	putD(p, 0);
	putD(p, SAVE_FILE_REVISION);
	putD(p, c.sv->gameVersion);
	putW(p, c.sound->_saveSounds[0]);
	putW(p, c.sound->_saveSounds[1]);
	putD(p, c.music->giveCurrentMusic());
	putD(p, c.text->giveCurrentCharSet());
	putD(p, c.mouse->giveCurrentMouseType());
	putD(p, c.sv->currentPalette);
	for (int i = 0; i < NUM_SKY_SCRIPTVARS; i++)
		putD(p, Logic::_scriptVariables[i]);
	const uint32 *list = c.disk->giveLoadedFilesList();
	for (int i = 0; i < 60; i++)
		putD(p, list[i]);
	for (uint16 i = 0; i < c.compact->_numSaveIds; i++) {
		uint16 numElems = 0;
		const uint16 *raw = (const uint16 *)c.compact->fetchCptInfo(c.compact->_saveIds[i], &numElems, nullptr, nullptr);
		for (uint16 e = 0; e < numElems; e++)
			putW(p, raw[e]);
	}
	const uint32_t size = (uint32_t)(p - dest);
	memcpy(dest, &size, 4);
	return size;
}

bool restorePrepared(SaveCtx &c, const uint8_t *buf, size_t len)
{
	if (len < HEADER_BYTES) return false;
	const uint8_t *p = buf;
	const uint32_t size = getD(p);
	const uint32_t rev = getD(p);
	const uint32_t version = getD(p);
	if (rev != SAVE_FILE_REVISION || size != len || size != expectedSize(c)) return false;
	if (version != c.sv->gameVersion && (!SkyEngine::isCDVersion() || version < 365)) return false;

	c.sv->systemFlags |= SF_GAME_RESTORED;
	c.sound->_saveSounds[0] = getW(p);
	c.sound->_saveSounds[1] = getW(p);
	c.sound->restoreSfx();
	const uint32_t music = getD(p);
	c.savedCharSet = getD(p);
	c.savedMouse = (uint16_t)getD(p);
	const uint32_t palette = getD(p);

	c.logic->parseSaveData((uint32 *)buf + (p - buf) / 4);
	p += (size_t)NUM_SKY_SCRIPTVARS * 4;

	uint32 reload[60];
	for (int i = 0; i < 60; i++)
		reload[i] = getD(p);
	for (uint16 i = 0; i < c.compact->_numSaveIds; i++) {
		uint16 numElems = 0;
		uint16 *raw = (uint16 *)c.compact->fetchCptInfo(c.compact->_saveIds[i], &numElems, nullptr, nullptr);
		for (uint16 e = 0; e < numElems; e++)
			raw[e] = getW(p);
	}
	for (uint32 t = CPT_TEXT_1; t <= CPT_TEXT_11; t++)
		c.compact->fetchCpt(t)->status = 0;

	c.disk->refreshFilesList(reload);
	c.sv->currentMusic = (uint16)music;
	if (!(c.sv->systemFlags & SF_MUS_OFF))
		c.music->startMusic((uint16)music);
	c.sv->currentPalette = palette;
	c.sv->pastIntro = true;
	return true;
}

void afterRestore(SaveCtx &c)
{
	memset(c.screen->giveCurrent(), 0, GAME_SCREEN_WIDTH * GAME_SCREEN_HEIGHT);
	c.screen->showScreen(c.screen->giveCurrent());
	c.screen->forceRefresh();
	c.screen->setPaletteEndian((uint8 *)c.compact->fetchCpt(c.sv->currentPalette));
	c.mouse->spriteMouse(c.savedMouse, 0, 0);
	c.text->fnSetFont(c.savedCharSet);
}

}  // namespace

void saveInit()
{
#ifdef ESP_PLATFORM
	if (!s_dma) s_dma = (uint8_t *)heap_caps_aligned_alloc(64, BLK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
	if (!s_dma) s_dma = (uint8_t *)heap_caps_aligned_alloc(64, BLK, MALLOC_CAP_DMA);
	if (!s_dma) logLine(1, "sky: no save buffer");
#else
	if (!s_dma) s_dma = (uint8_t *)malloc(BLK);
#endif
}

void saveDone()
{
	free(s_dma);
	s_dma = nullptr;
}

bool saveAllowed()
{
	if (SkyEngine::_systemVars->systemFlags & SF_CHOOSING) return false;
	const uint32 scr = Logic::_scriptVariables[SCREEN];
	if (scr >= 101) return false;
	if (scr >= 82 && scr != 85 && scr < 90) return false;
	return true;
}

bool saveToFile(SaveCtx &c, const char *path)
{
	if (!s_dma) { logLine(1, "sky: save: no buffer"); return false; }
	uint8_t *data = (uint8_t *)calloc(1, MAX_SAVE + BLK);
	if (!data) return false;
	if (expectedSize(c) > MAX_SAVE) { free(data); return false; }
	const size_t len = prepare(c, data);

	char tmp[160];
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	FILE *f = fopen(tmp, "wb");
	bool ok = f != nullptr;
	if (!f) {
		char m[200];
		snprintf(m, sizeof(m), "sky: save: cannot create %s (errno %d)", tmp, errno);
		logLine(1, m);
	}
	if (f) {
		setvbuf(f, nullptr, _IONBF, 0);
		for (size_t off = 0; ok && off < len; off += BLK) {
			memset(s_dma, 0, BLK);
			const size_t n = len - off < BLK ? len - off : BLK;
			memcpy(s_dma, data + off, n);
			ok = fwrite(s_dma, 1, BLK, f) == BLK;
		}
		ok = (fclose(f) == 0) && ok;
	}
	free(data);
	if (!ok) {
		char m[200];
		snprintf(m, sizeof(m), "sky: save: write failed (errno %d)", errno);
		logLine(1, m);
		remove(tmp);
		return false;
	}
	remove(path);
	if (rename(tmp, path) != 0) {
		char m[200];
		snprintf(m, sizeof(m), "sky: save: rename failed (errno %d)", errno);
		logLine(1, m);
		remove(tmp);
		return false;
	}
	logLine(0, "sky: saved");
	return true;
}

bool loadFromFile(SaveCtx &c, const char *path)
{
	if (!s_dma) return false;
	FILE *f = fopen(path, "rb");
	if (!f) {
		char m[200];
		snprintf(m, sizeof(m), "sky: load: cannot open %s (errno %d)", path, errno);
		logLine(1, m);
		return false;
	}
	setvbuf(f, nullptr, _IONBF, 0);
	uint8_t *data = nullptr;
	uint32_t size = 0;
	size_t got = 0;
	bool ok = false;
	while (true) {
		const size_t r = fread(s_dma, 1, BLK, f);
		if (r == 0) break;
		if (!data) {
			if (r < 4) break;
			memcpy(&size, s_dma, 4);
			if (size < HEADER_BYTES || size > MAX_SAVE) break;
			data = (uint8_t *)malloc(size + BLK);
			if (!data) break;
		}
		const size_t n = got + r > size ? (got < size ? size - got : 0) : r;
		if (n) memcpy(data + got, s_dma, n);
		got += n;
		if (got >= size) { ok = true; break; }
	}
	fclose(f);
	if (!ok) logLine(1, "sky: load: short or invalid file");
	ok = ok && data && restorePrepared(c, data, size);
	if (!ok) logLine(1, "sky: load: rejected");
	free(data);
	if (ok) afterRestore(c);
	return ok;
}

bool newGame(SaveCtx &c)
{
	uint8 *reset = c.compact->createResetData((uint16)c.sv->gameVersion);
	if (!reset) return false;
	uint32_t size;
	memcpy(&size, reset, 4);
	c.savedCharSet = c.text->giveCurrentCharSet();
	const bool ok = restorePrepared(c, reset, size);
	free(reset);
	if (!ok) return false;
	for (int i = 0; i < TOTAL_HINT_ANSWERS; i++) c.sv->_answerSeen[i] = false;
	for (int i = 0; i < TOTAL_SCREENS; i++) c.sv->_seenScreen[i] = false;
	afterRestore(c);
	return true;
}

}  // namespace OtrSkyPort
