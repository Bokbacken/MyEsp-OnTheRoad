// CD audio for the SCUMM port: the ripped CD track ("TrackN.ogg" in the game directory) is decoded with
// stb_vorbis by a small task into a ring buffer and played through the Sky mixer as a music stream.
#include "common/scummsys.h"
#include "audio/audiostream.h"
#include "audio/mixer.h"
#include "backends/audiocd/audiocd.h"
#include "sky_port.h"

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

namespace {

constexpr uint32_t RING = 32768;            // mono samples
constexpr uint32_t ALLOC_BYTES = 1536 * 1024;  // stb_vorbis working memory (PSRAM)
constexpr int FRAMES_PER_SEC = 75;

class OggStream : public Audio::AudioStream {
	stb_vorbis *_v = nullptr;
	void *_mem = nullptr;
	int16 *_ring = nullptr;
	int _rate = 44100;
	int _ch = 2;
	int64 _start = 0;
	int64 _end = 0;  // 0 = to the end of the file
	int _loops = 1;  // <0 infinite
	volatile uint32_t _r = 0, _w = 0;
	volatile bool _stop = false, _eof = false, _done = true;

	static void taskEntry(void *p) {
		OggStream *s = static_cast<OggStream *>(p);
		s->decode();
		s->_done = true;
		vTaskDelete(nullptr);
	}

	void push(const int16 *src, int n) {
		uint32_t w = _w;
		for (int i = 0; i < n; i++) _ring[(w + i) % RING] = src[i];
		__sync_synchronize();
		_w = w + n;
	}

	void decode() {
		int16 tmp[512 * 2];
		int64 pos = _start;
		bool seeked = false;
		while (!_stop) {
			if (!seeked) {
				if (_start > 0 && !stb_vorbis_seek(_v, (unsigned)_start)) break;
				pos = _start;
				seeked = true;
			}
			if (RING - 1 - (_w - _r) < 512) {
				vTaskDelay(2);
				continue;
			}
			int want = 512;
			if (_end > 0 && pos + want > _end) want = int(_end - pos);
			int n = want > 0 ? stb_vorbis_get_samples_short_interleaved(_v, _ch, tmp, want * _ch) : 0;
			if (n > 0) {
				int16 mono[512];
				for (int i = 0; i < n; i++) {
					int32 sum = 0;
					for (int c = 0; c < _ch; c++) sum += tmp[i * _ch + c];
					mono[i] = int16(sum / _ch);
				}
				push(mono, n);
				pos += n;
			}
			if (n == 0 || (_end > 0 && pos >= _end)) {
				if (_loops > 0 && --_loops == 0) break;
				seeked = false;
			}
		}
		_eof = true;
	}

public:
	~OggStream() override {
		_stop = true;
		while (!_done) vTaskDelay(1);
		if (_v) stb_vorbis_close(_v);
		if (_mem) heap_caps_free(_mem);
		if (_ring) heap_caps_free(_ring);
	}

	// numLoops: <0 infinite, 0/1 once. start/duration are CD frames (75 per second).
	static OggStream *create(const char *path, int numLoops, int startFrame, int duration) {
		OggStream *s = new OggStream;
		s->_ring = static_cast<int16 *>(heap_caps_malloc(RING * sizeof(int16), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
		s->_mem = heap_caps_malloc(ALLOC_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
		if (!s->_ring || !s->_mem) { delete s; return nullptr; }
		FILE *f = fopen(path, "rb");
		if (!f) { delete s; return nullptr; }
		stb_vorbis_alloc a;
		a.alloc_buffer = static_cast<char *>(s->_mem);
		a.alloc_buffer_length_in_bytes = int(ALLOC_BYTES);
		int err = 0;
		s->_v = stb_vorbis_open_file(f, 1, &err, &a);
		if (!s->_v) { fclose(f); OtrSkyPort::logLine(1, "scumm: ogg open failed"); delete s; return nullptr; }
		const stb_vorbis_info info = stb_vorbis_get_info(s->_v);
		s->_rate = int(info.sample_rate);
		s->_ch = info.channels > 0 && info.channels <= 2 ? info.channels : 2;
		s->_start = int64(startFrame) * s->_rate / FRAMES_PER_SEC;
		s->_end = duration > 0 ? s->_start + int64(duration) * s->_rate / FRAMES_PER_SEC : 0;
		s->_loops = numLoops < 0 ? -1 : (numLoops == 0 ? 1 : numLoops);
		s->_done = false;
		if (xTaskCreatePinnedToCore(taskEntry, "oggdec", 12288, s, 2, nullptr, 0) != pdPASS) {
			s->_done = true;
			delete s;
			return nullptr;
		}
		return s;
	}

	int readBuffer(int16 *out, const int n) override {
		const uint32_t avail = _w - _r;
		if (avail == 0) {
			if (_eof) return 0;
			memset(out, 0, size_t(n) * sizeof(int16));
			return n;
		}
		const int got = int(avail < uint32_t(n) ? avail : uint32_t(n));
		const uint32_t r = _r;
		for (int i = 0; i < got; i++) out[i] = _ring[(r + i) % RING];
		__sync_synchronize();
		_r = r + got;
		return got;
	}
	bool isStereo() const override { return false; }
	int getRate() const override { return _rate; }
	bool endOfData() const override { return _eof && _w == _r; }
};

class OggCd : public AudioCDManager {
	Audio::SoundHandle _h;
	Status _st;

public:
	OggCd() { memset(&_st, 0, sizeof(_st)); _st.volume = 255; }
	bool open() override { return true; }
	void close() override { stop(); }
	bool play(int track, int numLoops, int startFrame, int duration, bool onlyEmulate = false,
	          Audio::Mixer::SoundType type = Audio::Mixer::kMusicSoundType) override {
		stop();
		_st.track = track;
		_st.numLoops = numLoops;
		_st.start = startFrame;
		_st.duration = duration;
		if (onlyEmulate || !g_system) return true;
		char path[200];
		snprintf(path, sizeof(path), "%.150s/Track%d.ogg", OtrSkyPort::baseDir(), track);
		OggStream *s = OggStream::create(path, numLoops, startFrame, duration);
		if (!s) {
			OtrSkyPort::logLine(1, "scumm: CD track unavailable");
			return false;
		}
		g_system->getMixer()->playStream(type, &_h, s, -1, 255, 0, DisposeAfterUse::YES);
		return true;
	}
	bool playAbsolute(int, int, int, bool = false, Audio::Mixer::SoundType = Audio::Mixer::kMusicSoundType, const char * = "disc.cue") override { return false; }
	bool isPlaying() const override { return g_system && g_system->getMixer()->isSoundHandleActive(_h); }
	void setVolume(byte v) override { _st.volume = v; }
	void setBalance(int8 b) override { _st.balance = b; }
	void stop() override {
		if (g_system) g_system->getMixer()->stopHandle(_h);
	}
	void update() override {}
	Status getStatus() const override {
		Status s = _st;
		s.playing = isPlaying();
		return s;
	}
	bool existExtractedCDAudioFiles(uint) override { return true; }
	bool isDataAndCDAudioReadFromSameCD() override { return false; }
};

}  // namespace

namespace OtrScumm {
AudioCDManager *newOggCd() { return new OggCd; }
}  // namespace OtrScumm
