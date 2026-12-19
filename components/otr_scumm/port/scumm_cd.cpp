// CD audio for the SCUMM port: the ripped CD track ("TrackN.ogg" in the game directory) is decoded with
// stb_vorbis by one long-lived task into a ring buffer. A single stream stays in the Sky mixer for the whole
// game; play() only posts a request (track, range, loops) so that rapid short plays (Loom's distaff notes)
// cost a seek instead of a full reopen.
#include "common/scummsys.h"
#include "audio/audiostream.h"
#include "audio/mixer.h"
#include "backends/audiocd/audiocd.h"
#include "sky_port.h"

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_CRC
#include "dr_flac.h"

#define DR_MP3_NO_STDIO
#include "dr_mp3.h"  // implementation lives in scumm_mp3.cpp

namespace {

constexpr uint32_t RING = 32768;               // mono samples
constexpr uint32_t ALLOC_BYTES = 1536 * 1024;  // stb_vorbis working memory (PSRAM)
constexpr int FRAMES_PER_SEC = 75;

class OggStream : public Audio::AudioStream {
	SemaphoreHandle_t _lock = nullptr;
	int16 *_ring = nullptr;
	void *_mem = nullptr;
	char *_iobuf = nullptr;  // stdio buffer in PSRAM: keeps the SD/FATFS reads out of scarce internal RAM
	volatile bool _quit = false;
	stb_vorbis *_v = nullptr;
	drflac *_fl = nullptr;     // FLAC rip (TrackN.fla / TrackN.flac) instead of Ogg
	FILE *_flFile = nullptr;
	drmp3 *_mp = nullptr;      // MP3 rip (TrackN.mp3, e.g. the FM Towns Zak tracks); needs a big stack, see init()
	FILE *_mpFile = nullptr;
	int _openTrack = -1;
	int _rate = 44100;
	int _ch = 2;
	uint32_t _r = 0, _w = 0;
	bool _active = false;  // decoder still producing
	// request, written by request() under _lock
	uint32_t _gen = 0;
	int _reqTrack = 0, _reqLoops = 1, _reqStart = 0, _reqDuration = 0;
	bool _reqPlay = false;

	static void taskEntry(void *p) {
		OggStream *s = static_cast<OggStream *>(p);
		s->run();
		s->release();
		delete s;
		vTaskDelete(nullptr);
	}

	void release() {
		closeDecoder();
		if (_iobuf) { heap_caps_free(_iobuf); _iobuf = nullptr; }
		if (_mem) { heap_caps_free(_mem); _mem = nullptr; }
		if (_ring) { heap_caps_free(_ring); _ring = nullptr; }
		if (_lock) { vSemaphoreDelete(_lock); _lock = nullptr; }
	}

	void closeDecoder() {
		if (_v) { stb_vorbis_close(_v); _v = nullptr; }
		if (_fl) { drflac_close(_fl); _fl = nullptr; }
		if (_flFile) { fclose(_flFile); _flFile = nullptr; }
		if (_mp) { drmp3_uninit(_mp); heap_caps_free(_mp); _mp = nullptr; }
		if (_mpFile) { fclose(_mpFile); _mpFile = nullptr; }
	}

	static size_t mp3Read(void *u, void *buf, size_t n) { return fread(buf, 1, n, static_cast<FILE *>(u)); }
	static drmp3_bool32 mp3Seek(void *u, int off, drmp3_seek_origin o) {
		return fseek(static_cast<FILE *>(u), off, o == DRMP3_SEEK_SET ? SEEK_SET : o == DRMP3_SEEK_CUR ? SEEK_CUR : SEEK_END) == 0;
	}
	static drmp3_bool32 mp3Tell(void *u, drmp3_int64 *pos) {
		const long t = ftell(static_cast<FILE *>(u));
		if (t < 0) return 0;
		*pos = t;
		return 1;
	}

	bool _mp3Task = false;

	static bool hasFile(int track, const char *ext) {
		char path[200];
		snprintf(path, sizeof(path), "%.150s/Track%d.%s", OtrSkyPort::baseDir(), track, ext);
		FILE *f = fopen(path, "rb");
		if (f) fclose(f);
		return f != nullptr;
	}

	static bool onlyMp3(int track) {
		return !hasFile(track, "ogg") && !hasFile(track, "fla") && !hasFile(track, "flac") && hasFile(track, "mp3");
	}

	bool openMp3(int track) {
		char path[200];
		snprintf(path, sizeof(path), "%.150s/Track%d.mp3", OtrSkyPort::baseDir(), track);
		FILE *f = fopen(path, "rb");
		if (!f) return false;
		if (!_iobuf) _iobuf = static_cast<char *>(heap_caps_malloc(16384, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
		if (_iobuf) setvbuf(f, _iobuf, _IOFBF, 16384);
		_mp = static_cast<drmp3 *>(heap_caps_calloc(1, sizeof(drmp3), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
		if (!_mp || !drmp3_init(_mp, mp3Read, mp3Seek, mp3Tell, nullptr, f, nullptr)) {
			heap_caps_free(_mp);
			_mp = nullptr;
			fclose(f);
			return false;
		}
		_mpFile = f;
		_rate = int(_mp->sampleRate);
		_ch = _mp->channels > 0 && _mp->channels <= 2 ? int(_mp->channels) : 2;
		_openTrack = track;
		return true;
	}

	static size_t flacRead(void *u, void *buf, size_t n) { return fread(buf, 1, n, static_cast<FILE *>(u)); }
	static drflac_bool32 flacSeek(void *u, int off, drflac_seek_origin o) {
		return fseek(static_cast<FILE *>(u), off, o == DRFLAC_SEEK_SET ? SEEK_SET : o == DRFLAC_SEEK_CUR ? SEEK_CUR : SEEK_END) == 0;
	}

	static drflac_bool32 flacTell(void *u, drflac_int64 *pos) {
		const long t = ftell(static_cast<FILE *>(u));
		if (t < 0) return 0;
		*pos = t;
		return 1;
	}

	bool openFlac(int track) {
		char path[200];
		FILE *f = nullptr;
		static const char *const exts[] = {"fla", "flac"};
		for (const char *e : exts) {
			snprintf(path, sizeof(path), "%.150s/Track%d.%s", OtrSkyPort::baseDir(), track, e);
			if ((f = fopen(path, "rb"))) break;
		}
		if (!f) return false;
		if (!_iobuf) _iobuf = static_cast<char *>(heap_caps_malloc(16384, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
		if (_iobuf) setvbuf(f, _iobuf, _IOFBF, 16384);
		_fl = drflac_open(flacRead, flacSeek, flacTell, f, nullptr);
		if (!_fl) { fclose(f); return false; }
		_flFile = f;
		_rate = int(_fl->sampleRate);
		_ch = _fl->channels > 0 && _fl->channels <= 2 ? int(_fl->channels) : 2;
		_openTrack = track;
		return true;
	}

	bool seekTo(int64 frame) {
		if (_fl) return drflac_seek_to_pcm_frame(_fl, (drflac_uint64)frame) != 0;
		if (_mp) return drmp3_seek_to_pcm_frame(_mp, (drmp3_uint64)frame) != 0;
		if (!stb_vorbis_seek(_v, (unsigned)frame)) stb_vorbis_seek_start(_v);
		return true;
	}

	int readSamples(int16 *dst, int frames) {
		if (_fl) return int(drflac_read_pcm_frames_s16(_fl, (drflac_uint64)frames, dst));
		if (_mp) return int(drmp3_read_pcm_frames_s16(_mp, (drmp3_uint64)frames, dst));
		return stb_vorbis_get_samples_short_interleaved(_v, _ch, dst, frames * _ch);
	}

	bool openTrack(int track) {
		closeDecoder();
		_openTrack = -1;
		char path[200];
		snprintf(path, sizeof(path), "%.150s/Track%d.ogg", OtrSkyPort::baseDir(), track);
		FILE *f = fopen(path, "rb");
		if (!f) return openFlac(track) || openMp3(track);
		if (!_iobuf) _iobuf = static_cast<char *>(heap_caps_malloc(16384, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
		if (_iobuf) setvbuf(f, _iobuf, _IOFBF, 16384);
		stb_vorbis_alloc a;
		a.alloc_buffer = static_cast<char *>(_mem);
		a.alloc_buffer_length_in_bytes = int(ALLOC_BYTES);
		int err = 0;
		_v = stb_vorbis_open_file(f, 1, &err, &a);
		if (!_v) { fclose(f); return false; }
		const stb_vorbis_info info = stb_vorbis_get_info(_v);
		_rate = int(info.sample_rate);
		_ch = info.channels > 0 && info.channels <= 2 ? info.channels : 2;
		_openTrack = track;
		return true;
	}

	void run() {
		uint32_t seen = 0;
		int64 pos = 0, start = 0, end = 0;
		int loops = 1;
		bool needSeek = false;
		int16 tmp[256 * 2], mono[256];
		for (; !_quit;) {
			bool play = false;
			int track = 0, rs = 0, rd = 0, rl = 1;
			xSemaphoreTake(_lock, portMAX_DELAY);
			if (_gen != seen) {
				seen = _gen;
				_r = _w = 0;
				play = _reqPlay;
				track = _reqTrack; rs = _reqStart; rd = _reqDuration; rl = _reqLoops;
			}
			const bool room = RING - 1 - (_w - _r) >= 256;
			xSemaphoreGive(_lock);

			if (play) {
				if (track != _openTrack && !openTrack(track)) {
					OtrSkyPort::logLine(1, "scumm: CD track unavailable (cannot open TrackN.ogg/fla/flac/mp3)");
					xSemaphoreTake(_lock, portMAX_DELAY);
					if (_gen == seen) _active = false;
					xSemaphoreGive(_lock);
					continue;
				}
				start = int64(rs) * _rate / FRAMES_PER_SEC;
				end = rd > 0 ? start + int64(rd) * _rate / FRAMES_PER_SEC : 0;
				loops = rl < 0 ? -1 : (rl == 0 ? 1 : rl);
				needSeek = true;
			}
			if (!_active || !(_v || _fl || _mp) || !room) { vTaskDelay(2); continue; }

			if (needSeek) {
				seekTo(start);
				pos = start;
				needSeek = false;
			}
			int want = 256;
			if (end > 0 && pos + want > end) want = int(end - pos);
			const int n = want > 0 ? readSamples(tmp, want) : 0;
			for (int i = 0; i < n; i++) {
				int32 sum = 0;
				for (int c = 0; c < _ch; c++) sum += tmp[i * _ch + c];
				mono[i] = int16(sum / _ch);
			}
			xSemaphoreTake(_lock, portMAX_DELAY);
			if (_gen == seen) {
				for (int i = 0; i < n; i++) _ring[(_w + i) % RING] = mono[i];
				_w += n;
				pos += n;
				if (n == 0 || (end > 0 && pos >= end)) {
					if (loops > 0 && --loops == 0) _active = false;
					else needSeek = true;
				}
			}
			xSemaphoreGive(_lock);
		}
	}

public:
	// Opens the first track here so that getRate() is right when the mixer reads it.
	bool init(int track) {
		_lock = xSemaphoreCreateMutex();
		_ring = static_cast<int16 *>(heap_caps_malloc(RING * sizeof(int16), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
		_mem = heap_caps_malloc(ALLOC_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
		if (!_lock || !_ring || !_mem) return false;
		// MP3 probing decodes a frame, which needs more stack than the engine task has: the decoder task opens it instead.
		if (onlyMp3(track)) _mp3Task = true;
		else if (!openTrack(track)) return false;
		// dr_mp3 needs about 32 KB of stack, which internal RAM cannot spare: only MP3 games get a PSRAM stack.
		if (_mp3Task) return xTaskCreatePinnedToCoreWithCaps(taskEntry, "oggdec", 49152, this, 2, nullptr, 0, MALLOC_CAP_SPIRAM) == pdPASS;
		return xTaskCreatePinnedToCore(taskEntry, "oggdec", 16384, this, 2, nullptr, 0) == pdPASS;
	}

	void quit() { _quit = true; }

	void request(bool play, int track, int loops, int start, int duration) {
		xSemaphoreTake(_lock, portMAX_DELAY);
		_gen++;
		_reqPlay = play;
		_reqTrack = track; _reqLoops = loops; _reqStart = start; _reqDuration = duration;
		_r = _w = 0;
		_active = play;
		xSemaphoreGive(_lock);
	}

	bool playing() const {
		xSemaphoreTake(_lock, portMAX_DELAY);
		const bool p = _active || _w != _r;
		xSemaphoreGive(_lock);
		return p;
	}

	int readBuffer(int16 *out, const int n) override {
		int got = 0;
		if (xSemaphoreTake(_lock, 0) == pdTRUE) {
			const uint32_t avail = _w - _r;
			got = int(avail < uint32_t(n) ? avail : uint32_t(n));
			for (int i = 0; i < got; i++) out[i] = _ring[(_r + i) % RING];
			_r += got;
			xSemaphoreGive(_lock);
		}
		if (got < n) memset(out + got, 0, size_t(n - got) * sizeof(int16));
		return n;
	}
	bool isStereo() const override { return false; }
	int getRate() const override { return _rate; }
	bool endOfData() const override { return false; }
};

class OggCd : public AudioCDManager {
	OggStream *_s = nullptr;
	Audio::SoundHandle _h;
	Status _st;
	bool _failed = false;

	bool ensure(Audio::Mixer::SoundType type, int track) {
		if (_failed || !g_system) return false;
		if (!_s) {
			OggStream *s = new OggStream;
			if (!s->init(track)) { OtrSkyPort::logLine(1, "scumm: CD track unavailable"); delete s; return false; }
			_s = s;
		}
		if (!g_system->getMixer()->isSoundHandleActive(_h))
			g_system->getMixer()->playStream(type, &_h, _s, -1, 255, 0, DisposeAfterUse::NO);
		return true;
	}

public:
	OggCd() { memset(&_st, 0, sizeof(_st)); _st.volume = 255; }
	bool open() override { return true; }
	void close() override { stop(); }
	// Ends the decoder task, which frees the stream's buffers and itself. The mixer must not render it afterwards.
	void shutdown() {
		if (!_s) return;
		if (g_system) g_system->getMixer()->stopHandle(_h);
		_s->quit();
		_s = nullptr;
	}
	bool play(int track, int numLoops, int startFrame, int duration, bool onlyEmulate = false,
	          Audio::Mixer::SoundType type = Audio::Mixer::kMusicSoundType) override {
		OtrSkyPort::logLine(0, "scumm: CD play request");
		_st.track = track;
		_st.numLoops = numLoops;
		_st.start = startFrame;
		_st.duration = duration;
		if (onlyEmulate) return true;
		if (!ensure(type, track)) return false;
		_s->request(true, track, numLoops, startFrame, duration);
		return true;
	}
	bool playAbsolute(int, int, int, bool = false, Audio::Mixer::SoundType = Audio::Mixer::kMusicSoundType, const char * = "disc.cue") override { return false; }
	bool isPlaying() const override { return _s && _s->playing(); }
	void setVolume(byte v) override { _st.volume = v; }
	void setBalance(int8 b) override { _st.balance = b; }
	void stop() override { if (_s) _s->request(false, 0, 0, 0, 0); }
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
static OggCd *s_cd = nullptr;
AudioCDManager *newOggCd() { delete s_cd; s_cd = new OggCd; return s_cd; }
void shutdownOggCd() { if (s_cd) s_cd->shutdown(); }
}  // namespace OtrScumm
