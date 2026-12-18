// FLAC speech (monster.sof) for the SCUMM port. Each line is a few seconds long, so it is decoded to PCM in PSRAM on
// the engine thread; the audio callback then only reads memory and never touches the SD card.
#include <stdlib.h>
#include <string.h>

#include "common/scummsys.h"
#include "common/stream.h"
#include "audio/audiostream.h"
#include "audio/decoders/flac.h"
#include "audio/decoders/raw.h"

#include "esp_heap_caps.h"

#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_CRC
#define DRFLAC_MALLOC(sz) heap_caps_malloc((sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define DRFLAC_REALLOC(p, sz) heap_caps_realloc((p), (sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define DRFLAC_FREE(p) heap_caps_free(p)
#include "dr_flac.h"

namespace Audio {

SeekableAudioStream *makeFLACStream(Common::SeekableReadStream *stream, DisposeAfterUse::Flag disposeAfterUse)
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

    unsigned int channels = 0, rate = 0;
    drflac_uint64 frames = 0;
    drflac_int16 *pcm = drflac_open_memory_and_read_pcm_frames_s16(src, size, &channels, &rate, &frames, nullptr);
    heap_caps_free(src);
    if (!pcm || !frames || channels < 1 || channels > 2) {
        heap_caps_free(pcm);
        return nullptr;
    }

    // SkyRawStream frees the buffer with free(), which is valid for heap_caps allocations on ESP-IDF.
    byte flags = FLAG_16BITS;
#ifdef SCUMM_LITTLE_ENDIAN
    flags |= FLAG_LITTLE_ENDIAN;
#endif
    if (channels == 2) flags |= FLAG_STEREO;
    return makeRawStream((const byte *)pcm, (uint32)(frames * channels * 2), (int)rate, flags, DisposeAfterUse::YES);
}

} // namespace Audio
