#ifndef GUI_SAVELOAD_H
#define GUI_SAVELOAD_H

#include "common/str.h"
#include "common/ustr.h"

namespace GUI {

// The console has no native chooser; the game's own save/restore screens are used instead.
class SaveLoadChooser {
public:
	SaveLoadChooser(bool saveMode) {}
	int runModalWithCurrentTarget() { return -1; }
	const Common::U32String &getResultString() const { return _result; }
	Common::String createDefaultSaveDescription(int slot) const { return Common::String(); }
private:
	Common::U32String _result;
};

}

#endif