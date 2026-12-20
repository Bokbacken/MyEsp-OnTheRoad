#ifndef ENGINES_ADVANCED_DETECTOR_H
#define ENGINES_ADVANCED_DETECTOR_H

#include "common/gui_options.h"
#include "common/language.h"
#include "common/platform.h"
#include "common/str.h"

// Reduced to what the SCI engine reads from its game description.
enum ADGameFlags {
	ADGF_NO_FLAGS = 0,
	ADGF_DEMO = (1u << 6),
	ADGF_CD = (1u << 10),
	ADGF_ADDENGLISH = (1u << 15)
};

struct ADGameDescription {
	const char *gameId;
	const char *extra;
	Common::Language language;
	Common::Platform platform;
	uint32 flags;
};

#endif