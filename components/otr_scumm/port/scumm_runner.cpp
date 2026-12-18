// Engine runner for the SCUMM port: builds a ScummEngine_v4 for Loom (Steam/CD layout) on the shared Sky-port
// OSystem. Derived from the host prototype in docs/SCUMM_FEASIBILITY.md. The pointer, skip and pause buttons of the
// UI become ScummVM events; sound is discarded for now.
#include "common/scummsys.h"
#include "common/system.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/queue.h"
#include "common/textconsole.h"
#include "common/timer.h"
#include "common/archive.h"
#include "common/file.h"
#include "backends/audiocd/audiocd.h"
#include "engines/engine.h"
#include "scumm/scumm.h"
#include "scumm/detection.h"
#include "scumm/scumm_v4.h"
#include "scumm/scumm_v6.h"
#include "otr_scumm.h"
#include "otr_sky.h"
#include "sky_port.h"

OSystem *makeEspSystem();
extern Common::EventManager *g_otrEvents;
extern AudioCDManager *g_otrAudioCd;
extern Common::TimerManager *g_otrTimer;
extern Common::SaveFileManager *g_otrSaves;
Common::SaveFileManager *otrScummSaves();
extern Engine *g_engine;
extern const char *g_otrTargetName;

namespace OtrScumm { AudioCDManager *newOggCd(); void shutdownOggCd(); }

namespace {

Scumm::ScummEngine *s_eng = nullptr;

void pollTimers();

class ScummEvents : public Common::EventManager {
	Common::Queue<Common::Event> _q;
	Common::Point _pos;
	bool _havePos = false;

	void push(Common::EventType t, int x, int y) {
		Common::Event e;
		e.type = t;
		e.mouse = Common::Point(x, y);
		_q.push(e);
	}
	void key(int code, int ascii) {
		for (int i = 0; i < 2; ++i) {
			Common::Event e;
			e.type = i == 0 ? Common::EVENT_KEYDOWN : Common::EVENT_KEYUP;
			e.kbd.keycode = (Common::KeyCode)code;
			e.kbd.ascii = ascii;
			_q.push(e);
		}
	}

	bool _saveBusy = false;

	// Bridges the UI's save/load requests to the engine, which performs them in its own loop.
	void serviceSaves() {
		if (!s_eng) return;
		if (_saveBusy) {
			const int r = s_eng->otrSaveResult();
			if (r) {
				_saveBusy = false;
				OtrSkyPort::finishRequest(r);
			}
			return;
		}
		int kind, slot;
		if (!OtrSkyPort::takeRequest(kind, slot)) return;
		if (kind == 1 || kind == 2) {
			if (slot < 0) slot = 0;
			if (s_eng->otrRequest(kind == 1, slot)) {
				_saveBusy = true;
				return;
			}
		}
		OtrSkyPort::finishRequest(-2);
	}

	uint32_t _diagMs = 0;
	char _diag[160] = {0};

public:
	bool pollEvent(Common::Event &out) override {
		while (OtrSkyPort::paused() && !OtrSkyPort::g_quit) OtrSkyPort::sleepMs(30);
		pollTimers();
		serviceSaves();
		if (_q.empty()) {
			// Actor trails stay on screen otherwise; redraw background and actors each frame.
			if (s_eng) {
				s_eng->otrForceRedraw();
				const uint32_t now = OtrSkyPort::nowMs();
				if (now - _diagMs >= 2000) {
					_diagMs = now;
					char d[160];
					s_eng->otrDiag(d, sizeof(d));
					if (strcmp(d, _diag) != 0) {
						strcpy(_diag, d);
						OtrSkyPort::logLine(0, d);
					}
				}
			}
			OtrSkyPort::Input in;
			OtrSkyPort::takeInput(in);
			if (!_havePos || in.x != _pos.x || in.y != _pos.y) {
				_havePos = true;
				_pos = Common::Point(in.x, in.y);
				push(Common::EVENT_MOUSEMOVE, in.x, in.y);
			}
			if (in.clickCount > 0) {
				const bool right = in.clicks[0] == 1;
				char m[64];
				snprintf(m, sizeof(m), "scumm: %s click at %d,%d room %d", right ? "right" : "left", in.x, in.y, s_eng ? (int)s_eng->_currentRoom : -1);
				OtrSkyPort::logLine(0, m);
				push(right ? Common::EVENT_RBUTTONDOWN : Common::EVENT_LBUTTONDOWN, in.x, in.y);
				push(right ? Common::EVENT_RBUTTONUP : Common::EVENT_LBUTTONUP, in.x, in.y);
			}
			if (const int k = OtrSkyPort::takeKey()) {
				char m[24];
				snprintf(m, sizeof(m), "scumm: key %c", k);
				OtrSkyPort::logLine(0, m);
				const int lower = (k >= 'A' && k <= 'Z') ? k + 32 : k;
				key(Common::KEYCODE_a + (lower - 'a'), k);
			}
			if (OtrSkyPort::takeSkipLine()) key(Common::KEYCODE_ESCAPE, 27);
		}
		if (_q.empty()) return false;
		out = _q.pop();
		return true;
	}
	void pushEvent(const Common::Event &e) override { _q.push(e); }
	void purgeMouseEvents() override {}
	void purgeKeyboardEvents() override {}
	Common::Point getMousePos() const override { return _pos; }
	int getButtonState() const override { return OtrSkyPort::buttonState(); }
	int getModifierState() const override { return 0; }
	int shouldQuit() const override { return OtrSkyPort::g_quit; }
	int shouldReturnToLauncher() const override { return 0; }
	void resetReturnToLauncher() override {}
	void resetQuit() override {}
	Common::Keymapper *getKeymapper() override { return nullptr; }
	Common::Keymap *getGlobalKeymap() override { return nullptr; }
};


// Timer procs run from the engine's event poll. Loom CD's music timer (what its scripts wait on) is one of them.
class PolledTimer : public Common::TimerManager {
	struct Slot {
		TimerProc proc = nullptr;
		void *ref = nullptr;
		uint32_t intervalUs = 0;
		uint64_t nextUs = 0;
	} _s[4];

public:
	bool installTimerProc(TimerProc proc, int32 interval, void *ref, const Common::String &) override {
		removeTimerProc(proc);
		for (Slot &s : _s) {
			if (s.proc) continue;
			s.proc = proc;
			s.ref = ref;
			s.intervalUs = interval > 0 ? (uint32_t)interval : 1000;
			s.nextUs = (uint64_t)OtrSkyPort::nowMs() * 1000 + s.intervalUs;
			return true;
		}
		return false;
	}
	void removeTimerProc(TimerProc proc) override {
		for (Slot &s : _s)
			if (s.proc == proc) s.proc = nullptr;
	}
	void clear() { for (Slot &s : _s) s.proc = nullptr; }
	void poll() {
		const uint64_t now = (uint64_t)OtrSkyPort::nowMs() * 1000;
		for (Slot &s : _s) {
			for (int n = 0; s.proc && s.nextUs <= now && n < 64; ++n) {
				s.nextUs += s.intervalUs;
				s.proc(s.ref);
			}
			if (s.proc && s.nextUs <= now) s.nextUs = now + s.intervalUs;
		}
	}
};

// The engine looks files up through SearchMan; this archive serves the game directory case-insensitively.
class DirArchive : public Common::Archive {
public:
	bool hasFile(const Common::Path &p) const override { return Common::File::exists(p); }
	int listMembers(Common::ArchiveMemberList &) const override { return 0; }
	const Common::ArchiveMemberPtr getMember(const Common::Path &p) const override {
		return hasFile(p) ? Common::ArchiveMemberPtr(new Common::GenericArchiveMember(p, *this)) : Common::ArchiveMemberPtr();
	}
	Common::SeekableReadStream *createReadStreamForMember(const Common::Path &p) const override {
		Common::File *f = new Common::File;
		if (f->open(p)) return f;
		delete f;
		return nullptr;
	}
};

ScummEvents s_events;
PolledTimer s_timer;

void pollTimers() { s_timer.poll(); }

bool s_tentacle = false;

void runGame() {
	g_otrEvents = &s_events;
	g_otrAudioCd = OtrScumm::newOggCd();
	s_timer.clear();
	g_otrTimer = &s_timer;
	g_otrSaves = otrScummSaves();
	g_system = makeEspSystem();
	g_system->initBackend();
	SearchMan.add("otr", new DirArchive);

	const char *target = s_tentacle ? "tentacle" : "loom";
	g_otrTargetName = target;
	ConfMan.addGameDomain(target);
	ConfMan.setActiveDomain(target);
	ConfMan.set("gameid", target);
	ConfMan.set("path", OtrSkyPort::baseDir());

	Scumm::DetectorResult dr;
	memset((void *)&dr, 0, sizeof(dr));
	dr.language = Common::EN_ANY;
	dr.md5 = "00000000000000000000000000000000";
	Scumm::ScummEngine *e;
	if (s_tentacle) {
		// Floppy-style entry: no speech file is read and the music engine stays off (setupMusic is bypassed).
		dr.fp.pattern = "tentacle.%03d";
		dr.fp.genMethod = Scumm::kGenDiskNum;
		dr.game.gameid = "tentacle";
		dr.game.variant = "";
		dr.game.id = Scumm::GID_TENTACLE;
		dr.game.version = 6;
		dr.game.midi = 0;
		dr.game.features = Scumm::GF_USE_KEY;
		dr.game.platform = Common::kPlatformDOS;
		e = new Scumm::ScummEngine_v6(g_system, dr);
	} else {
		dr.fp.pattern = "%03d.LFL";
		dr.fp.genMethod = Scumm::kGenRoomNum;
		dr.game.gameid = "loom";
		dr.game.variant = "Steam";
		dr.game.preferredTag = "steam";
		dr.game.id = Scumm::GID_LOOM;
		dr.game.version = 4;
		dr.game.midi = 0;
		dr.game.features = Scumm::GF_AUDIOTRACKS;
		dr.game.platform = Common::kPlatformWindows;
		e = new Scumm::ScummEngine_v4(g_system, dr);
	}
	g_engine = e;
	s_eng = e;
	OtrSkyPort::markRunning();
	Common::Error err = e->run();
	if (err.getCode() != Common::kNoError) OtrSkyPort::logLine(1, "scumm: run() returned an error");
	OtrScumm::shutdownOggCd();
	// The engine and the OSystem shim are not destroyed: their destructors reach parts that are stubbed out.
	s_eng = nullptr;
	g_engine = nullptr;
	g_system = nullptr;
}

}  // namespace

namespace OtrScumm {

bool startLoom(const char *dataDir)
{
	static const char *const files[] = {"000.LFL", "901.LFL", "DISK01.LEC", nullptr};
	s_tentacle = false;
	return OtrSky::startEngine(dataDir, runGame, files);
}

bool startTentacle(const char *dataDir)
{
	static const char *const files[] = {"TENTACLE.000", "TENTACLE.001", nullptr};
	s_tentacle = true;
	return OtrSky::startEngine(dataDir, runGame, files);
}

}  // namespace OtrScumm
