// stdio-backed SaveFileManager for the SCUMM port: saves are plain files in the Sky port's save directory.
#include "common/scummsys.h"
#include "common/savefile.h"
#include "common/memstream.h"
#include "common/str-array.h"
#include "sky_port.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace Common {

OutSaveFile::OutSaveFile(WriteStream *w) : _wrapped(w) {}
OutSaveFile::~OutSaveFile() { delete _wrapped; }
bool OutSaveFile::err() const { return _wrapped->err(); }
void OutSaveFile::clearErr() { _wrapped->clearErr(); }
void OutSaveFile::finalize() { _wrapped->finalize(); }
bool OutSaveFile::flush() { return _wrapped->flush(); }
uint32 OutSaveFile::write(const void *dataPtr, uint32 dataSize) { return _wrapped->write(dataPtr, dataSize); }
int64 OutSaveFile::pos() const { return _wrapped->pos(); }
bool OutSaveFile::seek(int64 offset, int whence) { return static_cast<SeekableWriteStream *>(_wrapped)->seek(offset, whence); }
int64 OutSaveFile::size() const { return static_cast<SeekableWriteStream *>(_wrapped)->size(); }

String SaveFileManager::popErrorDesc() {
	String s = _errorDesc;
	clearError();
	return s;
}

bool SaveFileManager::renameSavefile(const String &, const String &, bool) { return false; }
bool SaveFileManager::copySavefile(const String &, const String &, bool) { return false; }

} // namespace Common

namespace {

// Buffers the whole save in memory and writes it to disk (tmp file, then rename) on finalize.
class FileOut : public Common::SeekableWriteStream {
public:
	FileOut(const Common::String &path) : _path(path), _mem(DisposeAfterUse::YES), _done(false), _err(false) {}
	~FileOut() override { finalize(); }

	uint32 write(const void *p, uint32 n) override { return _done ? 0 : _mem.write(p, n); }
	int64 pos() const override { return _mem.pos(); }
	int64 size() const override { return _mem.size(); }
	bool seek(int64 o, int w) override { return _mem.seek(o, w); }
	bool err() const override { return _err; }
	void clearErr() override { _err = false; }
	bool flush() override { return true; }
	void finalize() override {
		if (_done) return;
		_done = true;
		const Common::String tmp = _path + ".tmp";
		FILE *f = fopen(tmp.c_str(), "wb");
		if (!f) { _err = true; return; }
		const size_t n = (size_t)_mem.size();
		const bool ok = n == 0 || fwrite(_mem.getData(), 1, n, f) == n;
		const bool closed = fclose(f) == 0;
		if (!ok || !closed) { remove(tmp.c_str()); _err = true; return; }
		remove(_path.c_str());
		if (rename(tmp.c_str(), _path.c_str()) != 0) { remove(tmp.c_str()); _err = true; }
	}

private:
	Common::String _path;
	Common::MemoryWriteStreamDynamic _mem;
	bool _done, _err;
};

bool globMatch(const char *pat, const char *s) {
	for (; *pat; pat++, s++) {
		if (*pat == '*') {
			while (pat[1] == '*') pat++;
			if (!pat[1]) return true;
			for (; *s; s++)
				if (globMatch(pat + 1, s)) return true;
			return false;
		}
		if (!*s) return false;
		if (*pat != '?' && tolower((unsigned char)*pat) != tolower((unsigned char)*s)) return false;
	}
	return !*s;
}

class StdioSaves : public Common::SaveFileManager {
public:
	Common::String full(const Common::String &name) const {
		return Common::String(OtrSkyPort::saveDir()) + "/" + name;
	}

	Common::OutSaveFile *openForSaving(const Common::String &name, bool) override {
		if (!*OtrSkyPort::saveDir()) return nullptr;
		return new Common::OutSaveFile(new FileOut(full(name)));
	}

	Common::InSaveFile *openForLoading(const Common::String &name) override { return openRawFile(name); }

	Common::InSaveFile *openRawFile(const Common::String &name) override {
		FILE *f = fopen(full(name).c_str(), "rb");
		if (!f) return nullptr;
		fseek(f, 0, SEEK_END);
		const long n = ftell(f);
		fseek(f, 0, SEEK_SET);
		if (n <= 0) { fclose(f); return nullptr; }
		byte *buf = (byte *)malloc((size_t)n);
		if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return nullptr; }
		fclose(f);
		return new Common::MemoryReadStream(buf, (uint32)n, DisposeAfterUse::YES);
	}

	bool removeSavefile(const Common::String &name) override { return remove(full(name).c_str()) == 0; }

	Common::StringArray listSavefiles(const Common::String &pattern) override {
		Common::StringArray out;
		DIR *d = opendir(OtrSkyPort::saveDir());
		if (!d) return out;
		while (struct dirent *e = readdir(d))
			if (globMatch(pattern.c_str(), e->d_name)) out.push_back(e->d_name);
		closedir(d);
		return out;
	}

	void updateSavefilesList(Common::StringArray &) override {}
	bool exists(const Common::String &name) override {
		FILE *f = fopen(full(name).c_str(), "rb");
		if (f) fclose(f);
		return f != nullptr;
	}
};

} // namespace

Common::SaveFileManager *otrScummSaves() {
	static StdioSaves s;
	return &s;
}
