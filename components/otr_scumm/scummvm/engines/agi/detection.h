/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef AGI_DETECTION_H
#define AGI_DETECTION_H

#include "common/language.h"
#include "common/platform.h"

namespace Agi {

struct AGIFileDesc {
	const char *fileName;
	uint16 fileType;
	const char *md5;
	int64 fileSize;
};

struct AGIGameDescription {
	struct {
		const char *gameId;
		const char *extra;
		const AGIFileDesc *filesDescriptions;
		Common::Language language;
		Common::Platform platform;
		uint32 flags;
	} desc;

	int gameID;
	int gameType;
	uint32 features;
	uint16 version;
};

} // End of namespace Agi

#endif // AGI_DETECTION_H
