// Definitions for the parts of the vendored SCI engine that are left out of the on-device port: debugger hooks,
// script patches, text-to-speech, Mac/Japanese/Korean/PC-98 support, digital audio decoders and the engine's
// metaengine-side members. SCI0/SCI1 games without these features run unchanged.
#include "common/scummsys.h"
#include "common/str.h"
#include "common/stream.h"
#include "audio/audiostream.h"
#include "audio/decoders/raw.h"
#include "audio/decoders/aiff.h"
#include "audio/decoders/mac_snd.h"

#include "sci/sci.h"
#include "sci/util.h"
#include "sci/engine/features.h"
#include "sci/engine/guest_additions.h"
#include "sci/engine/state.h"
#include "sci/engine/savegame.h"
#include "sci/engine/kernel.h"
#include "sci/engine/object.h"
#include "sci/engine/script.h"
#include "sci/engine/seg_manager.h"
#include "sci/engine/selector.h"
#include "sci/engine/workarounds.h"
#include "sci/engine/script_patches.h"
#include "sci/engine/scriptdebug.h"
#include "sci/engine/tts.h"
#include "sci/graphics/maciconbar.h"
#include "sci/graphics/macfont.h"
#include "sci/sound/drivers/mididriver.h"
#include "sci/graphics/drivers/gfxdriver.h"
#include "engines/util.h"
#include "common/system.h"

void initGraphics(int w, int h, const Graphics::PixelFormat *) { g_system->initSize(w, h); }
void initGraphics(int w, int h, const Common::List<Graphics::PixelFormat> &) { g_system->initSize(w, h); }

namespace Audio {

RewindableAudioStream *makeAIFFStream(Common::SeekableReadStream *, DisposeAfterUse::Flag) { return nullptr; }
SeekableAudioStream *makeMacSndStream(Common::SeekableReadStream *, DisposeAfterUse::Flag) { return nullptr; }

} // namespace Audio

namespace Sci {

int g_debug_sleeptime_factor = 1;
int g_debug_simulated_key = 0;
bool g_debug_track_mouse_clicks = false;

void debugSelectorCall(reg_t, Selector, int, StackPtr, ObjVarRef &, reg_t, SegManager *, SelectorType) {}
void debugPropertyAccess(Object *, reg_t, unsigned int, Selector, reg_t, reg_t, SegManager *, BreakpointType) {}
void logKernelCall(const KernelFunction *, const KernelSubFunction *, EngineState *, int, reg_t *, reg_t) {}
void logExportCall(uint16, uint16, EngineState *, int, reg_t *) {}
bool printObject(reg_t) { return false; }

reg_t kShowMovie(EngineState *, int, reg_t *) { return NULL_REG; }

SciTTS::SciTTS() : _ttsMan(nullptr) {}
void SciTTS::button(const Common::String &) {}
void SciTTS::text(const Common::String &) {}
void SciTTS::stop() {}
void SciTTS::setMessage(const Common::String &) {}

ScriptPatcher::ScriptPatcher() : _selectorIdTable(nullptr), _runtimeTable(nullptr), _isMacSci11(false) {}
ScriptPatcher::~ScriptPatcher() {}
void ScriptPatcher::calculateMagicDWordAndVerify(const char *, const uint16 *, bool, uint32 &magic, int &offset) { magic = 0; offset = 0; }
void ScriptPatcher::processScript(uint16, SciSpan<byte>) {}
bool ScriptPatcher::verifySignature(uint32, const uint16 *, const char *, const SciSpan<const byte> &) { return false; }
int32 ScriptPatcher::findSignature(uint32, int, const uint16 *, const char *, const SciSpan<const byte> &) { return -1; }

GuestAdditions::GuestAdditions(EngineState *state, GameFeatures *features, Kernel *kernel)
	: _state(state), _features(features), _kernel(kernel), _segMan(nullptr) {}
void GuestAdditions::syncSoundSettingsFromScummVM() const {}
void GuestAdditions::syncAudioOptionsFromScummVM() const {}
void GuestAdditions::reset() {}
void GuestAdditions::sciEngineRunGameHook() {}
void GuestAdditions::writeVarHook(const int, const int, const reg_t) {}
bool GuestAdditions::kDoSoundMasterVolumeHook(const int) const { return false; }
bool GuestAdditions::kGetEventHook() const { return false; }
bool GuestAdditions::kWaitHook() const { return false; }
void GuestAdditions::patchGameSaveRestore() const {}

GfxMacFontManager::GfxMacFontManager(Common::MacResManager *) : _usesSystemFonts(false), _macFontManager(nullptr), _defaultFont(nullptr) {}
GfxMacFontManager::~GfxMacFontManager() {}
bool GfxMacFontManager::hasFonts() { return false; }
bool GfxMacFontManager::usesSystemFonts() { return false; }
const Graphics::Font *GfxMacFontManager::getSmallFont(GuiResourceId) { return nullptr; }
const Graphics::Font *GfxMacFontManager::getLargeFont(GuiResourceId) { return nullptr; }

GfxMacIconBar::GfxMacIconBar(ResourceManager *r, EventManager *e, SegManager *s, GfxScreen *sc, GfxPalette *p)
	: _resMan(r), _eventMan(e), _segMan(s), _screen(sc), _palette(p), _inventoryIndex(0), _inventoryIcon(nullptr),
	  _allDisabled(false), _isUpscaled(false) {}
GfxMacIconBar::~GfxMacIconBar() {}
void GfxMacIconBar::initIcons(uint16, reg_t *) {}
void GfxMacIconBar::drawIcons() {}
void GfxMacIconBar::setIconEnabled(int16, bool) {}
void GfxMacIconBar::setInventoryIcon(int16) {}
bool GfxMacIconBar::handleEvents(SciEvent, reg_t &) { return false; }

MidiPlayer *MidiPlayer_AmigaMac0_create(SciVersion, Common::Platform) { return nullptr; }
MidiPlayer *MidiPlayer_AmigaMac1_create(SciVersion, Common::Platform) { return nullptr; }
MidiPlayer *MidiPlayer_PC9801_create(SciVersion) { return nullptr; }
MidiPlayer *MidiPlayer_Fb01_create(SciVersion) { return nullptr; }
MidiPlayer *MidiPlayer_CMS_create(SciVersion) { return nullptr; }
MidiPlayer *MidiPlayer_FMTowns_create(SciVersion) { return nullptr; }
MidiPlayer *MidiPlayer_Casio_create(SciVersion, MusicType) { return nullptr; }
MidiPlayer *MidiPlayer_Midi_create(SciVersion) { return nullptr; }

GfxDriver *PC98Gfx16ColorsDriver_create(int, ...) { return nullptr; }
GfxDriver *SCI0_PC98Gfx8ColorsDriver_create(int, ...) { return nullptr; }
GfxDriver *SCI1_PC98Gfx8ColorsDriver_create(int, ...) { return nullptr; }
bool SCI0_PC98Gfx8ColorsDriver_validateMode(Common::Platform) { return false; }
bool SCI1_PC98Gfx8ColorsDriver_validateMode(Common::Platform) { return false; }

// Metaengine-side members. The UI menu saves and loads directly from the engine loop (slots 1..99, file name.NNN);
// the game's own save screens (kSaveGame/kRestoreGame) use the same files.
bool SciEngine::hasFeature(EngineFeature) const { return false; }
Common::Error SciEngine::loadGameState(int slot) {
	return gamestate_restore(_gamestate, slot) ? Common::kNoError : Common::kReadingFailed;
}
Common::Error SciEngine::saveGameState(int slot, const Common::String &desc, bool) {
	return gamestate_save(_gamestate, slot, desc, "") ? Common::kNoError : Common::kWritingFailed;
}
bool SciEngine::canLoadGameStateCurrently(Common::U32String *) {
	return _gamestate && _gamestate->executionStackBase == 0 && _gamestate->abortScriptProcessing == kAbortNone;
}
bool SciEngine::canSaveGameStateCurrently(Common::U32String *) {
	return _gamestate && _gamestate->executionStackBase == 0 && _gamestate->abortScriptProcessing == kAbortNone;
}
void SciEngine::scriptDebug() {}
bool SciEngine::checkExportBreakpoint(uint16, uint16) { return false; }
bool SciEngine::checkAddressBreakpoint(const reg_t &) { return false; }
bool SciEngine::checkKernelBreakpoint(const Common::String &) { return false; }

} // namespace Sci
