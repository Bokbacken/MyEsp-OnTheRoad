// Software mixer for the Sky engine: raw 8/16-bit PCM effect and speech streams, mixed into the
// board's 22 050 Hz mono output through OtrSky::audioRender() (called from the board mixer task).
#include "common/scummsys.h"
#include "common/mutex.h"
#include "audio/audiostream.h"
#include "audio/decoders/raw.h"
#include "audio/mixer.h"
#include "audio/timestamp.h"
#include "sky_port.h"
#include "otr_sky.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdlib.h>

namespace Audio {

namespace {

constexpr int OUT_RATE = 22050;
constexpr int MAX_CHANNELS = 8;
constexpr int64_t STALE_US = 1500000;

}  // namespace

// Mono PCM from a memory buffer, optionally looping a sub-range.
class SkyRawStream : public SeekableAudioStream {
	const byte *_buf;
	uint32 _frames;
	int _rate;
	byte _flags;
	bool _dispose;
	uint32 _bytesPerFrame;
	uint32 _pos = 0;
	bool _looping = false;
	uint32 _loopStart = 0, _loopEnd = 0;
	uint _loops = 0, _done = 0;

	int16 sample(uint32 frame) const {
		const byte *p = _buf + frame * _bytesPerFrame;
		int32 v;
		const int chans = (_flags & FLAG_STEREO) ? 2 : 1;
		int32 sum = 0;
		for (int c = 0; c < chans; c++) {
			if (_flags & FLAG_16BITS) {
				const byte *q = p + c * 2;
				const uint16 u = (_flags & FLAG_LITTLE_ENDIAN) ? (q[0] | (q[1] << 8)) : ((q[0] << 8) | q[1]);
				sum += (_flags & FLAG_UNSIGNED) ? int32(u) - 32768 : int16(u);
			} else {
				sum += (_flags & FLAG_UNSIGNED) ? (int32(p[c]) - 128) * 256 : int32(int8(p[c])) * 256;
			}
		}
		v = sum / chans;
		return int16(v);
	}

public:
	SkyRawStream(const byte *buf, uint32 size, int rate, byte flags, bool dispose)
		: _buf(buf), _rate(rate), _flags(flags), _dispose(dispose) {
		const uint32 w = (flags & FLAG_16BITS) ? 2 : 1;
		_bytesPerFrame = w * ((flags & FLAG_STEREO) ? 2 : 1);
		_frames = size / _bytesPerFrame;
	}
	~SkyRawStream() override { if (_dispose) free(const_cast<byte *>(_buf)); }

	void setLoop(uint32 start, uint32 end, uint loops) {
		if (end > _frames) end = _frames;
		if (start >= end) start = 0;
		_looping = end > 0;
		_loopStart = start;
		_loopEnd = end;
		_loops = loops;
		_done = 0;
	}

	int readBuffer(int16 *out, const int n) override {
		int got = 0;
		while (got < n) {
			const uint32 limit = _looping ? _loopEnd : _frames;
			if (_pos >= limit) {
				if (!_looping) break;
				_done++;
				if (_loops && _done >= _loops) { _looping = false; if (_pos >= _frames) break; continue; }
				_pos = _loopStart;
				continue;
			}
			out[got++] = sample(_pos++);
		}
		return got;
	}
	bool isStereo() const override { return false; }
	int getRate() const override { return _rate; }
	bool endOfData() const override { return !_looping && _pos >= _frames; }
	bool rewind() override { _pos = 0; _done = 0; return true; }
	bool seek(const Timestamp &where) override {
		const uint32 f = uint32(where.convertToFramerate(_rate).totalNumberOfFrames());
		_pos = f < _frames ? f : _frames;
		return true;
	}
	Timestamp getLength() const override { return Timestamp(0, _frames, _rate); }
};

SeekableAudioStream *makeRawStream(const byte *buffer, uint32 size, int rate, byte flags, DisposeAfterUse::Flag dispose) {
	if (!buffer || rate <= 0) return nullptr;
	return new SkyRawStream(buffer, size, rate, flags, dispose == DisposeAfterUse::YES);
}

AudioStream *makeLoopingAudioStream(SeekableAudioStream *stream, Timestamp start, Timestamp end, uint loops) {
	SkyRawStream *s = dynamic_cast<SkyRawStream *>(stream);
	if (!s) return stream;
	const int rate = s->getRate();
	s->setLoop(uint32(start.convertToFramerate(rate).totalNumberOfFrames()),
	           uint32(end.convertToFramerate(rate).totalNumberOfFrames()), loops);
	return s;
}

AudioStream *makeLoopingAudioStream(RewindableAudioStream *stream, uint loops) {
	SkyRawStream *s = dynamic_cast<SkyRawStream *>(stream);
	if (!s) return stream;
	s->setLoop(0, 0xFFFFFFFFu, loops);
	return s;
}

class MixerImpl : public Mixer {
	struct Chan {
		AudioStream *s = nullptr;
		bool dispose = false;
		bool paused = false;
		int id = -1;
		bool speech = false;
		uint8 vol = 255;
		uint32 gen = 0;
		int16 prev = 0, cur = 0;
		uint32 frac = 0, step = 0;
		int16 buf[64];
		int len = 0, idx = 0;
	};
	Chan _ch[MAX_CHANNELS];
	uint32 _gen = 1;
	SemaphoreHandle_t _lock;
	Common::Mutex *_m = nullptr;
	volatile int64_t _lastRender;

	struct Guard {
		SemaphoreHandle_t l;
		explicit Guard(SemaphoreHandle_t s) : l(s) { xSemaphoreTake(l, portMAX_DELAY); }
		~Guard() { xSemaphoreGive(l); }
	};

	bool stale() const { return esp_timer_get_time() - _lastRender > STALE_US; }
	void kill(Chan &c) {
		if (c.s && c.dispose) delete c.s;
		c = Chan();
	}
	static uint32 val(int i, uint32 gen) { return (gen << 8) | uint32(i); }
	Chan *find(SoundHandle h) {
		const uint32 v = h._val;
		if (v == 0xffffffffu) return nullptr;
		const int i = int(v & 0xFF);
		return (i < MAX_CHANNELS && _ch[i].s && _ch[i].gen == (v >> 8)) ? &_ch[i] : nullptr;
	}
	const Chan *find(SoundHandle h) const { return const_cast<MixerImpl *>(this)->find(h); }
	bool alive(const Chan &c) const { return c.s && !stale(); }

	bool pull(Chan &c) {
		if (c.idx < c.len) return true;
		c.idx = 0;
		c.len = c.s->readBuffer(c.buf, 64);
		return c.len > 0;
	}

public:
	MixerImpl() {
		_lock = xSemaphoreCreateMutex();
		_lastRender = esp_timer_get_time();
	}
	~MixerImpl() override {
		for (auto &c : _ch) kill(c);
		vSemaphoreDelete(_lock);
		delete _m;
	}

	void render(int32_t *acc, int n, int gainQ8) {
		if (xSemaphoreTake(_lock, pdMS_TO_TICKS(3)) != pdTRUE) return;
		_lastRender = esp_timer_get_time();
		for (auto &c : _ch) {
			if (!c.s || c.paused) continue;
			const int typeVol = c.speech ? OtrSkyPort::speechVolume() : OtrSkyPort::sfxVolume();
			const int g = (gainQ8 * c.vol * 3 / (255 * 4)) * typeVol / 100;
			bool ended = false;
			for (int i = 0; i < n; i++) {
				while (c.frac >= 65536) {
					if (!pull(c)) { ended = true; break; }
					c.prev = c.cur;
					c.cur = c.buf[c.idx++];
					c.frac -= 65536;
				}
				if (ended) break;
				const int32_t v = c.prev + int32_t((int64_t(c.cur) - c.prev) * int32_t(c.frac) >> 16);
				acc[i] += (v * g) >> 8;
				c.frac += c.step;
			}
			if (ended) kill(c);
		}
		xSemaphoreGive(_lock);
	}

	bool isReady() const override { return true; }
	Common::Mutex &mutex() override { if (!_m) _m = new Common::Mutex(); return *_m; }

	void playStream(SoundType type, SoundHandle *handle, AudioStream *stream, int id, byte volume, int8,
	                DisposeAfterUse::Flag dispose, bool, bool) override {
		Guard g(_lock);
		if (!stream) return;
		const bool own = dispose == DisposeAfterUse::YES;
		if (stale()) { if (own) delete stream; return; }
		int slot = -1;
		for (int i = 0; i < MAX_CHANNELS; i++)
			if (!_ch[i].s) { slot = i; break; }
		if (slot < 0) { if (own) delete stream; return; }
		Chan &c = _ch[slot];
		c = Chan();
		c.s = stream;
		c.dispose = own;
		c.id = id;
		c.speech = type == kSpeechSoundType;
		c.vol = volume;
		c.gen = _gen++ & 0xFFFFFF;
		const int rate = stream->getRate();
		c.step = uint32((uint64_t(rate > 0 ? rate : OUT_RATE) << 16) / OUT_RATE);
		c.frac = 65536;
		if (handle) handle->_val = val(slot, c.gen);
	}
	void stopAll() override { Guard g(_lock); for (auto &c : _ch) kill(c); }
	void stopID(int id) override { Guard g(_lock); for (auto &c : _ch) if (c.s && c.id == id) kill(c); }
	void stopHandle(SoundHandle h) override { Guard g(_lock); if (Chan *c = find(h)) kill(*c); }
	void pauseAll(bool p) override { Guard g(_lock); for (auto &c : _ch) c.paused = p; }
	void pauseID(int id, bool p) override { Guard g(_lock); for (auto &c : _ch) if (c.s && c.id == id) c.paused = p; }
	void pauseHandle(SoundHandle h, bool p) override { Guard g(_lock); if (Chan *c = find(h)) c->paused = p; }
	bool isSoundIDActive(int id) const override {
		Guard g(_lock);
		for (auto &c : _ch) if (alive(c) && c.id == id) return true;
		return false;
	}
	int getSoundID(SoundHandle h) const override { Guard g(_lock); const Chan *c = find(h); return c ? c->id : 0; }
	bool isSoundHandleActive(SoundHandle h) const override { Guard g(_lock); const Chan *c = find(h); return c && alive(*c); }
	void muteSoundType(SoundType, bool) override {}
	bool isSoundTypeMuted(SoundType) const override { return false; }
	void setChannelVolume(SoundHandle h, byte v) override { Guard g(_lock); if (Chan *c = find(h)) c->vol = v; }
	byte getChannelVolume(SoundHandle h) const override { Guard g(_lock); const Chan *c = find(h); return c ? c->vol : 0; }
	void setChannelBalance(SoundHandle, int8) override {}
	int8 getChannelBalance(SoundHandle) const override { return 0; }
	void setChannelFaderL(SoundHandle, uint8) override {}
	uint8 getChannelFaderL(SoundHandle) const override { return 0; }
	void setChannelFaderR(SoundHandle, uint8) override {}
	uint8 getChannelFaderR(SoundHandle) const override { return 0; }
	void setChannelRate(SoundHandle, uint32) override {}
	uint32 getChannelRate(SoundHandle) const override { return 0; }
	void resetChannelRate(SoundHandle) override {}
	uint32 getSoundElapsedTime(SoundHandle) const override { return 0; }
	Timestamp getElapsedTime(SoundHandle) const override { return Timestamp(0, 1000); }
	void loopChannel(SoundHandle) override {}
	bool hasActiveChannelOfType(SoundType) const override {
		Guard g(_lock);
		for (auto &c : _ch) if (alive(c)) return true;
		return false;
	}
	void setVolumeForSoundType(SoundType, int) override {}
	int getVolumeForSoundType(SoundType) const override { return 255; }
	uint getOutputRate() const override { return OUT_RATE; }
	bool getOutputStereo() const override { return false; }
	uint getOutputBufSize() const override { return 0; }
	uint getOutputBytesPerSample() const override { return 2; }
	bool getClamping() const override { return false; }
};

}  // namespace Audio

namespace {
SemaphoreHandle_t s_glock = nullptr;
Audio::MixerImpl *s_mixer = nullptr;
}

namespace OtrSkyPort {
Audio::Mixer *createMixer() {
	if (!s_glock) s_glock = xSemaphoreCreateMutex();
	Audio::MixerImpl *m = new Audio::MixerImpl();
	xSemaphoreTake(s_glock, portMAX_DELAY);
	s_mixer = m;
	xSemaphoreGive(s_glock);
	return m;
}
void destroyMixer(Audio::Mixer *m) {
	xSemaphoreTake(s_glock, portMAX_DELAY);
	if (s_mixer == m) s_mixer = nullptr;
	xSemaphoreGive(s_glock);
	delete static_cast<Audio::MixerImpl *>(m);
}
}  // namespace OtrSkyPort

namespace OtrSky {
void audioRender(int32_t *acc, int n, int gainQ8) {
	if (s_glock && xSemaphoreTake(s_glock, 0) == pdTRUE) {
		if (s_mixer) s_mixer->render(acc, n, gainQ8);
		xSemaphoreGive(s_glock);
	}
	OtrSkyPort::musicRender(acc, n, gainQ8);
}
}  // namespace OtrSky
