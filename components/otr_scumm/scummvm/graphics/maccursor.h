#ifndef GRAPHICS_MACCURSOR_H
#define GRAPHICS_MACCURSOR_H

#include "common/stream.h"
#include "graphics/cursor.h"

namespace Graphics {

// Mac cursors are not supported on this port; readFromStream always fails.
class MacCursor : public Cursor {
public:
	MacCursor() {}
	bool readFromStream(Common::SeekableReadStream &stream, bool forceMonochrome = false, byte monochromeInvertedPixelColor = 0xff, bool forceInvertedColors = false) { return false; }
	uint16 getWidth() const override { return 0; }
	uint16 getHeight() const override { return 0; }
	uint16 getHotspotX() const override { return 0; }
	uint16 getHotspotY() const override { return 0; }
	byte getKeyColor() const override { return 0; }
	const byte *getSurface() const override { return nullptr; }
	const byte *getPalette() const override { return nullptr; }
	byte getPaletteStartIndex() const override { return 0; }
	uint16 getPaletteCount() const override { return 0; }
};

}

#endif