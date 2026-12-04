#include "audio.h"

#include <math.h>
#include <string.h>
#include "bsp/esp-bsp.h"
#include "esp_codec_dev.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

static const char *TAG = "audio";

#define BLOCK 320                          // 20 ms at 16 kHz
#define RING_SAMPLES (AUDIO_MIC_RATE * 8)  // 8 s of headroom while the recognizer runs an encoder chunk
#define MIC_GAIN_DB 30.0f

static esp_codec_dev_handle_t s_spk, s_mic;
static StreamBufferHandle_t s_ring;
static TaskHandle_t s_cap_task;
static SemaphoreHandle_t s_lock;
static volatile bool s_cap_run, s_spk_on;
static volatile float s_rms;
static volatile uint32_t s_overflows;
static volatile int s_spk_err;
static int s_volume = 70;

// ---------------------------------------------------------------- AUDIO_SPK_RATE -> 16 kHz windowed-sinc resampler
// Output k sits at input position k * RS_STEP / RS_PH. 320 phases x 24 taps, Blackman window, cut-off 7.2 kHz.
#define RS_TAPS 24
#define RS_PH 320
#define RS_STEP (AUDIO_SPK_RATE * RS_PH / AUDIO_IO_RATE)  // 480 for 24 kHz
_Static_assert(AUDIO_SPK_RATE * RS_PH % AUDIO_IO_RATE == 0, "resampler ratio must be k / 320");
static float *s_rs_tab;  // [RS_PH][RS_TAPS], PSRAM

void audio_rs_init(audio_rs_t *r)
{
    memset(r, 0, sizeof(*r));
    r->n = RS_TAPS / 2 - 1;  // zero history
    r->ipos = RS_TAPS / 2 - 1;
}

static void rs_build(void)
{
    s_rs_tab = heap_caps_malloc(sizeof(float) * RS_PH * RS_TAPS, MALLOC_CAP_SPIRAM);
    const double fc = 7200.0 / AUDIO_SPK_RATE;  // cycles per input sample
    for (int p = 0; p < RS_PH; p++) {
        double sum = 0;
        float *t = s_rs_tab + p * RS_TAPS;
        for (int j = 0; j < RS_TAPS; j++) {
            const double d = (j - (RS_TAPS / 2 - 1)) - p / (double)RS_PH;
            const double x = 2 * fc * d;
            const double sinc = fabs(x) < 1e-9 ? 1.0 : sin(M_PI * x) / (M_PI * x);
            const double u = (d + RS_TAPS / 2.0) / RS_TAPS;  // 0..1 across the window
            const double w = 0.42 - 0.5 * cos(2 * M_PI * u) + 0.08 * cos(4 * M_PI * u);
            t[j] = (float)(2 * fc * sinc * (u > 0 && u < 1 ? w : 0));
            sum += t[j];
        }
        for (int j = 0; j < RS_TAPS; j++) t[j] /= (float)sum;
    }
}

int audio_rs_run(audio_rs_t *r, const int16_t *in, int n, int16_t *out, int cap)
{
    int o = 0;
    while (n > 0) {
        const int take = n < AUDIO_RS_BUF - r->n ? n : AUDIO_RS_BUF - r->n;
        if (take <= 0) break;  // output full: caller passed too small a cap
        memcpy(r->buf + r->n, in, take * 2);
        r->n += take;
        in += take;
        n -= take;
        while (r->ipos + RS_TAPS / 2 < r->n && o < cap) {
            const float *t = s_rs_tab + r->frac * RS_TAPS;
            const int16_t *x = r->buf + r->ipos - (RS_TAPS / 2 - 1);
            float acc = 0;
            for (int j = 0; j < RS_TAPS; j++) acc += t[j] * x[j];
            out[o++] = (int16_t)(acc > 32767.f ? 32767.f : (acc < -32768.f ? -32768.f : acc));
            r->frac += RS_STEP;
            r->ipos += r->frac / RS_PH;
            r->frac %= RS_PH;
        }
        const int drop = r->ipos - (RS_TAPS / 2 - 1);
        if (drop > 0) {
            memmove(r->buf, r->buf + drop, (r->n - drop) * 2);
            r->n -= drop;
            r->ipos -= drop;
        }
    }
    return o;
}

// ---------------------------------------------------------------- capture
static void capture_task(void *arg)
{
    (void)arg;
    static int16_t raw[BLOCK * 2];
    static int16_t mono[BLOCK];
    float dc = 0.f;
    for (;;) {
        if (!s_cap_run) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); dc = 0.f; continue; }
        if (esp_codec_dev_read(s_mic, raw, sizeof(raw)) != ESP_CODEC_DEV_OK) { vTaskDelay(1); continue; }
        double e = 0;
        for (int i = 0; i < BLOCK; i++) {  // stereo interleaved (MIC1, MIC2) -> MIC1 only, like the XIAO's single mic
            float x = (float)raw[2 * i];
            dc += 0.001f * (x - dc);
            float y = x - dc;
            e += (double)y * y;
            mono[i] = (int16_t)(y > 32767.f ? 32767.f : (y < -32768.f ? -32768.f : y));
        }
        s_rms = sqrtf((float)(e / BLOCK));
        if (s_cap_run && xStreamBufferSend(s_ring, mono, sizeof(mono), 0) != sizeof(mono)) s_overflows++;
    }
}

void audio_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    rs_build();
    ESP_ERROR_CHECK(bsp_i2c_init());
    s_spk = bsp_audio_codec_speaker_init();
    s_mic = bsp_audio_codec_microphone_init();
    if (!s_spk || !s_mic) ESP_LOGE(TAG, "codec init failed spk=%p mic=%p", s_spk, s_mic);
    // Both directions share I2S1 (full duplex, one clock): open both once, at one rate, and never reconfigure.
    // Reopening at runtime needs fresh internal DMA memory, which the models have taken by then.
    esp_codec_dev_sample_info_t out = {.sample_rate = AUDIO_IO_RATE, .channel = 1, .bits_per_sample = 16};
    if (esp_codec_dev_open(s_spk, &out) != ESP_CODEC_DEV_OK) ESP_LOGE(TAG, "speaker open failed");
    esp_codec_dev_set_out_vol(s_spk, s_volume);
    esp_codec_dev_sample_info_t in = {
        .sample_rate = AUDIO_IO_RATE, .channel = 2, .bits_per_sample = 16,
        .channel_mask = ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0) | ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1),
    };
    if (esp_codec_dev_open(s_mic, &in) != ESP_CODEC_DEV_OK) ESP_LOGE(TAG, "mic open failed");
    esp_codec_dev_set_in_gain(s_mic, MIC_GAIN_DB);
    uint8_t *storage = heap_caps_malloc(RING_SAMPLES * 2 + 1, MALLOC_CAP_SPIRAM);
    static StaticStreamBuffer_t sb;
    s_ring = xStreamBufferCreateStatic(RING_SAMPLES * 2, 2, storage, &sb);
    xTaskCreatePinnedToCore(capture_task, "mic_cap", 4096, NULL, configMAX_PRIORITIES - 2, &s_cap_task, 0);
    ESP_LOGI(TAG, "codecs open full duplex at %d Hz (ES8311 out, ES7210 in)", AUDIO_IO_RATE);
}

void audio_mic_start(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    xStreamBufferReset(s_ring);
    s_overflows = 0;
    s_cap_run = true;
    xTaskNotifyGive(s_cap_task);
    xSemaphoreGive(s_lock);
}

void audio_mic_stop(void)
{
    s_cap_run = false;
    vTaskDelay(pdMS_TO_TICKS(25));  // let an in-flight block land, then drop it
    xStreamBufferReset(s_ring);
}

int audio_mic_read(int16_t *out, int max_samples, int timeout_ms)
{
    size_t got = xStreamBufferReceive(s_ring, out, (size_t)max_samples * 2, pdMS_TO_TICKS(timeout_ms));
    return (int)(got / 2);
}

void audio_mic_flush(void) { xStreamBufferReset(s_ring); }

// ---------------------------------------------------------------- playback (AUDIO_SPK_RATE in, resampled to the I/O rate)
static audio_rs_t s_spk_rs;

void audio_spk_start(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    audio_rs_init(&s_spk_rs);
    s_spk_err = 0;
    s_spk_on = true;
    xSemaphoreGive(s_lock);
}

void audio_spk_stop(void) { s_spk_on = false; }  // the I2S DMA auto-clears: silence until the next write

int audio_spk_errors(void) { return s_spk_err; }

void audio_spk_write(const int16_t *pcm, int n)
{
    static int16_t out[512];
    while (s_spk_on && n > 0) {
        const int m = n < 352 ? n : 352;  // 352 in -> at most 256 out (at 22.05 kHz or more)
        const int k = audio_rs_run(&s_spk_rs, pcm, m, out, 512);
        if (k > 0 && esp_codec_dev_write(s_spk, out, k * 2) != ESP_CODEC_DEV_OK) s_spk_err++;
        pcm += m;
        n -= m;
    }
}

void audio_set_volume(int vol)
{
    s_volume = vol < 0 ? 0 : (vol > 100 ? 100 : vol);
    esp_codec_dev_set_out_vol(s_spk, s_volume);
}

float audio_mic_rms(void) { return s_rms; }
uint32_t audio_mic_overflows(void) { return s_overflows; }
