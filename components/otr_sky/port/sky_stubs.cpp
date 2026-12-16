// Stubs for symbols the Sky objects reference but a headless run never reaches.
#include "common/scummsys.h"
#include "common/fs.h"
#include "common/textconsole.h"
#include "engines/engine.h"
#include "audio/audiostream.h"
#include "audio/timestamp.h"
#include "image/png.h"
#include "graphics/big5.h"
#include "graphics/font.h"
#include "sky/control.h"
#include "sky/sky.h"
#include "sky/debug.h"
#include "common/compression/deflate.h"
#include "sky_port.h"

Engine *g_engine = nullptr;
void Engine::quitGame() { OtrSkyPort::g_quit = true; }

namespace Common {
bool inflateZlib(byte *, unsigned long *, const byte *, unsigned long) { error("zlib not available"); return false; }
}

namespace Audio {
AudioStream *makeRawStream(const byte *, uint32, int, byte, DisposeAfterUse::Flag) { return nullptr; }
AudioStream *makeLoopingAudioStream(SeekableAudioStream *, Timestamp, Timestamp, uint) { return nullptr; }
}

namespace Image {
PNGDecoder::PNGDecoder() {}
PNGDecoder::~PNGDecoder() {}
bool PNGDecoder::loadStream(Common::SeekableReadStream &) { return false; }
void PNGDecoder::destroy() {}
}

namespace Graphics {
bool Big5Font::drawBig5Char(byte *, uint16, int, int, uint32, byte, byte, bool, int) const { return false; }
}

namespace Sky {
void Debug::logic(uint32) {}
void Debug::script(uint32, uint16 *) {}
void Debug::mcode(uint32, uint32, uint32, uint32) {}
// The control panel and save/load UI are not part of this port; the hotspots do nothing.
void Control::doControlPanel() {}
void Control::doHelpPanel() {}
void Control::doLoadSavePanel() {}
void Control::showGameQuitMsg() {}
void Control::restartGame() {}
}
