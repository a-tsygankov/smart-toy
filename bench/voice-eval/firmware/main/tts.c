// On-device English TTS: dizione phonemizer + tiny-voca int8 neural voice (F2, female, 24 kHz).
// Both read their data in place from memory-mapped flash partitions (`tvoca`, `phonemizer`).
#include "tts.h"

#include <stdio.h>
#include <string.h>
#include "audio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "phon.h"
#include "rec.h"
#include "tv.h"
#include "tv_kernels.h"

static const char *TAG = "tts";

#define VOICE_F2 0                            // tiny-voca voices: 0 = F2 (female), 1 = M2 (male)
#define MAX_IDS 512
#define CHUNK_CHARS 80                        // ~5 s chunks: split long replies at commas / spaces
#define RING_SAMPLES (AUDIO_SPK_RATE * 6)
#define LEAD_SAMPLES (AUDIO_SPK_RATE / 4)     // start playback once 250 ms are buffered

static tv_model s_model;
static bool s_model_ok, s_phon_ok, s_prof;

void tts_set_profile(bool on) { s_prof = on; }

static const void *map_partition(const char *label, size_t *size)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, label);
    if (!p) { ESP_LOGE(TAG, "no '%s' partition", label); return NULL; }
    const void *ptr;
    esp_partition_mmap_handle_t h;
    if (esp_partition_mmap(p, 0, p->size, ESP_PARTITION_MMAP_DATA, &ptr, &h) != ESP_OK) {
        ESP_LOGE(TAG, "mmap of '%s' failed", label);
        return NULL;
    }
    *size = p->size;
    return ptr;
}

// Frames that fit in free PSRAM (tiny-voca firmware's rule): ~2.9 KB per frame at the peak plus fixed buffers;
// the largest single buffer is about T x 800 bytes. One frame = 256 samples at 24 kHz (10.7 ms).
static int frame_budget(void)
{
    long total = (long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM) - 1200 * 1024;
    long largest = (long)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) - 64 * 1024;
    long frames = total / 2900;
    if (largest / 800 < frames) frames = largest / 800;
    if (frames > 3000) frames = 3000;
    return frames > 0 ? (int)frames : 0;
}

// ---------------------------------------------------------------- engine state
typedef enum { SINK_RING, SINK_BUF } sink_kind_t;
typedef struct {
    sink_kind_t kind;
    int16_t *buf;
    int cap, n;
    int64_t samples;
} sink_t;

static StreamBufferHandle_t s_ring;
static TaskHandle_t s_synth_task, s_play_task;
static SemaphoreHandle_t s_engine;            // one synthesis at a time (speak vs self-test render)
static volatile bool s_cancel, s_busy, s_synth_done, s_play_started;
static volatile int s_underruns;
static volatile int64_t s_t_request, s_t_first_audio;
static char s_text[1024];
static tts_done_cb s_done;
static tts_result_t s_res;
static int32_t s_ids[MAX_IDS], s_stress[MAX_IDS];
static char s_rec_path[48];
static rec_wav_t *s_wav;  // tee of the spoken audio (synth task only)

void tts_set_record(const char *path) { strlcpy(s_rec_path, path ? path : "", sizeof(s_rec_path)); }

// tv_options.on_audio: float PCM at 24 kHz. A cancelled reply is dropped here (the engine finishes its chunk).
static void on_audio(void *user, const float *pcm, int n)
{
    sink_t *k = (sink_t *)user;
    int16_t tmp[256];
    for (int o = 0; o < n; o += 256) {
        const int m = n - o < 256 ? n - o : 256;
        for (int i = 0; i < m; i++) {
            float x = pcm[o + i];
            x = x > 0.99f ? 0.99f : (x < -0.99f ? -0.99f : x);
            tmp[i] = (int16_t)(x * 32767.f);
        }
        k->samples += m;
        if (s_cancel) continue;
        if (k->kind == SINK_BUF) {
            const int c = k->cap - k->n < m ? k->cap - k->n : m;
            if (c > 0) memcpy(k->buf + k->n, tmp, c * 2);
            k->n += c > 0 ? c : 0;
        } else {
            rec_wav_write(s_wav, tmp, m);
            size_t left = m * 2;
            const uint8_t *src = (const uint8_t *)tmp;
            while (left && !s_cancel) {
                size_t w = xStreamBufferSend(s_ring, src, left, pdMS_TO_TICKS(50));
                src += w;
                left -= w;
            }
            if (xStreamBufferBytesAvailable(s_ring) >= LEAD_SAMPLES * 2 && s_play_task) xTaskNotifyGive(s_play_task);
        }
    }
}

// Synthesize one chunk of text into the sink. Returns seconds of compute.
static float synth_chunk(const char *chunk, sink_t *sink, int seed)
{
    const int64_t t0 = esp_timer_get_time();
    const int nid = phon_text(chunk, s_ids, s_stress, MAX_IDS);
    const float g2p_ms = (esp_timer_get_time() - t0) / 1000.f;
    if (nid <= 0) {
        printf("TTS_CHUNK | phonemizer failed (%d): %s | \"%s\"\n", nid, phon_error(), chunk);
        return (esp_timer_get_time() - t0) / 1e6f;
    }
    const int budget = frame_budget();
    tv_options opt = {.speed = 1.0f, .seed = (uint32_t)seed, .max_frames = budget, .on_audio = on_audio, .audio_user = sink};
    tv_result r = {0};
    const int64_t s0 = sink->samples;
    tv_profile_reset();
    const int rc = tv_synthesize(&s_model, s_ids, s_stress, nid, VOICE_F2, &opt, &r);
    if (rc == 0) tv_free(r.durations);
    const float dt = (esp_timer_get_time() - t0) / 1e6f;
    const int64_t got = sink->samples - s0;
    printf("TTS_CHUNK | ids %d | g2p %.0f ms | frames %d (budget %d) | samples %lld (%.2f s) | compute %.2f s | RTF %.2f | sat %ld | rc %d | \"%s\"\n",
           nid, g2p_ms, r.n_frames, budget, (long long)got, got / (float)AUDIO_SPK_RATE, dt,
           got ? dt / (got / (float)AUDIO_SPK_RATE) : 0.f, r.qacc_saturations, rc, chunk);
    if (s_prof) tv_profile_report();
    return dt;
}

// Split at sentence ends, and at commas when a sentence is long.
static int next_chunk(const char *s, char *out, int cap)
{
    while (*s == ' ') s++;
    if (!*s) return 0;
    int i = 0, last_comma = -1;
    const char *start = s;
    for (; s[i] && i < cap - 1; i++) {
        const char c = s[i];
        if ((c == '.' || c == '!' || c == '?') && (s[i + 1] == ' ' || !s[i + 1])) { i++; break; }
        if (c == ',' || c == ';' || c == ':') last_comma = i;
        if (i >= CHUNK_CHARS) {
            if (last_comma > 10) { i = last_comma + 1; break; }
            if (c == ' ') break;
        }
    }
    memcpy(out, start, i);
    out[i] = 0;
    return i;  // caller advances past leading spaces + strlen(out)
}

static void synth_task(void *arg)
{
    (void)arg;
    static char chunk[256];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xSemaphoreTake(s_engine, portMAX_DELAY);
        sink_t sink = {.kind = SINK_RING};
        s_wav = s_rec_path[0] ? rec_wav_open(s_rec_path, AUDIO_SPK_RATE) : NULL;
        s_rec_path[0] = 0;
        float synth_s = 0;
        int chunks = 0;
        const char *p = s_text;
        while (!s_cancel && next_chunk(p, chunk, sizeof(chunk)) > 0) {
            const char *q = p;
            while (*q == ' ') q++;
            p = q + strlen(chunk);
            synth_s += synth_chunk(chunk, &sink, chunks);
            chunks++;
        }
        s_res.synth_s = synth_s;
        s_res.audio_s = sink.samples / (float)AUDIO_SPK_RATE;
        s_res.rtf = s_res.audio_s > 0 ? synth_s / s_res.audio_s : 0;
        s_res.chunks = chunks;
        rec_wav_close(s_wav);  // after the last chunk; costs a header rewrite, not audible time
        s_wav = NULL;
        s_synth_done = true;
        xSemaphoreGive(s_engine);
        xTaskNotifyGive(s_play_task);
    }
}

static void play_task(void *arg)
{
    (void)arg;
    static int16_t buf[512];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!s_busy || s_play_started) continue;
        // wait for the lead (or the end of a short reply)
        while (!s_cancel && !s_synth_done && xStreamBufferBytesAvailable(s_ring) < LEAD_SAMPLES * 2)
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        s_play_started = true;
        bool starved = false;
        while (!s_cancel) {
            size_t got = xStreamBufferReceive(s_ring, buf, sizeof(buf), pdMS_TO_TICKS(20));
            if (got) {
                if (!s_t_first_audio) s_t_first_audio = esp_timer_get_time();
                audio_spk_write(buf, (int)(got / 2));
                starved = false;
            } else if (s_synth_done) {
                break;
            } else if (!starved) {
                s_underruns++;
                starved = true;
            }
        }
        memset(buf, 0, sizeof(buf));
        if (!s_cancel) for (int i = 0; i < 4; i++) audio_spk_write(buf, 512);  // short tail of silence
        while (!s_synth_done) vTaskDelay(pdMS_TO_TICKS(5));  // a cancelled synthesis finishes its chunk silently
        audio_spk_stop();
        xStreamBufferReset(s_ring);
        s_res.first_audio_ms = s_t_first_audio ? (s_t_first_audio - s_t_request) / 1000.f : -1.f;
        s_res.underruns = s_underruns;
        s_res.cancelled = s_cancel;
        s_busy = false;
        if (s_done) s_done(&s_res);
    }
}

bool tts_reserve(void)
{
    // First thing at boot: the engine keeps ~100 KB of per-layer tables in internal SRAM (taken before the display
    // and codecs fragment it) and starts its second-core worker. The weights stay in mapped flash.
    size_t msize;
    const void *m = map_partition("tvoca", &msize);
    if (!m) return false;
    const size_t before = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    tv_kernels_init();
    const int64_t t0 = esp_timer_get_time();
    if (tv_model_init(&s_model, m, msize)) { ESP_LOGE(TAG, "model: %s", s_model.error); return false; }
    s_model_ok = true;
    ESP_LOGI(TAG, "tiny-voca model mapped (%u KB) and ready in %lld ms, %u KB internal SRAM", (unsigned)(msize >> 10),
             (esp_timer_get_time() - t0) / 1000, (unsigned)((before - heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) >> 10));
    return true;
}

bool tts_init(void)
{
    size_t psize;
    const void *pd = map_partition("phonemizer", &psize);
    const int64_t t0 = esp_timer_get_time();
    if (!pd || phon_init(pd, psize)) { ESP_LOGE(TAG, "phonemizer: %s", pd ? phon_error() : "no partition"); return false; }
    s_phon_ok = true;
    ESP_LOGI(TAG, "phonemizer ready in %lld ms", (esp_timer_get_time() - t0) / 1000);
    s_engine = xSemaphoreCreateMutex();
    uint8_t *storage = heap_caps_malloc(RING_SAMPLES * 2 + 1, MALLOC_CAP_SPIRAM);
    static StaticStreamBuffer_t sb;
    s_ring = xStreamBufferCreateStatic(RING_SAMPLES * 2, 2, storage, &sb);
    // core 0: the engine's worker runs the other half of every matrix product on core 1
    xTaskCreatePinnedToCoreWithCaps(synth_task, "tts_synth", 32768, NULL, 5, &s_synth_task, 0, MALLOC_CAP_SPIRAM);
    xTaskCreatePinnedToCore(play_task, "tts_play", 4096, NULL, configMAX_PRIORITIES - 3, &s_play_task, 0);
    ESP_LOGI(TAG, "dizione phonemizer + tiny-voca F2 int8 ready");
    return s_model_ok;
}

void tts_set_done_cb(tts_done_cb cb) { s_done = cb; }

void tts_print_ids(const char *text)
{
    xSemaphoreTake(s_engine, portMAX_DELAY);
    const int64_t t0 = esp_timer_get_time();
    const int n = phon_text(text, s_ids, s_stress, MAX_IDS);
    const int64_t us = esp_timer_get_time() - t0;
    printf("IDS | %d | %lld ms |", n, us / 1000);
    for (int i = 0; i < n; i++) printf(" %d/%d", (int)s_ids[i], (int)s_stress[i]);
    printf("%s%s\n", n < 0 ? " " : "", n < 0 ? phon_error() : "");
    xSemaphoreGive(s_engine);
}

void tts_speak(const char *text)
{
    if (s_busy) tts_stop();
    while (s_busy) vTaskDelay(pdMS_TO_TICKS(5));
    strlcpy(s_text, text, sizeof(s_text));
    memset(&s_res, 0, sizeof(s_res));
    s_cancel = false;
    s_synth_done = false;
    s_play_started = false;
    s_underruns = 0;
    s_t_first_audio = 0;
    s_t_request = esp_timer_get_time();
    xStreamBufferReset(s_ring);
    audio_spk_start();
    s_busy = true;
    xTaskNotifyGive(s_synth_task);
    xTaskNotifyGive(s_play_task);
}

void tts_stop(void)
{
    if (!s_busy) return;
    s_cancel = true;
    xTaskNotifyGive(s_play_task);
}

bool tts_busy(void) { return s_busy; }

int tts_render(const char *text, int16_t *out, int cap, float *rtf)
{
    xSemaphoreTake(s_engine, portMAX_DELAY);
    static char chunk[256];
    sink_t sink = {.kind = SINK_BUF, .buf = out, .cap = cap};
    float synth_s = 0;
    int k = 0;
    const char *p = text;
    s_cancel = false;
    while (next_chunk(p, chunk, sizeof(chunk)) > 0) {
        const char *q = p;
        while (*q == ' ') q++;
        p = q + strlen(chunk);
        synth_s += synth_chunk(chunk, &sink, k++);
    }
    xSemaphoreGive(s_engine);
    if (rtf) *rtf = sink.n ? synth_s / (sink.n / (float)AUDIO_SPK_RATE) : 0;
    return sink.n;
}
