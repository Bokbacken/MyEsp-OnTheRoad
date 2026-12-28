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
#include "scumm/scumm_v3.h"
#include "scumm/scumm_v4.h"
#include "scumm/scumm_v6.h"
#include "agi/agi.h"
#include "agi/detection.h"
#include "engines/advancedDetector.h"
#include "sci/sci.h"
#include "audio/mididrv.h"
#include "audio/mpu401.h"
#include "otr_scumm.h"
#include "otr_sky.h"
#include "sky_port.h"
#include <dirent.h>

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
Agi::AgiEngine *s_agi = nullptr;
Sci::SciEngine *s_sci = nullptr;
enum class Game { Custom, Loom, Tentacle, Monkey1, Monkey2, Indy3, Indy4, Zak, Sq1, Sq2, Pq1, Pq2, Sq3, Sq1Vga, Sq4, Sq5, Pq3, Gr, Lb1, Lb2, Drb, Mh1, Mh2 };
Game s_game = Game::Loom;
OtrScumm::Spec s_spec;   // used when s_game == Game::Custom

void pollTimers();

const struct { const char *name; int id; } kScummIds[] = {
	{"loom", Scumm::GID_LOOM}, {"zak", Scumm::GID_ZAK}, {"indy3", Scumm::GID_INDY3}, {"indy4", Scumm::GID_INDY4},
	{"maniac", Scumm::GID_MANIAC}, {"monkey", Scumm::GID_MONKEY}, {"monkey2", Scumm::GID_MONKEY2},
	{"monkey_ega", Scumm::GID_MONKEY_EGA}, {"monkey_vga", Scumm::GID_MONKEY_VGA}, {"tentacle", Scumm::GID_TENTACLE}};
const struct { const char *name; int method; } kIndexes[] = {
	{"disknum", Scumm::kGenDiskNum}, {"disknumsteam", Scumm::kGenDiskNumSteam},
	{"roomnum", Scumm::kGenRoomNum}, {"roomnumsteam", Scumm::kGenRoomNumSteam}};
const struct { const char *name; uint32 flag; } kFeatures[] = {
	{"old256", Scumm::GF_OLD256}, {"few_locals", Scumm::GF_FEW_LOCALS}, {"use_key", Scumm::GF_USE_KEY},
	{"audiotracks", Scumm::GF_AUDIOTRACKS}, {"small_header", Scumm::GF_SMALL_HEADER},
	{"old_bundle", Scumm::GF_OLD_BUNDLE}, {"16color", Scumm::GF_16COLOR}, {"new_costumes", Scumm::GF_NEW_COSTUMES}};

int specIndex(const char *name)
{
	for (const auto &i : kIndexes) if (!strcmp(i.name, name)) return i.method;
	return -1;
}

// Comma list -> feature bits; 0xFFFFFFFF when a name is unknown.
uint32 specFeatures(const char *list)
{
	uint32 bits = 0;
	for (const char *s = list; *s;) {
		const char *comma = strchr(s, ',');
		const size_t n = comma ? size_t(comma - s) : strlen(s);
		bool found = false;
		for (const auto &f : kFeatures)
			if (strlen(f.name) == n && !strncmp(f.name, s, n)) { bits |= f.flag; found = true; }
		if (!found && n) return 0xFFFFFFFFu;
		if (!comma) break;
		s = comma + 1;
	}
	return bits;
}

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
		if (!s_eng && !s_agi && !s_sci) return;
		if (s_agi || s_sci) {
			// AGI and SCI saves and loads run synchronously from the engine thread, like ScummVM's own menu does.
			Engine *eng = s_agi ? static_cast<Engine *>(s_agi) : static_cast<Engine *>(s_sci);
			int kind, slot;
			if (!OtrSkyPort::takeRequest(kind, slot)) return;
			if (slot < 1) slot = 1;
			int result = -2;
			if (kind == 1 && eng->canSaveGameStateCurrently()) {
				result = eng->saveGameState(slot, Common::String::format("Save %d", slot)).getCode() == Common::kNoError ? 1 : -1;
			} else if (kind == 2 && eng->canLoadGameStateCurrently()) {
				result = eng->loadGameState(slot).getCode() == Common::kNoError ? 1 : -1;
			}
			OtrSkyPort::finishRequest(result);
			return;
		}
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
			if (s_agi) {
				const uint32_t now = OtrSkyPort::nowMs();
				if (now - _diagMs >= 3000) {
					_diagMs = now;
					Graphics::Surface *surf = g_system->lockScreen();
					int lit = 0;
					const byte *px = static_cast<const byte *>(surf->getPixels());
					for (int i = 0; i < surf->w * surf->h; i += 7) lit += px[i] != 0;
					g_system->unlockScreen();
					char d[120];
					snprintf(d, sizeof(d), "agi: room %d lit %d screen %dx%d", s_agi->getVar(0), lit, surf->w, surf->h);
					OtrSkyPort::logLine(0, d);
				}
			}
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
				if ((s_game == Game::Sq1 || s_game == Game::Sq2 || s_game == Game::Pq1 || s_game == Game::Pq2 || s_game == Game::Sq3 || s_game == Game::Sq1Vga || s_game == Game::Sq4 || s_game == Game::Sq5 || s_game == Game::Pq3 || s_game == Game::Gr || s_game == Game::Lb1 || s_game == Game::Lb2 || s_game == Game::Drb || s_game == Game::Mh1 || s_game == Game::Mh2)) {
					// Parser input: printable ASCII as typed; 17..20 = up/down/right/left arrows.
					if (k >= 17 && k <= 20) {
						static const int arrows[] = {Common::KEYCODE_UP, Common::KEYCODE_DOWN, Common::KEYCODE_RIGHT, Common::KEYCODE_LEFT};
						key(arrows[k - 17], 0);
					} else if (k == 21) key(Common::KEYCODE_KP5, 0);
					else if (k == 13) key(Common::KEYCODE_RETURN, 13);
					else if (k == 8) key(Common::KEYCODE_BACKSPACE, 8);
					else if (k == 27) key(Common::KEYCODE_ESCAPE, 27);
					else if (k >= 32 && k < 127) key(k >= 'A' && k <= 'Z' ? Common::KEYCODE_a + (k - 'A') : k, k);
					return pollEvent(out);
				}
				const int lower = (k >= 'A' && k <= 'Z') ? k + 32 : k;
				if (k >= '0' && k <= '9') key(Common::KEYCODE_0 + (k - '0'), k);   // Code screen of Monkey Island 2
				else if (k == 13) key(Common::KEYCODE_RETURN, 13);
				else if (k == 8) key(Common::KEYCODE_BACKSPACE, 8);
				else key(Common::KEYCODE_a + (lower - 'a'), k);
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
	int listMembers(Common::ArchiveMemberList &list) const override { return listMatchingMembers(list, Common::Path("*")); }
	// SCI loads its patch files (e.g. 0.FON, 100.V56) by pattern; scan the game directory.
	int listMatchingMembers(Common::ArchiveMemberList &list, const Common::Path &pattern, bool = false) const override {
		const Common::String pat = pattern.toString('/');
		int n = 0;
		if (s_game != Game::Sq5) return 0;   // only SQ5 needs its patch files so far; other games are verified without listing
		DIR *d = opendir(OtrSkyPort::baseDir());
		if (!d) return 0;
		while (struct dirent *e = readdir(d)) {
			if (e->d_name[0] == '.') continue;
			Common::String name(e->d_name);
			if (!name.matchString(pat, true)) continue;
			list.push_back(Common::ArchiveMemberPtr(new Common::GenericArchiveMember(Common::Path(name, '/'), *this)));
			n++;
		}
		closedir(d);
		return n;
	}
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


// General MIDI out for iMUSE: the events go to the SoundFont synthesiser behind OtrSkyPort::midiSend. iMUSE's
// 100 Hz timer is polled from the engine thread, so nothing in iMUSE runs concurrently with the scripts.
class OtrMidiDriver : public MidiDriver_MPU401 {
	Common::TimerManager::TimerProc _proc = nullptr;
	void *_ref = nullptr;
	bool _open = false;

	static void tick(void *self) {
		OtrMidiDriver *d = static_cast<OtrMidiDriver *>(self);
		if (d->_proc) d->_proc(d->_ref);
	}

public:
	~OtrMidiDriver() override { close(); }
	int open() override {
		_open = true;
		return 0;
	}
	bool isOpen() const override { return _open; }
	void close() override {
		if (!_open) return;
		_open = false;
		if (g_otrTimer) g_otrTimer->removeTimerProc(&OtrMidiDriver::tick);
		OtrSkyPort::midiReset();
	}
	void send(uint32 b) override {
		const uint8_t st = uint8_t(b & 0xFF);
		if (st >= 0xF0) return;
		OtrSkyPort::midiSend(st, uint8_t((b >> 8) & 0x7F), uint8_t((b >> 16) & 0x7F));
	}
	void setTimerCallback(void *ref, Common::TimerManager::TimerProc proc) override {
		_ref = ref;
		_proc = proc;
		if (g_otrTimer) {
			g_otrTimer->removeTimerProc(&OtrMidiDriver::tick);
			if (proc) g_otrTimer->installTimerProc(&OtrMidiDriver::tick, int32(10000), this, "otrmidi");
		}
	}
};

void runGame() {
	g_otrEvents = &s_events;
	g_otrAudioCd = OtrScumm::newOggCd();
	s_timer.clear();
	g_otrTimer = &s_timer;
	g_otrSaves = otrScummSaves();
	g_system = makeEspSystem();
	g_system->initBackend();
	SearchMan.add("otr", new DirArchive);

	const char *target = s_game == Game::Tentacle ? "tentacle" : s_game == Game::Monkey1 ? "monkey" : s_game == Game::Monkey2 ? "monkey2" : s_game == Game::Indy3 ? "indy3" : s_game == Game::Indy4 ? "atlantis" : s_game == Game::Zak ? "zak" : s_game == Game::Sq1 ? "sq1" : s_game == Game::Sq2 ? "sq2" : s_game == Game::Pq1 ? "pq1" : s_game == Game::Pq2 ? "pq2" : s_game == Game::Sq3 ? "sq3" : s_game == Game::Sq1Vga ? "sq1vga" : s_game == Game::Sq4 ? "sq4" : s_game == Game::Sq5 ? "sq5" : s_game == Game::Pq3 ? "pq3" : s_game == Game::Gr ? "gr" : s_game == Game::Lb1 ? "lb1" : s_game == Game::Lb2 ? "lb2" : s_game == Game::Drb ? "drbrain" : s_game == Game::Mh1 ? "mh1" : s_game == Game::Mh2 ? "mh2" : s_game == Game::Custom ? s_spec.gameId : "loom";
	g_otrTargetName = target;
	ConfMan.addGameDomain(target);
	ConfMan.setActiveDomain(target);
	ConfMan.set("gameid", target);
	ConfMan.set("path", OtrSkyPort::baseDir());
	if (s_game != Game::Loom) {
		// Volume keys default to 0 when absent; the port scales the levels itself.
		ConfMan.setInt("music_volume", 255);
		ConfMan.setInt("sfx_volume", 255);
		ConfMan.setInt("speech_volume", 255);
		ConfMan.setBool("subtitles", true);
	}

	if (s_game == Game::Pq2 || s_game == Game::Sq3 || s_game == Game::Sq1Vga || s_game == Game::Sq4 || s_game == Game::Sq5 || s_game == Game::Pq3 || s_game == Game::Lb1 || s_game == Game::Lb2 || s_game == Game::Drb) {
		// SCI0 (resource.map/resource.00x): PC speaker/PCjr class sound, EGA, the game's own save screens.
		ConfMan.set("music_driver", "auto");
		ConfMan.set("platform", "pc");
		ConfMan.set("render_mode", (s_game == Game::Sq1Vga || s_game == Game::Sq4 || s_game == Game::Sq5 || s_game == Game::Lb2 || s_game == Game::Drb) ? "vga" : "ega");
		ConfMan.set("language", "en");
		ConfMan.set("guioptions", "");
		ConfMan.setBool("disable_dithering", false);
		ConfMan.setBool("enable_high_resolution_graphics", false);
		ConfMan.setBool("audio_popfix_enabled", false);
		ConfMan.setBool("enable_bearded_musicians", false);
		ConfMan.setBool("enable_censoring", false);
		ConfMan.setBool("enable_video_upscale", false);
		ConfMan.setBool("enable_hq_video", false);
		ConfMan.setBool("gmm_save_enabled", false);
		ConfMan.setBool("mute", false);
		ConfMan.setBool("native_mt32", false);
		ConfMan.setBool("prefer_digitalsfx", false);
		ConfMan.setBool("silver_cursors", false);
		ConfMan.setBool("use_cdaudio", false);
		ConfMan.setBool("windows_cursors", false);
		ConfMan.setInt("midi_mode", 0);
		ConfMan.setInt("save_slot", -1);
		static ADGameDescription desc;
		memset((void *)&desc, 0, sizeof(desc));
		desc.gameId = s_game == Game::Lb1 ? "laurabow" : s_game == Game::Lb2 ? "laurabow2" : s_game == Game::Drb ? "castlebrain" : s_game == Game::Sq4 ? "sq4" : s_game == Game::Sq5 ? "sq5" : s_game == Game::Pq3 ? "pq3" : s_game == Game::Sq1Vga ? "sq1sci" : s_game == Game::Sq3 ? "sq3" : "pq2";
		desc.extra = "";
		desc.language = Common::EN_ANY;
		desc.platform = Common::kPlatformDOS;
		Sci::SciEngine *a = new Sci::SciEngine(g_system, &desc, static_cast<Sci::SciGameId>(s_game == Game::Lb1 ? Sci::GID_LAURABOW : s_game == Game::Lb2 ? Sci::GID_LAURABOW2 : s_game == Game::Drb ? Sci::GID_CASTLEBRAIN : s_game == Game::Sq4 ? Sci::GID_SQ4 : s_game == Game::Sq5 ? Sci::GID_SQ5 : s_game == Game::Pq3 ? Sci::GID_PQ3 : s_game == Game::Sq1Vga ? Sci::GID_SQ1 : s_game == Game::Sq3 ? Sci::GID_SQ3 : Sci::GID_PQ2));
		g_engine = a;
		s_sci = a;
		OtrSkyPort::markRunning();
		Common::Error err = static_cast<Engine *>(a)->run();
		s_sci = nullptr;
		if (err.getCode() != Common::kNoError) OtrSkyPort::logLine(1, "sci: run() returned an error");
		OtrScumm::shutdownOggCd();
		g_engine = nullptr;
		g_system = nullptr;
		return;
	}

	if ((s_game == Game::Sq1 || s_game == Game::Sq2 || s_game == Game::Pq1 || s_game == Game::Gr || s_game == Game::Mh1 || s_game == Game::Mh2)) {
		// AGI v2 (LOGDIR/VOL.x layout, interpreter 2.440): PCjr sound, the game's own save screens, no ScummVM dialogs.
		ConfMan.set("music_driver", "auto");   // "auto" selects the PCjr emulation; anything else would query MIDI device plugins
		ConfMan.setBool("originalsaveload", true);
		ConfMan.setBool("mousesupport", true);
		ConfMan.setBool("herculesfont", false);
		ConfMan.setBool("predictivedlgonmouseclick", false);
		ConfMan.set("platform", "pc");
		ConfMan.set("render_mode", "ega");
		static Agi::AGIGameDescription desc;
		memset((void *)&desc, 0, sizeof(desc));
		const bool sq2 = s_game == Game::Sq2;
		const bool pq1 = s_game == Game::Pq1;
		const bool mh1 = s_game == Game::Mh1, mh2 = s_game == Game::Mh2;
		const bool gr = s_game == Game::Gr || mh1 || mh2;
		desc.desc.gameId = mh1 ? "mh1" : mh2 ? "mh2" : gr ? "goldrush" : pq1 ? "pq1" : sq2 ? "sq2" : "sq1";
		desc.desc.extra = "";
		desc.desc.language = Common::EN_ANY;
		desc.desc.platform = Common::kPlatformDOS;
		desc.gameID = mh1 ? Agi::GID_MH1 : mh2 ? Agi::GID_MH2 : gr ? Agi::GID_GOLDRUSH : pq1 ? Agi::GID_PQ1 : sq2 ? Agi::GID_SQ2 : Agi::GID_SQ1;
		desc.gameType = gr ? Agi::GType_V3 : Agi::GType_V2;
		desc.features = 0;
		desc.version = mh1 ? 0x3107 : gr ? 0x3149 : pq1 ? 0x2917 : sq2 ? 0x2936 : 0x2440;
		Agi::AgiEngine *a = new Agi::AgiEngine(g_system, &desc);
		g_engine = a;
		s_agi = a;
		OtrSkyPort::markRunning();
		Common::Error err = static_cast<Engine *>(a)->run();
		if (err.getCode() != Common::kNoError) OtrSkyPort::logLine(1, "agi: run() returned an error");
		OtrScumm::shutdownOggCd();
		s_agi = nullptr;
		g_engine = nullptr;
		g_system = nullptr;
		return;
	}

	Scumm::DetectorResult dr;
	memset((void *)&dr, 0, sizeof(dr));
	dr.language = Common::EN_ANY;
	dr.md5 = "00000000000000000000000000000000";
	Scumm::ScummEngine *e;
	if (s_game == Game::Monkey1 || s_game == Game::Monkey2) {
		// v5 DOS layout; the CD version of Monkey Island 1 plays its music from the ripped CD tracks.
		const bool mi1 = s_game == Game::Monkey1;
		dr.fp.pattern = mi1 ? "monkey.%03d" : "monkey2.%03d";
		dr.fp.genMethod = Scumm::kGenDiskNum;
		dr.game.gameid = mi1 ? "monkey" : "monkey2";
		dr.game.variant = "";
		dr.game.id = mi1 ? Scumm::GID_MONKEY : Scumm::GID_MONKEY2;
		dr.game.version = 5;
		dr.game.midi = 0;
		dr.game.features = Scumm::GF_USE_KEY | (mi1 ? Scumm::GF_AUDIOTRACKS : 0);
		dr.game.platform = Common::kPlatformDOS;
		e = new Scumm::ScummEngine_v5(g_system, dr);
	} else if (s_game == Game::Indy3) {
		// Steam release: the index is embedded in the Windows exe; no music engine, like Loom
		dr.fp.pattern = "%02d.LFL";
		dr.fp.genMethod = Scumm::kGenRoomNumSteam;
		dr.game.gameid = "indy3";
		dr.game.variant = "Steam";
		dr.game.preferredTag = "steam";
		dr.game.id = Scumm::GID_INDY3;
		dr.game.version = 3;
		dr.game.midi = 0;
		dr.game.features = Scumm::GF_OLD256 | Scumm::GF_FEW_LOCALS;
		dr.game.platform = Common::kPlatformWindows;
		e = new Scumm::ScummEngine_v3(g_system, dr);
	} else if (s_game == Game::Zak) {
		// Experimental: the FM Towns data of Zak McKracken (Steam "enhanced" folder) on the plain SCUMM v3 256-colour path;
		// the platform is not FM Towns, so none of the unported Towns screen/audio code is reached.
		dr.fp.pattern = "%02d.LFL";
		dr.fp.genMethod = Scumm::kGenRoomNum;
		dr.game.gameid = "zak";
		dr.game.variant = "FM-TOWNS";
		dr.game.id = Scumm::GID_ZAK;
		dr.game.version = 3;
		dr.game.midi = 0;
		dr.game.features = Scumm::GF_OLD256 | Scumm::GF_FEW_LOCALS | Scumm::GF_AUDIOTRACKS;
		dr.game.platform = Common::kPlatformDOS;
		e = new Scumm::ScummEngine_v3(g_system, dr);
	} else if (s_game == Game::Indy4) {
		// CD talkie layout: ATLANTIS.000/.001 with speech in monster.so3 (MP3)
		dr.fp.pattern = "atlantis.%03d";
		dr.fp.genMethod = Scumm::kGenDiskNum;
		dr.game.gameid = "atlantis";
		dr.game.variant = "";
		dr.game.id = Scumm::GID_INDY4;
		dr.game.version = 5;
		dr.game.midi = 0;
		dr.game.features = Scumm::GF_USE_KEY;
		dr.game.platform = Common::kPlatformDOS;
		e = new Scumm::ScummEngine_v5(g_system, dr);
	} else if (s_game == Game::Custom) {
		// Described by game.ini (OtrScumm::Spec) instead of a compiled-in entry.
		for (const auto &i : kScummIds) if (!strcmp(i.name, s_spec.gameId)) dr.game.id = (decltype(dr.game.id))i.id;
		dr.fp.pattern = s_spec.pattern;
		dr.fp.genMethod = (decltype(dr.fp.genMethod))specIndex(s_spec.index);
		dr.game.gameid = s_spec.gameId;
		dr.game.variant = s_spec.variant;
		if (!strcmp(s_spec.variant, "Steam")) dr.game.preferredTag = "steam";
		dr.game.version = s_spec.version;
		dr.game.midi = 0;
		dr.game.features = (decltype(dr.game.features))specFeatures(s_spec.features);
		dr.game.platform = !strcmp(s_spec.platform, "windows") ? Common::kPlatformWindows : Common::kPlatformDOS;
		e = s_spec.version == 3 ? static_cast<Scumm::ScummEngine *>(new Scumm::ScummEngine_v3(g_system, dr))
		  : s_spec.version == 4 ? static_cast<Scumm::ScummEngine *>(new Scumm::ScummEngine_v4(g_system, dr))
		  : s_spec.version == 6 ? static_cast<Scumm::ScummEngine *>(new Scumm::ScummEngine_v6(g_system, dr))
		  : static_cast<Scumm::ScummEngine *>(new Scumm::ScummEngine_v5(g_system, dr));
	} else if (s_game == Game::Tentacle) {
		// Floppy-style entry: no speech file is read and the music engine is only enabled for Day of the Tentacle (setupMusic).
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

MidiDriver *otrCreateMidiDriver() { return (s_game == Game::Custom && !strcmp(s_spec.music, "soundfont")) || s_game == Game::Tentacle || s_game == Game::Monkey2 || s_game == Game::Indy4 ? new OtrMidiDriver : nullptr; }

namespace OtrScumm {

int currentRoom() { return s_eng ? static_cast<int>(s_eng->_currentRoom) : -1; }

bool startLoom(const char *dataDir)
{
	static const char *const files[] = {"000.LFL", "901.LFL", "DISK01.LEC", nullptr};
	s_game = Game::Loom;
	return OtrSky::startEngine(dataDir, runGame, files);
}

bool startTentacle(const char *dataDir)
{
	static const char *const files[] = {"TENTACLE.000", "TENTACLE.001", nullptr};
	s_game = Game::Tentacle;
	return OtrSky::startEngine(dataDir, runGame, files);
}

bool startMonkey(int episode, const char *dataDir)
{
	static const char *const files1[] = {"MONKEY.000", "MONKEY.001", nullptr};
	static const char *const files2[] = {"MONKEY2.000", "MONKEY2.001", nullptr};
	s_game = episode == 2 ? Game::Monkey2 : Game::Monkey1;
	return OtrSky::startEngine(dataDir, runGame, episode == 2 ? files2 : files1);
}

bool startIndy(int episode, const char *dataDir)
{
	static const char *const files3[] = {"01.LFL", "Indiana Jones and the Last Crusade.exe", nullptr};
	static const char *const files4[] = {"ATLANTIS.000", "ATLANTIS.001", nullptr};
	s_game = episode == 3 ? Game::Indy3 : Game::Indy4;
	return OtrSky::startEngine(dataDir, runGame, episode == 3 ? files3 : files4);
}

bool startAgi(int game, const char *dataDir)
{
	static const char *const files[] = {"LOGDIR", "PICDIR", "VIEWDIR", "SNDDIR", "OBJECT", "VOL.0", nullptr};
	static const char *const filesGr[] = {"GRDIR", "GRVOL.0", "OBJECT", "WORDS.TOK", nullptr};
	static const char *const filesMh1[] = {"MHDIR", "MHVOL.0", "OBJECT", "WORDS.TOK", nullptr};
	static const char *const filesMh2[] = {"MH2DIR", "MH2VOL.0", "OBJECT", "WORDS.TOK", nullptr};
	s_game = game == 6 ? Game::Mh2 : game == 5 ? Game::Mh1 : game == 4 ? Game::Gr : game == 3 ? Game::Pq1 : game == 2 ? Game::Sq2 : Game::Sq1;
	return OtrSky::startEngine(dataDir, runGame, game == 6 ? filesMh2 : game == 5 ? filesMh1 : game == 4 ? filesGr : files);
}

bool startSci(int game, const char *dataDir)
{
	static const char *const files[] = {"RESOURCE.MAP", game == 3 || game == 4 || game == 5 || game == 9 || game == 10 ? "RESOURCE.000" : "RESOURCE.001", nullptr};
	s_game = game == 10 ? Game::Drb : game == 9 ? Game::Lb2 : game == 8 ? Game::Lb1 : game == 6 ? Game::Pq3 : game == 5 ? Game::Sq5 : game == 4 ? Game::Sq4 : game == 3 ? Game::Sq1Vga : game == 2 ? Game::Sq3 : Game::Pq2;
	return OtrSky::startEngine(dataDir, runGame, files);
}

bool specValid(const Spec &s)
{
	bool idOk = false;
	for (const auto &i : kScummIds) if (!strcmp(i.name, s.gameId)) idOk = true;
	return idOk && s.version >= 3 && s.version <= 6 && s.pattern[0] && strstr(s.pattern, "%") && specIndex(s.index) >= 0 &&
	       specFeatures(s.features) != 0xFFFFFFFFu && (!s.music[0] || !strcmp(s.music, "none") || !strcmp(s.music, "soundfont")) &&
	       (!s.platform[0] || !strcmp(s.platform, "dos") || !strcmp(s.platform, "windows"));
}

bool startSpec(const Spec &spec, const char *dataDir)
{
	if (!specValid(spec)) return false;
	static Spec keep;
	static char files[160];
	static const char *list[12];
	keep = spec;
	s_spec = keep;
	s_game = Game::Custom;
	strlcpy(files, spec.files, sizeof(files));
	int n = 0;
	for (char *tok = strtok(files, ","); tok && n < 11; tok = strtok(nullptr, ",")) list[n++] = tok;
	list[n] = nullptr;
	return OtrSky::startEngine(dataDir, runGame, list);
}

bool startZak(const char *dataDir)
{
	static const char *const files[] = {"00.LFL", "01.LFL", nullptr};
	s_game = Game::Zak;
	return OtrSky::startEngine(dataDir, runGame, files);
}

}  // namespace OtrScumm
