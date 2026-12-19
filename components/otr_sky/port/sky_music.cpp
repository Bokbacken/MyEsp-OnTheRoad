// Music for the Sky port: ScummVM's MusicBase and the General MIDI channel player (sky/music/musicbase.cpp,
// gmchannel.cpp, gmmusic.cpp) rewritten against OtrSky::MidiOut. The 50 Hz poll runs inside the board's
// audio callback (sample-exact), so the synth is only touched under the music lock.
#include "common/scummsys.h"
#include "common/endian.h"
#include "sky/sky.h"
#include "sky/disk.h"
#include "sky/music/musicbase.h"
#include "sky_port.h"
#include "otr_sky.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdlib.h>

namespace Sky {

namespace {

SemaphoreHandle_t s_mx = nullptr;
OtrSky::MidiOut *s_out = nullptr;
MusicBase *s_active = nullptr;
uint32_t s_acc = 0;

const int RATE = 22050;
const int POLL_HZ = 50;

const uint8_t MT32_TO_GM[128] = {
	  0,   1,   0,   2,   4,   4,   5,   3,  16,  17,  18,  16,  16,  19,  20,  21,
	  6,   6,   6,   7,   7,   7,   8, 112,  62,  62,  63,  63,  38,  38,  39,  39,
	 88,  95,  52,  98,  97,  99,  14,  54, 102,  96,  53, 102,  81, 100,  14,  80,
	 48,  48,  49,  45,  41,  40,  42,  42,  43,  46,  45,  24,  25,  28,  27, 104,
	 32,  32,  34,  33,  36,  37,  35,  35,  79,  73,  72,  72,  74,  75,  64,  65,
	 66,  67,  71,  71,  68,  69,  70,  22,  56,  59,  57,  57,  60,  60,  58,  61,
	 61,  11,  11,  98,  14,   9,  14,  13,  12, 107, 107,  77,  78,  78,  76,  76,
	 47, 117, 127, 118, 118, 116, 115, 119, 115, 112,  55, 124, 123,   0,  14, 117
};

// Velocity curve of the GM driver
uint8_t veloOf(uint8_t v) { return v == 0 ? 0 : (uint8_t)(0x40 + v / 2); }

void midiSend(uint8_t st, uint8_t d1, uint8_t d2) {
	if (s_out) s_out->send(st, d1, d2);
}

struct MutexInit {
	MutexInit() { s_mx = xSemaphoreCreateRecursiveMutex(); }
} s_mutexInit;

struct Lock {
	Lock() { xSemaphoreTakeRecursive(s_mx, portMAX_DELAY); }
	~Lock() { xSemaphoreGiveRecursive(s_mx); }
};

class GmChannel : public ChannelBase {
public:
	GmChannel(uint8 *data, uint16 start) : _data(data), _ptr(start), _loop(start), _ch(0), _note(0), _active(true),
		_chVol(0x7F), _musicVol(0x7F) {
		_next = nextTime();
	}
	~GmChannel() override { stopNote(); }
	bool isActive() override { return _active; }
	void updateVolume(uint16 v) override {
		_musicVol = v;
		if (_musicVol > 0) _musicVol = (_musicVol * 2) / 3 + 43;
		midiSend(0xB0 | _ch, 7, (uint8_t)((_chVol * _musicVol) >> 7));
	}
	void stopNote() {
		midiSend(0xB0 | _ch, 0x7B, 0);
		midiSend(0xE0 | _ch, 0, 0x40);
	}
	uint8 process(uint16 aktTime) override {
		if (!_active) return 0;
		uint8 ret = 0;
		_next -= aktTime;
		while (_next < 0 && _active) {
			const uint8 op = _data[_ptr++];
			if (op & 0x80) {
				if (op == 0xFF) {
				} else if (op >= 0x90) {
					switch (op & 0xF) {
					case 0: midiSend(0x90 | _ch, _data[_ptr++], 0); break;
					case 1: stopNote(); _active = false; break;
					case 2: { uint8 i = _data[_ptr++]; midiSend(0xC0 | _ch, MT32_TO_GM[i & 0x7F], 0); break; }
					case 3: ret = _data[_ptr++]; break;
					case 5: midiSend(0xE0 | _ch, 0, _data[_ptr++]); break;
					case 6:
						_chVol = _data[_ptr++];
						midiSend(0xB0 | _ch, 7, (uint8_t)((_chVol * _musicVol) >> 7));
						break;
					case 8: _ptr = _loop; break;
					case 9: midiSend(0x90 | _ch, _note, 0); break;
					case 11: midiSend(0xB0 | _ch, 10, _data[_ptr++]); break;
					case 12: _loop = _ptr; break;
					case 13: { uint8 c = _data[_ptr++]; uint8 d = _data[_ptr++]; midiSend(0xB0 | _ch, c, d); break; }
					default: _active = false; break;   // unknown opcode: stop this channel
					}
				} else {
					_ch = op & 0xF;
				}
			} else {
				_note = op;
				const uint8 vel = veloOf(_data[_ptr++] & 0x7F);
				midiSend(0x90 | _ch, op, vel);
			}
			if (_active) {
				const int32 t = nextTime();
				if (t < 0) { _active = false; break; }
				_next += t;
			}
		}
		return ret;
	}

private:
	int32 nextTime() {
		int32 r = 0;
		uint8 l = 0;
		for (int i = 0; i < 4; i++) {
			l = _data[_ptr++];
			r = (r << 7) | (l & 0x7F);
			if (!(l & 0x80)) break;
		}
		return (l & 0x80) ? -1 : r;
	}

	uint8 *_data;
	uint16 _ptr, _loop;
	int32 _next;
	uint8 _ch, _note;
	bool _active;
	uint8 _chVol;
	uint16 _musicVol;
};

class GmMusic : public MusicBase {
public:
	explicit GmMusic(Disk *d) : MusicBase(nullptr, d) {
		_driverFileBase = 60200;
		Lock l;
		s_active = this;
		s_acc = 0;
		if (s_out) s_out->reset();
	}
	~GmMusic() override {
		Lock l;
		stopMusicInternal();
		s_active = nullptr;
		if (s_out) s_out->reset();
	}
	void setVolume(uint16 v) override {
		Lock l;
		_musicVolume = v;
		for (uint8 i = 0; i < _numberOfChannels; i++) _channels[i]->updateVolume(_musicVolume);
	}
	void tick() {
		if (_musicData) pollMusic();
	}

protected:
	void setupPointers() override {
		if (SkyEngine::_systemVars->gameVersion == 109)
			_musicDataLoc = READ_LE_UINT16(_musicData + 0x79B);
		else
			_musicDataLoc = READ_LE_UINT16(_musicData + 0x7DC);
	}
	void setupChannels(uint8 *channelData) override {
		_numberOfChannels = channelData[0];
		channelData++;
		for (uint8 i = 0; i < _numberOfChannels; i++) {
			const uint16 start = READ_LE_UINT16((uint16 *)channelData + i) + _musicDataLoc;
			_channels[i] = new GmChannel(_musicData, start);
			_channels[i]->updateVolume(_musicVolume);
		}
	}
	void startDriver() override {
		if (s_out) s_out->reset();
	}
};

}  // namespace

// ---- MusicBase (replaces music/musicbase.cpp) ----
MusicBase::MusicBase(Audio::Mixer *m, Disk *d) {
	_musicData = nullptr;
	_mixer = m;
	_skyDisk = d;
	_musicVolume = 127;
	_numberOfChannels = _currentMusic = 0;
}

MusicBase::~MusicBase() {
	Lock l;
	free(_musicData);
	_musicData = nullptr;
}

void MusicBase::loadSection(uint8 sec) {
	uint8 *data = _skyDisk->loadFile(_driverFileBase + FILES_PER_SECTION * sec);   // slow: outside the lock
	Lock l;
	if (_currentMusic) stopMusicInternal();
	free(_musicData);
	_musicData = data;
	_currentSection = sec;
	_musicTempo0 = 0x78;
	_musicTempo1 = 0xC0;
	_onNextPoll.musicToProcess = 0;
	_onNextPoll.stream = nullptr;
	_tempo = _aktTime = 0x10001;
	_numberOfChannels = _currentMusic = 0;
	if (!_musicData) return;
	setupPointers();
	startDriver();
}

bool MusicBase::musicIsPlaying() {
	Lock l;
	for (uint8 i = 0; i < _numberOfChannels; i++)
		if (_channels[i]->isActive()) return true;
	return false;
}

void MusicBase::stopMusic() {
	Lock l;
	stopMusicInternal();
	_onNextPoll.musicToProcess = 0;
}

void MusicBase::stopMusicInternal() {
	for (uint8 i = 0; i < _numberOfChannels; i++) delete _channels[i];
	_numberOfChannels = 0;
	_currentMusic = 0;
}

void MusicBase::updateTempo() {
	const uint16 tempoMul = _musicTempo0 * _musicTempo1;
	const uint16 divisor = 0x4446390 / 23864;
	_tempo = (tempoMul / divisor) << 16;
	_tempo |= (((tempoMul % divisor) << 16) | (tempoMul / divisor)) / divisor;
}

void MusicBase::loadNewMusic() {
	if (!_musicData || _onNextPoll.musicToProcess > _musicData[_musicDataLoc]) {
		_onNextPoll.musicToProcess = 0;
		return;
	}
	if (_currentMusic != 0) stopMusicInternal();
	_currentMusic = _onNextPoll.musicToProcess;
	if (_currentMusic == 0) return;
	uint16 pos = READ_LE_UINT16(_musicData + _musicDataLoc + 1);
	pos += _musicDataLoc + ((_currentMusic - 1) << 1);
	pos = READ_LE_UINT16(_musicData + pos) + _musicDataLoc;
	_musicTempo0 = _musicData[pos];
	_musicTempo1 = _musicData[pos + 1];
	setupChannels(_musicData + pos + 2);
	updateTempo();
}

void MusicBase::pollMusic() {
	if (_onNextPoll.musicToProcess != _currentMusic) loadNewMusic();
	_aktTime += _tempo;
	for (uint8 i = 0; i < _numberOfChannels; i++) {
		const uint8 t = _channels[i]->process((uint16)(_aktTime >> 16));
		if (t) {
			_musicTempo1 = t;
			updateTempo();
		}
	}
	_aktTime &= 0xFFFF;
}

void MusicBase::startMusic(uint16 param) {
	Lock l;
	_onNextPoll.musicToProcess = param & 0xF;
}

uint8 MusicBase::giveVolume() { return (uint8)_musicVolume; }
uint8 MusicBase::giveCurrentMusic() { return _currentMusic; }

MusicBase *newGmMusic(Disk *d) { return new GmMusic(d); }

}  // namespace Sky

namespace OtrSky {

void setMidiOut(MidiOut *out) {
	Sky::Lock l;
	Sky::s_out = out;
}

}  // namespace OtrSky

namespace OtrSkyPort {

void midiSend(uint8_t st, uint8_t d1, uint8_t d2) {
	Sky::Lock l;
	if (Sky::s_out) Sky::s_out->send(st, d1, d2);
}

void midiReset() {
	Sky::Lock l;
	if (Sky::s_out) Sky::s_out->reset();
}

void musicRender(int32_t *acc, int n, int gainQ8) {
	if (!Sky::s_mx || xSemaphoreTakeRecursive(Sky::s_mx, 0) != pdTRUE) return;
	if (Sky::s_out) {
		if (Sky::s_active) {
			Sky::s_acc += (uint32_t)n * Sky::POLL_HZ;
			while (Sky::s_acc >= (uint32_t)Sky::RATE) {
				Sky::s_acc -= Sky::RATE;
				static_cast<Sky::GmMusic *>(Sky::s_active)->tick();
			}
		}
		const int g = gainQ8 * musicVolume() * 3 / 200;
		if (g > 0) Sky::s_out->render(acc, n, g);
	}
	xSemaphoreGiveRecursive(Sky::s_mx);
}

}  // namespace OtrSkyPort
