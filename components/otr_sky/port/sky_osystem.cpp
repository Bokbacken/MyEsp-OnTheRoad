// Headless OSystem for the Sky engine on the ESP32-P4, plus replacements for common/{system,file,random}.cpp.
// Derived from the host prototype in docs/SKY_FEASIBILITY.md. Files go through stdio (FatFs on the SD card),
// the screen is an 8-bit buffer published to the UI, audio is discarded.
#include "common/scummsys.h"
#include "common/system.h"
#include "common/file.h"
#include "common/random.h"
#include "common/events.h"
#include "common/textconsole.h"
#include "common/mutex.h"
#include "common/path.h"
#include "common/fs.h"
#include "graphics/surface.h"
#include "graphics/paletteman.h"
#include "audio/mixer.h"
#include "audio/timestamp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif
#include "sky_port.h"

OSystem *g_system = nullptr;

// ---- OSystem base members (from common/system.cpp) ----
OSystem::OSystem() {
	_audiocdManager = nullptr; _eventManager = nullptr; _timerManager = nullptr;
	_savefileManager = nullptr; _printingManager = nullptr; _textToSpeechManager = nullptr;
	_fsFactory = nullptr; _dlcStore = nullptr; _backendInitialized = false;
}
OSystem::~OSystem() {}
void OSystem::initBackend() { _backendInitialized = true; }
void OSystem::updateStartSettings(const Common::String &, Common::String &, Common::StringMap &, Common::StringArray &) {}
void OSystem::fatalError() { OtrSkyPort::failTask("engine error"); }
FilesystemFactory *OSystem::getFilesystemFactory() { return nullptr; }
void OSystem::addSysArchivesToSearchSet(Common::SearchSet &, int) {}
Common::SeekableReadStream *OSystem::createConfigReadStream() { return nullptr; }
Common::WriteStream *OSystem::createConfigWriteStream() { return nullptr; }
Common::Path OSystem::getDefaultConfigFileName() { return "scummvm.ini"; }
Common::String OSystem::getSystemLanguage() const { return "en_US"; }
bool OSystem::isConnectionLimited() { return false; }
Common::TimerManager *OSystem::getTimerManager() { return _timerManager; }
Common::SaveFileManager *OSystem::getSavefileManager() { return _savefileManager; }
Common::Rect OSystem::getSafeOverlayArea(int16 *w, int16 *h) const { return Common::Rect(); }

// ---- Common::File over stdio ----
namespace Common {

class StdioStream : public SeekableReadStream {
	enum { BLK = 4096 };
	FILE *_f; int64 _size; int64 _pos; bool _eos;
	byte *_blk; int64 _blkOff; uint32 _blkLen;
public:
	// The SD driver reads sector-aligned data straight into DMA-capable, cache-aligned memory only. Any
	// other destination (PSRAM, odd offsets) makes it allocate a bounce buffer from scarce internal RAM, which
	// failed (sdmmc allocate_dma_buf, ESP_ERR_NO_MEM) and aborted the sky.cpt load. So all file data is read in
	// aligned 4 KB blocks into one DMA buffer and copied out.
	StdioStream(FILE *f) : _f(f), _pos(0), _eos(false), _blk(nullptr), _blkOff(-1), _blkLen(0) {
		setvbuf(f, nullptr, _IONBF, 0);
		fseek(f, 0, SEEK_END); _size = ftell(f); fseek(f, 0, SEEK_SET);
#ifdef ESP_PLATFORM
		_blk = (byte *)heap_caps_aligned_alloc(64, BLK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
#else
		_blk = (byte *)malloc(BLK);
#endif
		if (!_blk) OtrSkyPort::logLine(1, "sky: no DMA read buffer, using direct reads");
	}
	~StdioStream() override { fclose(_f); free(_blk); }
	bool err() const override { return ferror(_f) != 0; }
	void clearErr() override { clearerr(_f); }
	bool eos() const override { return _eos; }
	int64 pos() const override { return _pos; }
	int64 size() const override { return _size; }
	bool seek(int64 o, int w = SEEK_SET) override {
		int64 np = w == SEEK_CUR ? _pos + o : w == SEEK_END ? _size + o : o;
		if (np < 0) return false;
		_eos = false; _pos = np;
		return true;
	}
	uint32 read(void *p, uint32 n) override {
		byte *d = (byte *)p;
		uint32 got = 0;
		while (got < n && _pos < _size) {
			if (!_blk) {
				if (fseek(_f, (long)_pos, SEEK_SET) != 0) break;
				size_t r = fread(d + got, 1, n - got, _f);
				got += (uint32)r; _pos += r;
				break;
			}
			int64 off = _pos & ~(int64)(BLK - 1);
			if (_blkOff != off) {
				_blkOff = -1;
				if (fseek(_f, (long)off, SEEK_SET) != 0) break;
				_blkLen = (uint32)fread(_blk, 1, BLK, _f);
				if (_blkLen == 0) break;
				_blkOff = off;
			}
			int64 inBlk = _pos - off;
			if (inBlk >= (int64)_blkLen) break;
			uint32 c = _blkLen - (uint32)inBlk;
			if (c > n - got) c = n - got;
			memcpy(d + got, _blk + inBlk, c);
			got += c; _pos += c;
		}
		if (got != n) {
			_eos = true;
			char m[96];
			snprintf(m, sizeof(m), "sky: short read %u of %u at %lld (errno %d)", (unsigned)got, (unsigned)n, (long long)_pos, errno);
			OtrSkyPort::logLine(1, m);
		}
		return got;
	}
};
// Relative names resolve against the game data directory on the SD card.
static String resolvePath(const Path &fn) {
	String name = fn.toString('/');
	if (!name.empty() && name[0] == '/')
		return name;
	return String(OtrSkyPort::baseDir()) + "/" + name;
}

File::File() : _handle(nullptr) {}
File::~File() { close(); }
bool File::open(const Path &fn) {
	close();
	String full = resolvePath(fn);
	FILE *f = fopen(full.c_str(), "rb");
	if (!f) return false;
	_handle = new StdioStream(f);
	_name = fn.toString('/');
	return true;
}
bool File::open(const Path &, Archive &) { return false; }
bool File::open(const FSNode &) { return false; }
bool File::open(SeekableReadStream *s, const String &n) { close(); _handle = s; _name = n; return s != nullptr; }
bool File::exists(const Path &fn) {
	FILE *f = fopen(resolvePath(fn).c_str(), "rb");
	if (f) fclose(f);
	return f != nullptr;
}
void File::close() { delete _handle; _handle = nullptr; }
bool File::isOpen() const { return _handle != nullptr; }
bool File::err() const { return !_handle || _handle->err(); }
void File::clearErr() { if (_handle) _handle->clearErr(); }
bool File::eos() const { return !_handle || _handle->eos(); }
int64 File::pos() const { return _handle->pos(); }
int64 File::size() const { return _handle->size(); }
bool File::seek(int64 o, int w) { return _handle->seek(o, w); }
uint32 File::read(void *p, uint32 n) { return _handle ? _handle->read(p, n) : 0; }

DumpFile::DumpFile() : _handle(nullptr) {}
DumpFile::~DumpFile() { close(); }
bool DumpFile::open(const Path &, bool) { return false; }
bool DumpFile::open(const FSNode &) { return false; }
void DumpFile::close() { delete _handle; _handle = nullptr; }
bool DumpFile::isOpen() const { return false; }
bool DumpFile::err() const { return true; }
void DumpFile::clearErr() {}
uint32 DumpFile::write(const void *, uint32) { return 0; }
bool DumpFile::flush() { return true; }
int64 DumpFile::pos() const { return 0; }
bool DumpFile::seek(int64, int) { return false; }
int64 DumpFile::size() const { return 0; }

// ---- RandomSource (from common/random.cpp, no event recorder) ----
RandomSource::RandomSource(const String &) { setSeed(generateNewSeed()); }
uint32 RandomSource::generateNewSeed() { return (uint32)time(nullptr) * 1000u + (uint32)g_system->getMillis(); }
void RandomSource::setSeed(uint32 seed) { if (seed == 0) seed++; _randSeed = seed; }
uint RandomSource::getRandomNumber(uint max) {
	scrambleSeed();
	if (max == UINT_MAX) return (_randSeed * 0xDEADBF03);
	return (_randSeed * 0xDEADBF03) % (max + 1);
}
uint RandomSource::getRandomBit() { scrambleSeed(); return _randSeed & 1; }
uint RandomSource::getRandomNumberRng(uint min, uint max) { return getRandomNumber(max - min) + min; }
int RandomSource::getRandomNumberRngSigned(int min, int max) { return getRandomNumber(max - min) + min; }
inline void RandomSource::scrambleSeed() {
	_randSeed ^= _randSeed >> 13; _randSeed ^= _randSeed << 21; _randSeed ^= _randSeed >> 11;
}

} // namespace Common

// ---- Headless backend ----
namespace {

class StubPalette : public PaletteManager {
public:
	byte pal[768];
	bool dirty;
	StubPalette() : dirty(false) { memset(pal, 0, sizeof(pal)); }
	void setPalette(const byte *c, uint start, uint num) override {
		if (start >= 256) return;
		if (start + num > 256) num = 256 - start;
		memcpy(pal + start * 3, c, num * 3);
		dirty = true;
	}
	void grabPalette(byte *c, uint start, uint num) const override { memcpy(c, pal + start * 3, num * 3); }
};

// The engine runs on a single task, so locking is a no-op.
class NullMutex : public Common::MutexInternal {
public:
	bool lock() override { return true; }
	bool unlock() override { return true; }
};

// Pointer state comes from the UI through sky_shared.cpp; the engine reads buttons and the quit flag here.
class UiEvents : public Common::EventManager {
public:
	bool pollEvent(Common::Event &) override { return false; }
	void pushEvent(const Common::Event &) override {}
	void purgeMouseEvents() override {}
	void purgeKeyboardEvents() override {}
	Common::Point getMousePos() const override { return Common::Point(); }
	int getButtonState() const override { return OtrSkyPort::buttonState(); }
	int getModifierState() const override { return 0; }
	int shouldQuit() const override { return OtrSkyPort::g_quit; }
	int shouldReturnToLauncher() const override { return 0; }
	void resetReturnToLauncher() override {}
	void resetQuit() override {}
	Common::Keymapper *getKeymapper() override { return nullptr; }
	Common::Keymap *getGlobalKeymap() override { return nullptr; }
};

// ---- Null mixer: accepts and discards audio ----
class NullMixer : public Audio::Mixer {
	Common::Mutex *_m = nullptr;
public:
	bool isReady() const override { return false; }
	Common::Mutex &mutex() override { if (!_m) _m = new Common::Mutex(); return *_m; }
	void playStream(SoundType, Audio::SoundHandle *, Audio::AudioStream *s, int, byte, int8, DisposeAfterUse::Flag f, bool, bool) override {
		if (f == DisposeAfterUse::YES) delete s;
	}
	void stopAll() override {}
	void stopID(int) override {}
	void stopHandle(Audio::SoundHandle) override {}
	void pauseAll(bool) override {}
	void pauseID(int, bool) override {}
	void pauseHandle(Audio::SoundHandle, bool) override {}
	bool isSoundIDActive(int) const override { return false; }
	int getSoundID(Audio::SoundHandle) const override { return 0; }
	bool isSoundHandleActive(Audio::SoundHandle) const override { return false; }
	void muteSoundType(SoundType, bool) override {}
	bool isSoundTypeMuted(SoundType) const override { return false; }
	void setChannelVolume(Audio::SoundHandle, byte) override {}
	byte getChannelVolume(Audio::SoundHandle) const override { return 0; }
	void setChannelBalance(Audio::SoundHandle, int8) override {}
	int8 getChannelBalance(Audio::SoundHandle) const override { return 0; }
	void setChannelFaderL(Audio::SoundHandle, uint8) override {}
	uint8 getChannelFaderL(Audio::SoundHandle) const override { return 0; }
	void setChannelFaderR(Audio::SoundHandle, uint8) override {}
	uint8 getChannelFaderR(Audio::SoundHandle) const override { return 0; }
	void setChannelRate(Audio::SoundHandle, uint32) override {}
	uint32 getChannelRate(Audio::SoundHandle) const override { return 0; }
	void resetChannelRate(Audio::SoundHandle) override {}
	uint32 getSoundElapsedTime(Audio::SoundHandle) const override { return 0; }
	Audio::Timestamp getElapsedTime(Audio::SoundHandle) const override { return Audio::Timestamp(0, 1000); }
	void loopChannel(Audio::SoundHandle) override {}
	bool hasActiveChannelOfType(SoundType) const override { return false; }
	void setVolumeForSoundType(SoundType, int) override {}
	int getVolumeForSoundType(SoundType) const override { return 0; }
	uint getOutputRate() const override { return 22050; }
	bool getOutputStereo() const override { return false; }
	uint getOutputBufSize() const override { return 0; }
	uint getOutputBytesPerSample() const override { return 2; }
	bool getClamping() const override { return false; }
};

class EspSystem : public OSystem {
	NullMixer _mixer;
	UiEvents _events;
	bool _dirty;
public:
	StubPalette _pal;
	byte *_screen;
	Graphics::Surface _surf;
	EspSystem() : _dirty(false), _screen(nullptr) { _eventManager = &_events; }
	~EspSystem() override { free(_screen); }
	void initSize(uint w, uint h, const Graphics::PixelFormat *) override {
		free(_screen); _screen = (byte *)calloc(w * h, 1);
		_surf.init(w, h, w, _screen, Graphics::PixelFormat::createFormatCLUT8());
	}
	int16 getHeight() override { return _surf.h; }
	int16 getWidth() override { return _surf.w; }
	PaletteManager *getPaletteManager() override { return &_pal; }
	void copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) override {
		const byte *s = (const byte *)buf;
		for (int j = 0; j < h; j++) memcpy(_screen + (y + j) * _surf.pitch + x, s + j * pitch, w);
		_dirty = true;
	}
	Graphics::Surface *lockScreen() override { return &_surf; }
	void unlockScreen() override { _dirty = true; }
	void fillScreen(uint32 c) override { memset(_screen, c, _surf.pitch * _surf.h); _dirty = true; }
	void fillScreen(const Common::Rect &r, uint32 c) override {
		for (int j = r.top; j < r.bottom; j++) memset(_screen + j * _surf.pitch + r.left, c, r.width());
		_dirty = true;
	}
	void updateScreen() override {
		if (!_dirty && !_pal.dirty) return;
		_dirty = false; _pal.dirty = false;
		OtrSkyPort::publish(_screen, _pal.pal);
	}
	void setShakePos(int, int) override {}
	void showOverlay(bool) override {}
	void hideOverlay() override {}
	bool isOverlayVisible() const override { return false; }
	Graphics::PixelFormat getOverlayFormat() const override { return Graphics::PixelFormat(); }
	void clearOverlay() override {}
	void grabOverlay(Graphics::Surface &) override {}
	void copyRectToOverlay(const void *, int, int, int, int, int) override {}
	int16 getOverlayHeight() const override { return 0; }
	int16 getOverlayWidth() const override { return 0; }
	bool showMouse(bool visible) override { bool was = _cursorVisible; _cursorVisible = visible; OtrSkyPort::setCursorVisible(visible); return was; }
	void setMouseCursor(const void *buf, uint w, uint h, int hotX, int hotY, uint32 key, const Graphics::PixelFormat *fmt, const byte *, frac_t, frac_t) override {
		if (!buf || !w || !h || (fmt && fmt->bytesPerPixel != 1)) OtrSkyPort::publishCursor(nullptr, 0, 0, 0, 0, 0);
		else OtrSkyPort::publishCursor((const uint8_t *)buf, (int)w, (int)h, hotX, hotY, (uint8_t)key);
	}
	void warpMouse(int, int) override {}
	bool _cursorVisible = false;
	uint32 getMillis(bool = false) override { return OtrSkyPort::nowMs(); }
	void delayMillis(uint ms) override { OtrSkyPort::sleepMs(ms); }
	void getTimeAndDate(TimeDate &td, bool = false) const override {
		time_t t = time(nullptr); struct tm m; localtime_r(&t, &m);
		td.tm_sec = m.tm_sec; td.tm_min = m.tm_min; td.tm_hour = m.tm_hour;
		td.tm_mday = m.tm_mday; td.tm_mon = m.tm_mon; td.tm_year = m.tm_year; td.tm_wday = m.tm_wday;
	}
	Common::MutexInternal *createMutex() override { return new NullMutex(); }
	Audio::Mixer *getMixer() override { return &_mixer; }
	void quit() override { OtrSkyPort::g_quit = true; }
	void displayMessageOnOSD(const Common::U32String &) override {}
	void displayActivityIconOnOSD(const Graphics::Surface *) override {}
	void logMessage(LogMessageType::Type type, const char *m) override {
		if (type == LogMessageType::kError) OtrSkyPort::logLine(2, m);
		else if (type == LogMessageType::kWarning) OtrSkyPort::logLine(1, m);
	}
};

} // namespace

OSystem *makeEspSystem() { return new EspSystem(); }
