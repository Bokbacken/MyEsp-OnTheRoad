#pragma once
#include <stdint.h>

namespace Sky {
class Logic;
class SkyCompact;
class Disk;
class Sound;
class MusicBase;
class Text;
class Mouse;
class Screen;
struct SystemVars;
}

namespace OtrSkyPort {

struct SaveCtx {
	Sky::Logic *logic;
	Sky::SkyCompact *compact;
	Sky::Disk *disk;
	Sky::Sound *sound;
	Sky::MusicBase *music;
	Sky::Text *text;
	Sky::Mouse *mouse;
	Sky::Screen *screen;
	Sky::SystemVars *sv;
	uint32_t savedCharSet;
	uint16_t savedMouse;
};

void saveInit();
void saveDone();
bool saveAllowed();
bool saveToFile(SaveCtx &c, const char *path);
bool loadFromFile(SaveCtx &c, const char *path);
bool newGame(SaveCtx &c);

}  // namespace OtrSkyPort
