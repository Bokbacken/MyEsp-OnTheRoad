// Engine runner for the Sky port: replaces ScummVM's sky.cpp, control.cpp and music/musicbase.cpp with a
// headless setup (no intro, no audio, no control panel / save UI) that follows SkyEngine::init() and
// SkyEngine::go(). Derived from the host prototype in docs/SKY_FEASIBILITY.md.
#include "common/scummsys.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/debug.h"
#include "common/file.h"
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
#include "sky/grid.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sky_port.h"
#include "sky_save.h"

OSystem *makeEspSystem();

namespace Sky {

// ---- SkyEngine statics (subset of sky.cpp) ----
void *SkyEngine::_itemList[300];
SystemVars *SkyEngine::_systemVars = nullptr;
const char *SkyEngine::shortcutsKeymapId = "sky-shortcuts";

bool SkyEngine::isDemo() {
	switch (_systemVars->gameVersion) {
	case 109: case 267: case 272: case 365: return true;
	default: return false;
	}
}
bool SkyEngine::isCDVersion() { return _systemVars->gameVersion >= 365; }
bool SkyEngine::isIbass() { return false; }
void *SkyEngine::fetchItem(uint32 num) { return _itemList[num]; }
int SkyEngine::giveCurrentScreen() { return Logic::_scriptVariables[SCREEN]; }
uint32 SkyEngine::giveScriptVar(uint32 s) { return Logic::_scriptVariables[s]; }
void SkyEngine::setSeenScreen(int s) { if (s < TOTAL_SCREENS) _systemVars->_seenScreen[s] = true; }
bool SkyEngine::hasSeenScreen(int s) { return s < TOTAL_SCREENS ? _systemVars->_seenScreen[s] : false; }
void SkyEngine::setHintAnswerSeen(int a) { if (a < TOTAL_HINT_ANSWERS) _systemVars->_answerSeen[a] = true; }
bool SkyEngine::isHintAnswerSeen(int a) { return a < TOTAL_HINT_ANSWERS ? _systemVars->_answerSeen[a] : false; }
Common::String SkyEngine::giveButton(const Common::String &b) { return b; }

// ---- MusicBase: no-op (no audio) ----
MusicBase::MusicBase(Audio::Mixer *m, Disk *d) : _mixer(m), _skyDisk(d), _musicData(nullptr) {}
MusicBase::~MusicBase() {}
void MusicBase::loadSection(uint8) {}
void MusicBase::startMusic(uint16 p) { _currentMusic = (uint8)p; }
void MusicBase::stopMusic() {}
bool MusicBase::musicIsPlaying() { return false; }
uint8 MusicBase::giveVolume() { return 0; }
uint8 MusicBase::giveCurrentMusic() { return _currentMusic; }

namespace {

class NullMusic : public MusicBase {
public:
	NullMusic(Disk *d) : MusicBase(nullptr, d) {}
	void setVolume(uint16) override {}
protected:
	void setupPointers() override {}
	void setupChannels(uint8 *) override {}
	void startDriver() override {}
};

void applyInput(Mouse *mouse) {
	OtrSkyPort::Input in;
	OtrSkyPort::takeInput(in);
	mouse->mouseMoved((uint16)in.x, (uint16)in.y);
	if (in.clickCount > 0)
		mouse->buttonPressed((uint8)in.clicks[0]);  // the engine consumes it at the end of mouseEngine()
}

} // namespace
} // namespace Sky

using namespace Sky;

namespace OtrSkyPort {

void runEngine() {
	saveInit();
	g_system = makeEspSystem();
	SkyEngine::_systemVars = new SystemVars();
	SystemVars *sv = SkyEngine::_systemVars;
	memset(sv, 0, sizeof(*sv));
	sv->currentPalette = 4316;

	g_system->initSize(320, 200);
	Disk *disk = new Disk();
	Sound *sound = new Sound(g_system->getMixer(), disk, 127);
	sv->gameVersion = disk->determineGameVersion();
	NullMusic *music = new NullMusic(disk);
	sv->systemFlags |= SF_SBLASTER | SF_ALLOW_TEXT | SF_PLAY_VOCS;
	if (SkyEngine::isCDVersion()) sv->systemFlags |= SF_ALLOW_SPEECH;   // subtitles stay on too
	sv->gameSpeed = 80;

	SkyCompact *compact = new SkyCompact();
	Text *text = new Text(nullptr, disk, compact);
	Screen *screen = new Screen(g_system, disk, compact);
	Mouse *mouse = new Mouse(g_system, disk, compact, screen);

	for (int i = 0; i < 300; i++)
		SkyEngine::_itemList[i] = nullptr;
	static const int fixed[] = {49, 50, 73, 262, 36, 263, 264, 265, 266, 267, 269, 271, 272};
	for (int id : fixed) {
		if (SkyEngine::isDemo() && id != 49 && id != 50 && id != 73 && id != 262)
			continue;
		SkyEngine::_itemList[id] = disk->loadFile(id);
	}

	Logic *logic = new Logic(compact, screen, disk, text, music, mouse, sound);
	mouse->useLogicInstance(logic);

	SaveCtx sctx = {logic, compact, disk, sound, music, text, mouse, screen, sv, 0, 0};
	sctx.savedCharSet = text->giveCurrentCharSet();
	sctx.savedMouse = MOUSE_NORMAL;

	// Same as Control::restartGame(): skip the intro and start in the first scene.
	screen->clearScreen(true);
	logic->initScreen0();
	char path[160];
	if (slotFile(0, path, sizeof(path))) {
		FILE *probe = fopen(path, "rb");
		if (probe) {
			fclose(probe);
			if (!loadFromFile(sctx, path)) {
				logLine(1, "sky: autosave could not be loaded; starting a new game");
				screen->clearScreen(true);
				logic->initScreen0();
			}
		}
	}
	markRunning();
	uint32 lastAutoSave = nowMs();

	uint32 delayCount = nowMs();
	bool wasPaused = false;
	while (!g_quit) {
		if (SkyEngine::isCDVersion()) {
			if (OtrSkyPort::subtitles()) sv->systemFlags |= SF_ALLOW_TEXT;
			else sv->systemFlags &= ~SF_ALLOW_TEXT;
		}
		const bool pausedNow = OtrSkyPort::paused();
		if (pausedNow != wasPaused) {
			wasPaused = pausedNow;
			if (pausedNow) screen->halvePalette();
			else screen->setPaletteEndian((uint8 *)compact->fetchCpt(sv->currentPalette));
			g_system->updateScreen();
			delayCount = nowMs();
		}
		int reqKind = 0, reqSlot = 0;
		if (takeRequest(reqKind, reqSlot)) {
			int result = -2;
			if (reqKind == 2 && reqSlot == -1) {
				result = saveAllowed() ? (newGame(sctx) ? 1 : -1) : -2;
			} else if (reqKind == 2) {
				if (saveAllowed() && slotFile(reqSlot, path, sizeof(path)))
					result = loadFromFile(sctx, path) ? 1 : -1;
			} else if (saveAllowed() && slotFile(reqSlot, path, sizeof(path))) {
				sctx.savedCharSet = text->giveCurrentCharSet();
				sctx.savedMouse = mouse->giveCurrentMouseType();
				result = saveToFile(sctx, path) ? 1 : -1;
			}
			delayCount = nowMs();
			lastAutoSave = nowMs();
			finishRequest(result);
		}
		if (pausedNow) {
			sleepMs(40);
			continue;
		}
		if (nowMs() - lastAutoSave >= 300000) {
			lastAutoSave = nowMs();
			if (saveAllowed() && slotFile(0, path, sizeof(path))) {
				sctx.savedCharSet = text->giveCurrentCharSet();
				sctx.savedMouse = mouse->giveCurrentMouseType();
				if (!saveToFile(sctx, path)) logLine(1, "sky: autosave failed");
			}
		}
		if (OtrSkyPort::takeSkipLine()) mouse->logicClick();
		applyInput(mouse);
		mouse->mouseEngine();
		logic->engine();
		screen->processSequence();
		screen->recreate();
		screen->spriteEngine();
		screen->flip();
		g_system->updateScreen();

		if (OtrSkyPort::fastMode()) {
			sleepMs(10);
			delayCount = nowMs();
			continue;
		}
		delayCount += sv->gameSpeed;
		int needDelay = (int)(delayCount - nowMs());
		if (needDelay < 0 || needDelay > (int)sv->gameSpeed) {
			needDelay = 0;
			delayCount = nowMs();
		}
		sleepMs(needDelay > 0 ? (uint32_t)needDelay : 1);
	}

	saveDone();
	// Mirrors ~SkyEngine(); the Control object is never created.
	delete logic;
	delete sound;
	delete music;
	delete text;
	delete mouse;
	delete screen;
	delete disk;
	delete compact;
	for (int i = 0; i < 300; i++) {
		if (SkyEngine::_itemList[i])
			free(SkyEngine::_itemList[i]);
		SkyEngine::_itemList[i] = nullptr;
	}
	delete SkyEngine::_systemVars;
	SkyEngine::_systemVars = nullptr;
	g_system = nullptr; // OSystem's destructor is protected; the small shim object is leaked per run
}

} // namespace OtrSkyPort
