// AgiBase members that upstream keeps in metaengine.cpp (plugin registration, game options), without the plugin layer.
#include "common/config-manager.h"
#include "common/textconsole.h"

#include "agi/agi.h"
#include "agi/detection.h"

namespace Agi {

uint32 AgiBase::getGameID() const {
	return _gameDescription->gameID;
}

uint32 AgiBase::getFeatures() const {
	return _gameFeatures;
}

Common::Platform AgiBase::getPlatform() const {
	return _gameDescription->desc.platform;
}

Common::Language AgiBase::getLanguage() const {
	return _gameDescription->desc.language;
}

bool AgiBase::isLanguageRTL() const {
	return false;
}

uint16 AgiBase::getVersion() const {
	return _gameVersion;
}

uint16 AgiBase::getGameType() const {
	return _gameDescription->gameType;
}

const char *AgiBase::getGameMD5() const {
	return _gameDescription->desc.filesDescriptions ? _gameDescription->desc.filesDescriptions[0].md5 : "";
}

void AgiBase::initFeatures() {
	_gameFeatures = _gameDescription->features;
}

void AgiBase::initVersion() {
	_gameVersion = _gameDescription->version;
}

const char *AgiBase::getDiskName(uint16 id) {
	return "";
}

bool AgiBase::hasFeature(EngineFeature f) const {
	return false;
}

bool AgiBase::canLoadGameStateCurrently(Common::U32String *msg) {
	if (getFlag(VM_FLAG_MENUS_ACCESSIBLE) && !_noSaveLoadAllowed && !cycleInnerLoopIsActive())
		return true;
	return false;
}

bool AgiBase::canSaveGameStateCurrently(Common::U32String *msg) {
	if (getGameID() == GID_BC)
		return true;
	if (getFlag(VM_FLAG_MENUS_ACCESSIBLE) && !_noSaveLoadAllowed && !cycleInnerLoopIsActive() && promptIsEnabled())
		return true;
	return false;
}

} // End of namespace Agi
