#include "audio.h"
#include <string.h>
#include <math.h>
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "lib/minimp3/minimp3.h"

#define BUF 4096

typedef struct {
    AudioSink sink;
    void* ctx;
    const volatile uint8_t* speed;
    uint32_t phase, count;
    int32_t sum;
    uint32_t tuned;
    float b0, a1, a2, z1, z2;
} Resampler;

static bool push(Resampler* r, int32_t s, uint32_t rate) {
    rate = rate * *r->speed / 100;
    if(rate > 8000) {
        if(r->tuned != rate) {
            float w = 6.2831853f * 3400.0f / rate;
            float alpha = sinf(w) * 0.7071f;
            float a0 = 1.0f + alpha;
            r->b0 = (1.0f - cosf(w)) / 2.0f / a0;
            r->a1 = -2.0f * cosf(w) / a0;
            r->a2 = (1.0f - alpha) / a0;
            r->tuned = rate;
        }
        float x = s;
        float y = r->b0 * x + r->z1;
        r->z1 = 2.0f * r->b0 * x - r->a1 * y + r->z2;
        r->z2 = r->b0 * x - r->a2 * y;
        s = CLAMP(y, 32767.0f, -32767.0f);
    }
    r->sum += s;
    r->count++;
    r->phase += 8000;
    if(r->phase < rate) return true;
    int16_t out = r->sum / (int32_t)r->count;
    r->sum = r->count = 0;
    while(r->phase >= rate) {
        r->phase -= rate;
        if(!r->sink(r->ctx, out)) return false;
    }
    return true;
}

static bool has_ext(const char* path, const char* ext) {
    size_t n = strlen(path);
    return n > 4 && !strcasecmp(path + n - 4, ext);
}

bool audio_supported(const char* path) {
    return has_ext(path, ".wav") || has_ext(path, ".mp3");
}

static uint32_t le(const uint8_t* p, int n) {
    uint32_t v = 0;
    while(n--) v = (v << 8) | p[n];
    return v;
}

static const char* wav(File* f, uint8_t* buf, Resampler* r, volatile uint8_t* progress) {
    uint32_t rate = 0, ch = 0, bits = 0, size = 0;
    if(storage_file_read(f, buf, 12) != 12 || memcmp(buf, "RIFF", 4) || memcmp(buf + 8, "WAVE", 4))
        return "Corrupted WAV";
    while(storage_file_read(f, buf, 8) == 8) {
        size = le(buf + 4, 4);
        if(!memcmp(buf, "data", 4)) break;
        uint32_t skip = size + (size & 1);
        if(!memcmp(buf, "fmt ", 4) && size >= 16) {
            if(storage_file_read(f, buf, 16) != 16) return "Corrupted WAV";
            if(le(buf, 2) != 1) return "WAV must be PCM";
            ch = le(buf + 2, 2);
            rate = le(buf + 4, 4);
            bits = le(buf + 14, 2);
            skip -= 16;
        }
        if(!storage_file_seek(f, skip, false)) return "Corrupted WAV";
        size = 0;
    }
    if(!size || ch < 1 || ch > 2 || (bits != 8 && bits != 16) || rate < 8000 || rate > 48000)
        return "Unsupported WAV";
    uint32_t frame = ch * bits / 8, done = 0;
    while(done < size) {
        size_t want = MIN((size_t)(size - done), (size_t)BUF);
        size_t got = storage_file_read(f, buf, want);
        got -= got % frame;
        if(!got) break;
        for(size_t i = 0; i < got; i += frame) {
            int32_t s = 0;
            for(uint32_t c = 0; c < ch; c++) {
                const uint8_t* p = buf + i + c * bits / 8;
                s += bits == 8 ? (p[0] - 128) * 256 : (int16_t)le(p, 2);
            }
            if(!push(r, s / (int32_t)ch, rate)) return NULL;
        }
        done += got;
        *progress = (uint64_t)done * 100 / size;
    }
    return done ? NULL : "Empty WAV";
}

static const char* mp3(File* f, uint8_t* buf, Resampler* r, volatile uint8_t* progress) {
    uint64_t total = storage_file_size(f);

    uint32_t start = 0;
    if(storage_file_read(f, buf, 10) == 10 && !memcmp(buf, "ID3", 3))
        start = 10 + ((buf[6] & 127) << 21 | (buf[7] & 127) << 14 | (buf[8] & 127) << 7 |
                      (buf[9] & 127));
    if(!storage_file_seek(f, start, true)) return "Corrupted MP3";
    mp3dec_t* dec = malloc(sizeof(mp3dec_t));
    mp3d_sample_t* pcm = malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(mp3d_sample_t));
    mp3dec_init(dec);
    size_t have = 0;
    bool any = false;
    while(true) {
        have += storage_file_read(f, buf + have, BUF - have);
        if(!have) break;
        mp3dec_frame_info_t info = {0};
        int n = mp3dec_decode_frame(dec, buf, have, pcm, &info);
        if(!info.frame_bytes) break;
        for(int i = 0; i < n; i++) {
            int32_t s = info.channels == 2 ? (pcm[2 * i] + pcm[2 * i + 1]) / 2 : pcm[i];
            any = true;
            if(!push(r, s, info.hz)) goto out;
        }
        have -= info.frame_bytes;
        memmove(buf, buf + info.frame_bytes, have);
        if(total) *progress = storage_file_tell(f) * 100 / total;
    }
out:
    free(pcm);
    free(dec);
    return any ? NULL : "Corrupted MP3";
}

const char* audio_run(const char* path, AudioSink sink, void* ctx, volatile uint8_t* progress,
    const volatile uint8_t* speed) {
    if(!audio_supported(path)) return "Unsupported format";
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    uint8_t* buf = malloc(BUF);
    Resampler r = {.sink = sink, .ctx = ctx, .speed = speed};
    const char* err = "Cannot open file";
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING))
        err = has_ext(path, ".wav") ? wav(f, buf, &r, progress) : mp3(f, buf, &r, progress);
    free(buf);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return err;
}
