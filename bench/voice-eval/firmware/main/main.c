#include <math.h>
// On-device voice evaluation app for the Waveshare ESP32-S3-Touch-AMOLED-1.75.
// Listen -> on-device speech recognition (Oído) -> reply text -> on-device speech (tiny-voca). No network.
// For the test the toy is a cat called Kitty: the canned replies speak as her.
//
// States: IDLE (Listen) -> LISTENING (Answer, Stop) -> SPEAKING (Stop) -> IDLE.
// Serial commands (USB): listen | answer | stop | say <text> | loop <text> | selftest | mem | pause <ms> | vol <0-100> | rms
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "asr.h"
#include "audio.h"
#include "bsp/esp-bsp.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "tts.h"
#include "ui.h"
#include "display.h"
#include "rec.h"
#include "reply.h"
#include <dirent.h>
#include <sys/stat.h>

static const char *TAG = "app";


typedef enum { ST_IDLE, ST_LISTENING, ST_SPEAKING } state_t;
#ifndef TTS_PSRAM_KB
#define TTS_PSRAM_KB 2600  // PSRAM kept free for synthesis: ~1.2 MB fixed + 2.9 KB per frame (93.75 frames/s)
#endif
typedef enum { EV_LISTEN, EV_ANSWER, EV_STOP, EV_SAY, EV_PARTIAL, EV_SPEECH, EV_ASR_FINAL, EV_TTS_DONE, EV_LOOP } ev_type_t;
typedef struct {
    ev_type_t type;
    int arg;
    char text[320];
} ev_t;

static QueueHandle_t s_q;
static state_t s_state = ST_IDLE;
static asr_result_t s_last_asr;
static tts_result_t s_last_tts;
static int s_turn;                 // recording index of the current interaction (0: not recording)
static bool s_turn_heard;          // the turn started with listening (save the utterance too)
static char s_heard[320], s_said[400];

static const char *csv(const char *t)  // quote-safe copy for LOG.CSV
{
    static char b[2][420];
    static int k;
    char *o = b[k ^= 1];
    int i = 0;
    for (; *t && i < (int)sizeof(b[0]) - 1; t++) o[i++] = *t == '"' ? '\'' : (*t == '\n' ? ' ' : *t);
    o[i] = 0;
    return o;
}

static void start_turn(bool heard)
{
    s_turn = rec_next_turn();
    s_turn_heard = heard;
}

static void record_reply(void)
{
    char p[48];
    if (!s_turn) return;
    rec_path('R', s_turn, p, sizeof(p));
    tts_set_record(p);
}

// ---- serial file transfer: "ls", "get NAME" (base64 between FILE_BEGIN / FILE_END lines)
static void cmd_ls(void)
{
    DIR *d = opendir("/sdcard/VOICE");
    if (!d) { printf("ls: no card\n"); return; }
    struct dirent *e;
    char p[300];
    struct stat st;
    while ((e = readdir(d))) {
        snprintf(p, sizeof(p), "/sdcard/VOICE/%s", e->d_name);
        printf("FILE | %s | %ld\n", e->d_name, stat(p, &st) == 0 ? (long)st.st_size : -1L);
    }
    closedir(d);
    printf("LS_END\n");
}
// The USB console VFS drops whole writes when its connection check misfires (IDF-14303) and drops characters after a
// timed-out write; file transfers go straight to the driver with blocking writes instead.
static void con_write(const char *b, size_t n)
{
    while (n) {
        const int w = usb_serial_jtag_write_bytes(b, n, portMAX_DELAY);
        if (w <= 0) { vTaskDelay(1); continue; }
        b += w;
        n -= w;
    }
}
static void cmd_get(const char *name)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char p[300];
    snprintf(p, sizeof(p), "/sdcard/VOICE/%s", name);
    FILE *f = fopen(p, "rb");
    if (!f) { printf("FILE_ERR | %s\n", name); return; }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char hdr[96];
    fflush(stdout);
    con_write(hdr, snprintf(hdr, sizeof(hdr), "FILE_BEGIN | %s | %ld\n", name, size));
    static uint8_t in[576];
    static char out[800];
    uint32_t sum = 0;
    size_t n;
    while ((n = fread(in, 1, sizeof(in), f)) > 0) {
        int o = 0;
        for (size_t i = 0; i < n; i += 3) {
            const uint32_t v = in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
            out[o++] = T[v >> 18 & 63];
            out[o++] = T[v >> 12 & 63];
            out[o++] = i + 1 < n ? T[v >> 6 & 63] : '=';
            out[o++] = i + 2 < n ? T[v & 63] : '=';
        }
        for (size_t i = 0; i < n; i++) sum = sum * 31 + in[i];
        out[o++] = '\n';
        con_write(out, o);
    }
    fclose(f);
    con_write(hdr, snprintf(hdr, sizeof(hdr), "FILE_END | %08lx\n", (unsigned long)sum));
}

static void log_mem(const char *at)
{
    ESP_LOGI(TAG, "[mem] %-18s internal free %6u largest %6u | psram free %7u largest %7u", at,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

static void post(ev_type_t t, int arg, const char *text)
{
    ev_t e = {.type = t, .arg = arg};
    if (text) strlcpy(e.text, text, sizeof(e.text));
    xQueueSend(s_q, &e, pdMS_TO_TICKS(100));
}

// ---- callbacks from the engines and the UI (run on their tasks; only post events)
static void on_button(ui_btn_t b) { post(b == UI_BTN_LISTEN ? EV_LISTEN : b == UI_BTN_ANSWER ? EV_ANSWER : EV_STOP, 0, NULL); }
static void on_partial(const char *t) { post(EV_PARTIAL, 0, t); }
static void on_speech(bool sp) { post(EV_SPEECH, sp, NULL); }
static void on_final(const char *t, const asr_result_t *r)
{
    s_last_asr = *r;
    post(EV_ASR_FINAL, 0, t);
}
static void on_tts_done(const tts_result_t *r)
{
    s_last_tts = *r;
    post(EV_TTS_DONE, 0, NULL);
}

// ---- reply: echo what was recognized plus a canned line for a few prompts (no on-device language model)
// ---- TTS -> ASR digital loopback: an objective intelligibility check of the voice (and of the recognizer)
static int words(const char *s, char w[][24], int max)
{
    int n = 0, k = 0;
    for (const char *p = s;; p++) {
        const char c = (char)tolower((unsigned char)*p);
        if (isalnum((unsigned char)c) || c == '\'') {
            if (k < 23) w[n][k++] = c;
        } else {
            if (k) { w[n][k] = 0; if (++n >= max) break; k = 0; }
            if (!*p) break;
        }
    }
    return n;
}
static float wer(const char *ref, const char *hyp, int *nref)
{
    static char r[64][24], h[64][24];
    static int d[65][65];
    const int nr = words(ref, r, 64), nh = words(hyp, h, 64);
    for (int i = 0; i <= nr; i++) d[i][0] = i;
    for (int j = 0; j <= nh; j++) d[0][j] = j;
    for (int i = 1; i <= nr; i++)
        for (int j = 1; j <= nh; j++) {
            int c = d[i - 1][j - 1] + (strcmp(r[i - 1], h[j - 1]) != 0);
            if (d[i - 1][j] + 1 < c) c = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < c) c = d[i][j - 1] + 1;
            d[i][j] = c;
        }
    *nref = nr;
    return nr ? (float)d[nr][nh] / nr : 0.f;
}
static int loopback(const char *text, int *errs)
{
    // 8 s at most (the phrases are 2-4 s); the 16 kHz copy is taken after synthesis so the voice keeps its PSRAM
    const int cap22 = AUDIO_SPK_RATE * 8;
    int16_t *pcm22 = heap_caps_malloc(cap22 * 2, MALLOC_CAP_SPIRAM);
    float trtf = 0, artf = 0;
    const int n22 = tts_render(text, pcm22, cap22, &trtf);
    int16_t *pcm16 = heap_caps_malloc(16000 * 8 * 2, MALLOC_CAP_SPIRAM);
    if (!heap_caps_check_integrity_all(true)) printf("HEAP | corrupted after tts_render\n");
    const int turn = rec_next_turn();
    if (turn) {
        char p[48];
        rec_path('L', turn, p, sizeof(p));
        rec_wav_save(p, pcm22, n22, AUDIO_SPK_RATE);
        if (!heap_caps_check_integrity_all(true)) printf("HEAP | corrupted after wav save\n");
    }
    // 24 -> 16 kHz with the same windowed-sinc resampler the speaker path uses
    static audio_rs_t rs;
    audio_rs_init(&rs);
    const int n16 = audio_rs_run(&rs, pcm22, n22, pcm16, 16000 * 8);
    static char hyp[512];
    if (!heap_caps_check_integrity_all(true)) printf("HEAP | corrupted after resample\n");
    asr_transcribe_pcm(pcm16, n16, hyp, sizeof(hyp), &artf);
    if (!heap_caps_check_integrity_all(true)) printf("HEAP | corrupted after asr\n");
    int nref = 0;
    const float w = wer(text, hyp, &nref);
    printf("LOOP | WER %.2f | tts RTF %.2f | asr RTF %.2f | audio %.2f s\n  REF: %s\n  HYP: %s\n", w, trtf, artf,
           n22 / (float)AUDIO_SPK_RATE, text, hyp);
    heap_caps_free(pcm22);
    heap_caps_free(pcm16);
    if (turn) rec_log("%04d,loopback,\"%s\",\"%s\",wer=%.2f,tts_rtf=%.2f,asr_rtf=%.2f,audio_s=%.2f", turn, csv(hyp), csv(text), w,
                      trtf, artf, n22 / (float)AUDIO_SPK_RATE);
    *errs = (int)(w * nref + 0.5f);
    return nref;
}
static const char *SELFTEST[] = {
    "Hello, my name is Toy.",
    "What is the weather like today?",
    "Please tell me a story about a little dragon.",
    "The quick brown fox jumps over the lazy dog.",
    "Can you sing a song with me?",
    "I would like to play a game of colors.",
    "Seven green apples and three red balloons.",
    "Good night, see you tomorrow morning.",
};
static const int SELFTEST_N = sizeof(SELFTEST) / sizeof(SELFTEST[0]);
static volatile bool s_testing;
static bool s_test_all;
static char s_test_text[320];
static TaskHandle_t s_test_task;
static void test_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (s_test_all) {
            int tot = 0, err = 0;
            for (int i = 0; i < SELFTEST_N; i++) {
                int er = 0;
                tot += loopback(SELFTEST[i], &er);
                err += er;
            }
            printf("SELFTEST | loopback WER %.3f (%d errors / %d words)\n", tot ? (float)err / tot : 0.f, err, tot);
            rec_log("selftest,WER=%.3f,errors=%d,words=%d", tot ? (float)err / tot : 0.f, err, tot);
        } else {
            int er;
            loopback(s_test_text, &er);
        }
        log_mem("after loopback");
        s_testing = false;
    }
}

// ---- serial console
static void console_task(void *arg)
{
    (void)arg;
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    usb_serial_jtag_driver_install(&cfg);
    usb_serial_jtag_vfs_use_driver();
    usb_serial_jtag_vfs_set_rx_line_endings(ESP_LINE_ENDINGS_CR);
    setvbuf(stdin, NULL, _IONBF, 0);
    static char line[400];
    for (;;) {
        if (!fgets(line, sizeof(line), stdin)) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0]) continue;
        printf("CMD | %s\n", line);
        if (!strcmp(line, "listen")) post(EV_LISTEN, 0, NULL);
        else if (!strcmp(line, "answer")) post(EV_ANSWER, 0, NULL);
        else if (!strcmp(line, "stop")) post(EV_STOP, 0, NULL);
        else if (!strncmp(line, "say ", 4)) post(EV_SAY, 0, line + 4);
        else if (!strncmp(line, "loop ", 5)) post(EV_LOOP, 0, line + 5);
        else if (!strcmp(line, "selftest")) post(EV_LOOP, 1, NULL);
        else if (!strcmp(line, "mem")) { log_mem("now"); printf("HEAP | integrity %s\n", heap_caps_check_integrity_all(true) ? "ok" : "CORRUPTED"); }
        else if (!strcmp(line, "ls")) cmd_ls();
        else if (!strncmp(line, "g2p ", 4)) tts_print_ids(line + 4);
        else if (!strcmp(line, "prof")) { static bool on; on = !on; tts_set_profile(on); printf("PROF | %s\n", on ? "on" : "off"); }
        else if (!strncmp(line, "get ", 4)) cmd_get(line + 4);
        else if (!strncmp(line, "pause ", 6)) { asr_set_hang_ms(atoi(line + 6)); printf("pause %d ms\n", asr_get_hang_ms()); }
        else if (!strncmp(line, "tone", 4)) {  // tone [hz]: 1.5 s sine through the playback path, reports write timing
            int hz = 440;
            sscanf(line + 4, "%d", &hz);
            if (s_state != ST_IDLE) { printf("tone: only when idle\n"); continue; }
            static int16_t blk[512];
            audio_spk_start();
            const int64_t t0 = esp_timer_get_time();
            const int frames = AUDIO_SPK_RATE * 3 / 2;
            for (int o = 0; o < frames; o += 512) {
                for (int i = 0; i < 512; i++) blk[i] = (int16_t)(12000.f * sinf(2.f * (float)M_PI * hz * (o + i) / AUDIO_SPK_RATE));
                audio_spk_write(blk, 512);
            }
            printf("TONE | %d Hz | %d frames written in %lld ms (expect %d) | write errors %d\n", hz, frames,
                   (esp_timer_get_time() - t0) / 1000, frames * 1000 / AUDIO_SPK_RATE, audio_spk_errors());
            audio_spk_stop();
        }
        else if (!strncmp(line, "vol ", 4)) audio_set_volume(atoi(line + 4));
        else if (!strcmp(line, "rms")) {
            if (s_state != ST_IDLE) { printf("rms: only when idle\n"); continue; }
            audio_mic_start();
            for (int i = 0; i < 30; i++) {
                vTaskDelay(pdMS_TO_TICKS(100));
                printf("RMS %.0f\n", audio_mic_rms());
            }
            audio_mic_stop();
        } else printf("commands: listen answer stop | say <text> | loop <text> | selftest | mem | pause <ms> | vol <n> | rms\n");
    }
}

// ---- state machine
static void go_idle(void)
{
    s_state = ST_IDLE;
    ui_set_mode(UI_IDLE);
}

static void speak(const char *reply)
{
    s_state = ST_SPEAKING;
    ui_set_reply(reply);
    ui_set_mode(UI_SPEAKING);
    printf("REPLY | \"%s\"\n", reply);
    strlcpy(s_said, reply, sizeof(s_said));
    tts_speak(reply);
}

void app_main(void)
{
    log_mem("boot");
    const bool tts_model_ok = tts_reserve();
    log_mem("tts model");
    s_q = xQueueCreate(16, sizeof(ev_t));
    if (!display_start()) ESP_LOGE(TAG, "display start failed");
    log_mem("display started");
    audio_init();
    log_mem("audio ready");
    rec_init();
    log_mem("sd card");
    const bool tts_ok = tts_model_ok && tts_init();
    log_mem("tts ready");
    // Keep 48 KB internal headroom and TTS_PSRAM_KB of PSRAM for synthesis (frames + self-test buffers); the rest
    // caches ASR weights (the remainder streams from flash).
    const bool asr_ok = asr_init(48 * 1024, TTS_PSRAM_KB * 1024);
    log_mem("asr ready");
    ui_init(on_button);
    asr_set_callbacks(on_partial, on_final, on_speech);
    tts_set_done_cb(on_tts_done);
    char m[160];
    snprintf(m, sizeof(m), "%s | tiny-voca F2 | pause %d ms%s%s", asr_model_name(), asr_get_hang_ms(),
             asr_ok ? "" : " | ASR FAILED", tts_ok ? "" : " | TTS FAILED");
    ui_set_metrics(m);
    log_mem("ui ready");
    xTaskCreatePinnedToCoreWithCaps(console_task, "console", 12288, NULL, 3, NULL, 0, MALLOC_CAP_SPIRAM);
    xTaskCreatePinnedToCoreWithCaps(test_task, "selftest", 32768, NULL, 4, &s_test_task, 1, MALLOC_CAP_SPIRAM);
    printf("READY | %s\n", m);

    ev_t e;
    static char reply[400];
    for (;;) {
        if (!xQueueReceive(s_q, &e, portMAX_DELAY)) continue;
        switch (e.type) {
        case EV_LISTEN:
            if (s_state != ST_IDLE || !asr_ok || s_testing) break;
            s_state = ST_LISTENING;
            start_turn(true);
            ui_set_transcript("");
            ui_set_reply("");
            ui_set_mode(UI_LISTENING);
            audio_mic_start();
            asr_start();
            break;
        case EV_ANSWER:
            if (s_state == ST_LISTENING) { ui_set_mode(UI_THINKING); asr_answer(); }
            break;
        case EV_STOP:
            if (s_state == ST_LISTENING) { asr_cancel(); while (asr_active()) vTaskDelay(pdMS_TO_TICKS(5)); audio_mic_stop(); }
            else if (s_state == ST_SPEAKING) { tts_stop(); while (tts_busy()) vTaskDelay(pdMS_TO_TICKS(5)); }
            if (s_state != ST_IDLE) printf("STOPPED\n");
            go_idle();
            break;
        case EV_PARTIAL:
            if (s_state == ST_LISTENING) ui_set_transcript(e.text);
            break;
        case EV_SPEECH:
            if (s_state == ST_LISTENING) ui_set_hearing(e.arg);
            break;
        case EV_ASR_FINAL:
            if (s_state != ST_LISTENING) break;
            audio_mic_stop();
            ui_set_transcript(e.text[0] ? e.text : "(nothing recognized)");
            reply_compose(e.text, reply, sizeof(reply));
            snprintf(m, sizeof(m), "heard %.1f s | text +%.0f ms | RTF %.2f%s", s_last_asr.audio_s, s_last_asr.finish_ms,
                     s_last_asr.rtf, s_last_asr.forced ? " | answer btn" : "");
            ui_set_metrics(m);
            strlcpy(s_heard, e.text, sizeof(s_heard));
            record_reply();
            speak(reply);
            break;
        case EV_SAY:
            if (s_state != ST_IDLE || s_testing) { printf("busy: %s\n", s_testing ? "self-test running" : "speaking or listening"); break; }
            ui_set_transcript("");
            start_turn(false);
            record_reply();
            speak(e.text);
            break;
        case EV_TTS_DONE:
            {
                static char line[200];
                snprintf(line, sizeof(line),
                         "TTS_DONE | first audio %.0f ms | audio %.2f s | compute %.2f s | RTF %.2f | chunks %d | underruns %d%s\n",
                         s_last_tts.first_audio_ms, s_last_tts.audio_s, s_last_tts.synth_s, s_last_tts.rtf, s_last_tts.chunks,
                         s_last_tts.underruns, s_last_tts.cancelled ? " | CANCELLED" : "");
                vTaskDelay(pdMS_TO_TICKS(50));  // diagnostic: output right after the speaker closes went missing
                fputs(line, stdout);
                fflush(stdout);
            }
            if (s_turn) {
                char p[48];
                const int16_t *pcm;
                const int n = s_turn_heard ? asr_last_audio(&pcm) : 0;
                if (n > 0) { rec_path('U', s_turn, p, sizeof(p)); rec_wav_save(p, pcm, n, 16000); }
                rec_log("%04d,%s,\"%s\",\"%s\",asr_audio_s=%.2f,asr_finish_ms=%.0f,asr_rtf=%.2f,%s,tts_first_ms=%.0f,tts_audio_s=%.2f,tts_rtf=%.2f,underruns=%d%s",
                        s_turn, s_turn_heard ? "listen" : "say", s_turn_heard ? csv(s_heard) : "", csv(s_said),
                        s_turn_heard ? s_last_asr.audio_s : 0.f, s_turn_heard ? s_last_asr.finish_ms : 0.f,
                        s_turn_heard ? s_last_asr.rtf : 0.f, s_turn_heard ? (s_last_asr.forced ? "answer-button" : "pause") : "-",
                        s_last_tts.first_audio_ms, s_last_tts.audio_s, s_last_tts.rtf, s_last_tts.underruns,
                        s_last_tts.cancelled ? ",cancelled" : "");
                printf("REC | turn %04d saved%s\n", s_turn, n > 0 ? " (utterance + reply)" : " (reply)");
                s_turn = 0;
            }
            if (s_state != ST_SPEAKING) break;
            snprintf(m, sizeof(m), "voice +%.0f ms | RTF %.2f%s", s_last_tts.first_audio_ms, s_last_tts.rtf,
                     s_last_tts.underruns ? " | gaps" : "");
            ui_set_metrics(m);
            go_idle();
            break;
        case EV_LOOP:
            if (s_state != ST_IDLE || s_testing) break;
            s_testing = true;  // runs on its own task: the engines need more stack than the main task has
            strlcpy(s_test_text, e.text, sizeof(s_test_text));
            s_test_all = e.arg;
            xTaskNotifyGive(s_test_task);
            break;
        }
    }
}
