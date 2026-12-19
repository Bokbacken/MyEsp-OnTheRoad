// MP3 speech (monster.so3) for the SCUMM port. Each line is a few seconds long, so it is decoded to PCM in PSRAM on
// the engine thread; the audio callback then only reads memory and never touches the SD card.
#include <stdlib.h>
#include <string.h>

#include "common/scummsys.h"
#include "common/stream.h"
#include "audio/audiostream.h"
#include "audio/decoders/mp3.h"
#include "audio/decoders/raw.h"

#include "esp_heap_caps.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DRMP3_MALLOC(sz) heap_caps_malloc((sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define DRMP3_REALLOC(p, sz) heap_caps_realloc((p), (sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define DRMP3_FREE(p) heap_caps_free(p)
#include "dr_mp3.h"

namespace Audio {

SeekableAudioStream *makeMP3Stream(Common::SeekableReadStream *stream, DisposeAfterUse::Flag disposeAfterUse)
{
    if (!stream) return nullptr;
    const uint32 size = (uint32)stream->size();
    byte *src = size ? (byte *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
    uint32 got = 0;
    if (src) {
        stream->seek(0);
        got = stream->read(src, size);
    }
    if (disposeAfterUse == DisposeAfterUse::YES) delete stream;
    if (!src || got != size) {
        heap_caps_free(src);
        return nullptr;
    }

    drmp3_config cfg;
    drmp3_uint64 frames = 0;
    drmp3_int16 *pcm = drmp3_open_memory_and_read_pcm_frames_s16(src, size, &cfg, &frames, nullptr);
    heap_caps_free(src);
    if (!pcm || !frames || cfg.channels < 1 || cfg.channels > 2) {
        heap_caps_free(pcm);
        return nullptr;
    }

    byte flags = FLAG_16BITS;
#ifdef SCUMM_LITTLE_ENDIAN
    flags |= FLAG_LITTLE_ENDIAN;
#endif
    if (cfg.channels == 2) flags |= FLAG_STEREO;
    return makeRawStream((const byte *)pcm, (uint32)(frames * cfg.channels * 2), (int)cfg.sampleRate, flags, DisposeAfterUse::YES);
}

} // namespace Audio
