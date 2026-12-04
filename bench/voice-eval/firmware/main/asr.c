#include "asr.h"

#include <stdio.h>
#include <string.h>
#include "audio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "tasr_nemo.h"
#include "tasr_seg.h"
#include "tinyasr.h"
#include "tinyasr_lm.h"

static const char *TAG = "asr";

#define UTT_CAP (16000 * 15)  // 15 s maximum utterance
#define BEAM 2                // Oído v2b real-time profile: beam 2 / top-k 3
#define TOPK 3

static tasr_nemo_t *s_model;
static tasr_nemo_stream_t *s_stream;
static tasr_decoder_t *s_dec;
static int16_t *s_utt;
static size_t s_internal_reserve;
static TaskHandle_t s_task;
static volatile bool s_run, s_answer, s_cancel;
static volatile int s_hang_ms = 800;
static asr_partial_cb s_partial;
static asr_final_cb s_final;
static asr_speech_cb s_speech;
static char s_name[48] = "?";
static volatile int s_last_n;

static void *asr_alloc(size_t n, int kind)
{
    void *p = NULL;
    if (kind == 1 && n <= 48 * 1024 && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) > n + s_internal_reserve)
        p = heap_caps_aligned_alloc(16, n ? n : 16, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_aligned_alloc(16, n ? n : 16, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) memset(p, 0, n);
    else ESP_LOGE(TAG, "alloc %u kind %d failed", (unsigned)n, kind);
    return p;
}
static void asr_free(void *p) { heap_caps_free(p); }

static const uint8_t *map_image(uint8_t subtype, const char *name, uint32_t *blob_size)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, subtype, name);
    if (!p) return NULL;
    const void *ptr;
    esp_partition_mmap_handle_t h;
    if (esp_partition_mmap(p, 0, p->size, ESP_PARTITION_MMAP_DATA, &ptr, &h) != ESP_OK) return NULL;
    uint32_t sz;
    memcpy(&sz, ptr, 4);  // image = [u32 size][12 x 0][blob]
    if (sz == 0 || sz == 0xFFFFFFFFu || sz + 16 > p->size) return NULL;
    *blob_size = sz;
    return (const uint8_t *)ptr + 16;
}

static void log_mem(const char *at)
{
    ESP_LOGI(TAG, "[mem] %-18s internal free %6u largest %6u | psram free %7u largest %7u", at,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

static void asr_task(void *arg);

bool asr_init(size_t internal_reserve, size_t psram_reserve)
{
    s_internal_reserve = internal_reserve;
    tasr_alloc = asr_alloc;
    tasr_free = asr_free;
    uint32_t msize = 0, lsize = 0;
    const uint8_t *mblob = map_image(0x40, "model", &msize);
    if (!mblob) { ESP_LOGE(TAG, "model partition empty"); return false; }
    s_model = tasr_nemo_load(mblob, msize);
    if (!s_model) { ESP_LOGE(TAG, "model load failed"); return false; }
    snprintf(s_name, sizeof(s_name), "oido %s %.1fMB", tasr_nemo_stream_supported(s_model) ? "stream" : "utt",
             msize / 1e6);
    log_mem("model mapped");
    const uint8_t *lblob = map_image(0x42, "lm", &lsize);
    if (lblob) {
        tasr_lm_t *lm = tasr_lm_load(lblob, lsize);
        if (lm) {
            size_t mv = tasr_lm_to_ram(lm);
            s_dec = tasr_decoder_create(lm, 1025, BEAM, TOPK, tasr_lm_weight(lm, 0.3f), tasr_lm_bonus(lm, 0.5f));
            ESP_LOGI(TAG, "LM %u bytes moved to PSRAM, beam %d top-k %d", (unsigned)mv, BEAM, TOPK);
        }
    } else {
        ESP_LOGW(TAG, "no LM: greedy CTC decoding");
    }
    log_mem("lm loaded");
    if (!tasr_nemo_stream_supported(s_model)) { ESP_LOGE(TAG, "model is not a streaming model"); return false; }
    s_stream = tasr_nemo_stream_new(s_model, 0, 0, s_dec);  // model defaults: 8 x 80 ms chunks for v2
    if (!s_stream) { ESP_LOGE(TAG, "stream alloc failed"); return false; }
    s_utt = heap_caps_malloc(sizeof(int16_t) * UTT_CAP, MALLOC_CAP_SPIRAM);
    log_mem("stream created");
    size_t free_ps = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    size_t budget = free_ps > psram_reserve ? free_ps - psram_reserve : 0;
    int64_t t0 = esp_timer_get_time();
    size_t moved = tasr_nemo_place_weights(s_model, budget);
    ESP_LOGI(TAG, "%s: %u weight bytes, %u moved to PSRAM (budget %u) in %lld ms", s_name,
             (unsigned)tasr_nemo_weight_bytes(s_model), (unsigned)moved, (unsigned)budget,
             (esp_timer_get_time() - t0) / 1000);
    log_mem("weights placed");
    xTaskCreatePinnedToCoreWithCaps(asr_task, "asr", 16384, NULL, 5, &s_task, 1, MALLOC_CAP_SPIRAM);
    return true;
}

void asr_set_callbacks(asr_partial_cb partial, asr_final_cb final, asr_speech_cb speech)
{
    s_partial = partial;
    s_final = final;
    s_speech = speech;
}

void asr_start(void)
{
    s_answer = false;
    s_cancel = false;
    s_run = true;
    xTaskNotifyGive(s_task);
}
void asr_answer(void) { if (s_run) s_answer = true; }
void asr_cancel(void) { if (s_run) s_cancel = true; }
bool asr_active(void) { return s_run; }
void asr_set_hang_ms(int ms) { s_hang_ms = ms < 200 ? 200 : (ms > 3000 ? 3000 : ms); }
int asr_get_hang_ms(void) { return s_hang_ms; }
const char *asr_model_name(void) { return s_name; }
int asr_last_audio(const int16_t **pcm) { *pcm = s_utt; return s_last_n; }

static void asr_task(void *arg)
{
    (void)arg;
    static int16_t in[320];
    static char text[1024];
    static tasr_seg_t seg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!s_run) continue;
        s_last_n = 0;
        tasr_seg_init(&seg, s_utt, UTT_CAP);
        seg.hang = s_hang_ms / 20;
        tasr_nemo_stream_reset(s_stream);
        int fed = 0, hearing = 0, last_frames = 0;
        int64_t compute_us = 0, last_partial = 0;
        bool done = false, forced = false;
        ESP_LOGI(TAG, "listening (pause %d ms)", s_hang_ms);
        while (!done) {
            if (s_cancel) break;
            const int got = audio_mic_read(in, 320, 40);
            int n = 0;
            if (got > 0) n = tasr_seg_feed(&seg, in, got);
            if (s_answer && !n) { n = seg.n; forced = true; }
            if (hearing && !seg.speech && !n) {  // a blip the segmenter discarded
                tasr_nemo_stream_reset(s_stream);
                fed = 0;
                last_frames = 0;
                compute_us = 0;
            }
            if (seg.speech != hearing && s_speech) s_speech(seg.speech);
            hearing = seg.speech;
            if (!seg.speech && !n && !forced) continue;
            const int have = n ? n : seg.n;
            if (have > fed) {
                int64_t t0 = esp_timer_get_time();
                const int frames = tasr_nemo_stream_feed(s_stream, s_utt + fed, have - fed);
                compute_us += esp_timer_get_time() - t0;
                fed = have;
                const int64_t now = esp_timer_get_time();
                if (frames > last_frames && s_partial && now - last_partial > 250000) {  // UI at <= 4 Hz
                    tasr_nemo_stream_text(s_stream, text, sizeof(text));
                    s_partial(text);
                    last_partial = now;
                    last_frames = frames;
                }
            }
            if (!n && !forced) continue;
            int64_t t0 = esp_timer_get_time();
            if (fed > 0) tasr_nemo_stream_finish(s_stream, text, sizeof(text));
            else text[0] = 0;
            const int64_t fin = esp_timer_get_time() - t0;
            compute_us += fin;
            asr_result_t r = {
                .audio_s = fed / 16000.f, .finish_ms = fin / 1000.f,
                .rtf = fed ? (compute_us / 1e6f) / (fed / 16000.f) : 0.f,
                .hang_ms = (float)s_hang_ms, .forced = forced, .empty = text[0] == 0,
            };
            printf("ASR_FINAL | audio %.2f s | finish %.0f ms | RTF %.2f | %s | overflows %u | \"%s\"\n", r.audio_s,
                   r.finish_ms, r.rtf, forced ? "answer-button" : "pause", (unsigned)audio_mic_overflows(), text);
            s_last_n = fed;
            s_run = false;
            if (s_speech && hearing) s_speech(false);
            if (s_final) s_final(text, &r);
            done = true;
        }
        if (!done) {  // cancelled
            ESP_LOGI(TAG, "cancelled");
            tasr_nemo_stream_reset(s_stream);
            s_run = false;
        }
    }
}

void asr_transcribe_pcm(const int16_t *pcm, int n, char *out, int outlen, float *rtf)
{
    tasr_nemo_stream_reset(s_stream);
    int64_t t0 = esp_timer_get_time();
    for (int o = 0; o < n; o += 320) tasr_nemo_stream_feed(s_stream, pcm + o, n - o < 320 ? n - o : 320);
    tasr_nemo_stream_finish(s_stream, out, outlen);
    if (rtf) *rtf = ((esp_timer_get_time() - t0) / 1e6f) / (n / 16000.f);
    tasr_nemo_stream_reset(s_stream);
}
