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
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DRMP3_MALLOC(sz) heap_caps_malloc((sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define DRMP3_REALLOC(p, sz) heap_caps_realloc((p), (sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define DRMP3_FREE(p) heap_caps_free(p)
#include "dr_mp3.h"

// dr_mp3 needs about 32 KB of stack; the engine task only has 20 KB, so decoding runs in a short-lived task with a PSRAM stack.
namespace {
struct DecodeJob {
    const byte *src;
    uint32 size;
    drmp3_config cfg;
    drmp3_uint64 frames;
    drmp3_int16 *pcm;
    SemaphoreHandle_t done;
};

void decodeTask(void *arg)
{
    DecodeJob *j = (DecodeJob *)arg;
    j->pcm = drmp3_open_memory_and_read_pcm_frames_s16(j->src, j->size, &j->cfg, &j->frames, nullptr);
    xSemaphoreGive(j->done);
    vTaskDelete(nullptr);
}
}  // namespace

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

    DecodeJob job = {src, size, {}, 0, nullptr, xSemaphoreCreateBinary()};
    if (!job.done || xTaskCreateWithCaps(decodeTask, "mp3dec", 65536, &job, 3, nullptr, MALLOC_CAP_SPIRAM) != pdPASS) {
        if (job.done) vSemaphoreDelete(job.done);
        heap_caps_free(src);
        return nullptr;
    }
    xSemaphoreTake(job.done, portMAX_DELAY);
    vSemaphoreDelete(job.done);
    heap_caps_free(src);
    drmp3_config cfg = job.cfg;
    drmp3_uint64 frames = job.frames;
    drmp3_int16 *pcm = job.pcm;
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
