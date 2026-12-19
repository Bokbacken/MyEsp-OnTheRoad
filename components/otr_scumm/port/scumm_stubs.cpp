// Engine base class and the few ScummVM services the SCUMM engine references but a headless run does not use.
// g_engine and Engine::quitGame come from the Sky port (otr_sky/port/sky_stubs.cpp).
#include "common/scummsys.h"
#include "common/system.h"
#include "common/compression/unzip.h"
#include "graphics/hotspot_renderer.h"
#include "engines/engine.h"
#include "audio/audiostream.h"
#include "audio/musicplugin.h"
#include "audio/timestamp.h"
#include "image/bmp.h"
#include "scumm/scumm.h"
#include "scumm/resource.h"
#include "scumm/cdda.h"
#include "sky_port.h"

const char *g_otrTargetName = "loom";

Engine::Engine(OSystem *s) : _system(s), _mixer(s->getMixer()), _timer(s->getTimerManager()), _eventMan(s->getEventManager()),
	_saveFileMan(s->getSavefileManager()), _mainMenuDialog(nullptr), _targetName(g_otrTargetName), _showHotspots(false), _hotspotForceRedraw(false),
	_hotspotPrevCursorVisible(false), _metaEngine(nullptr), _pauseLevel(0), _pauseStartTime(0), _pauseScreenChangeID(0),
	_engineStartTime(0), _autosaveInterval(0), _lastAutosaveTime(0), _saveSlotToLoad(-1), _autoSaving(false), _debugger(nullptr) {}
Engine::~Engine() {}
bool Engine::shouldQuit() { return OtrSkyPort::g_quit; }
bool Engine::enhancementEnabled(int32) const { return false; }
uint32 Engine::getTotalPlayTime() const { return _system->getMillis() - _engineStartTime; }
void Engine::setTotalPlayTime(uint32 t) { _engineStartTime = _system->getMillis() - t; }
PauseToken Engine::pauseEngine() { return PauseToken(); }
PauseToken::~PauseToken() {}
void PauseToken::clear() {}
void PauseToken::operator=(PauseToken &&) {}
bool Engine::existExtractedCDAudioFiles(uint) { return false; }
bool Engine::isDataAndCDAudioReadFromSameCD() { return false; }
void Engine::warnMissingExtractedCDAudio() {}
void Engine::drawHotspots() {}
bool Engine::hotspotDirty() const { return false; }
void Engine::suspendHotspots() {}
void Engine::showHotspots(bool) {}
void Engine::errorString(const char *b, char *o, int n) { snprintf(o, n, "%s", b); }
void Engine::pauseEngineIntern(bool) {}
void Engine::getHotspotPositions(Common::Array<Graphics::HotspotInfo> &) {}
Graphics::HotspotRenderer *Engine::createHotspotRenderer() { return nullptr; }
HotspotKeyMode Engine::effectiveHotspotKeyMode() const { return kHotspotKeyModeToggle; }
Common::Error Engine::loadGameState(int) { return Common::kReadingFailed; }
Common::Error Engine::saveGameState(int, const Common::String &, bool) { return Common::kWritingFailed; }
void Engine::flipMute() {}
Common::Error Engine::loadGameStream(Common::SeekableReadStream *) { return Common::kReadingFailed; }
Common::Error Engine::saveGameStream(Common::WriteStream *, bool) { return Common::kWritingFailed; }

void GUIErrorMessage(const Common::String &m, const char *) { OtrSkyPort::logLine(2, m.c_str()); }
void initGraphics(int w, int h) { g_system->initSize(w, h); }
const char *gScummVMVersion = "otr";

const PluginList &MusicManager::getPlugins() const { static PluginList l; return l; }

namespace Audio {
Timestamp convertTimeToStreamPos(const Timestamp &, int, bool) { return Timestamp(); }
AudioStream *makeLimitingAudioStream(AudioStream *, const Timestamp &, DisposeAfterUse::Flag) { return nullptr; }
QueuingAudioStream *makeQueuingAudioStream(int, bool) { return nullptr; }
AudioStream *makeSilentAudioStream(int, bool) { return nullptr; }
SeekableAudioStream *makeRawStream(Common::SeekableReadStream *, int, byte, DisposeAfterUse::Flag) { return nullptr; }
}

namespace Common {
Archive *makeZipArchive(SeekableReadStream *, bool) { return nullptr; }
}

namespace Image {
bool writeBMP(Common::WriteStream &, const Graphics::Surface &, const byte *, uint) { return false; }
}

namespace Scumm {
Audio::SeekableAudioStream *makeCDDAStream(const Common::String &, DisposeAfterUse::Flag) { return nullptr; }

Common::Path ScummEngine::generateFilename(const int room) const {
	const int diskNumber = (room > 0) ? _res->_types[rtRoom][room]._roomno : 0;
	Common::String result;
	if (_game.version == 4) {
		if (room == 0 || room >= 900)
			result = Common::String::format("%03d.lfl", room);
		else
			result = Common::String::format("disk%02d.lec", diskNumber);
	} else {
		switch (_filenamePattern.genMethod) {
		case kGenDiskNum:
		case kGenDiskNumSteam:
			result = Common::String::format(_filenamePattern.pattern, diskNumber);
			break;
		case kGenRoomNum:
		case kGenRoomNumSteam:
			result = Common::String::format(_filenamePattern.pattern, room);
			break;
		case kGenUnchanged:
			result = _filenamePattern.pattern;
			break;
		default:
			error("generateFilename: Unsupported genMethod");
		}
	}
	return Common::Path(result, Common::Path::kNoSeparator);
}

bool ScummEngine::hasFeature(Engine::EngineFeature) const { return false; }
}
