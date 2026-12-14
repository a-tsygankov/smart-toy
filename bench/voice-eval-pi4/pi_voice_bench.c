// pi_voice_bench: the ESP32-S3 voice app's measurements, on Linux (Raspberry Pi 4).
//
// Same engines, models and settings as bench/voice-eval/firmware:
//   ASR  Oído NeMo streaming (tasr_nemo_stream_new(m, 0, 0, dec): model default chunks), 320-sample feeds,
//        GRU LM, decoder vocab 1025, beam 2 / top-k 3, tasr_lm_weight(lm, 0.3), tasr_lm_bonus(lm, 0.5)
//   TTS  dizione phonemizer + tiny-voca voice 0 (F2), speed 1.0, seed = chunk index, chunks split as in tts.c
//        (sentence ends, commas past 80 characters), float -> int16 with the same clamp
//   Loopback  24 kHz -> 16 kHz with the firmware's 24-tap, 320-phase windowed-sinc resampler (audio.c), then ASR;
//        WER as in main.c over the 8 SELFTEST phrases
//
// Timing uses CLOCK_MONOTONIC (wall time), like esp_timer_get_time on the board.
//
// usage: pi_voice_bench [options]
//   --asr FILE --lm FILE --tts FILE --phon FILE   models (defaults: models/oido_v2b.tnm, models/oido_v2.tlm, ...)
//   --beam N --topk N         decoder (default 2 / 3, the firmware's real-time profile)
//   --chunk N --left N        streaming chunk and history in encoder frames (default 0 0: the model's own, as the firmware)
//   --eval DIR                real-speech ASR test: DIR/refs.tsv (name<TAB>reference) and DIR/name.wav, then exit
//   --utterance               full-context mode instead of streaming (needed for utterance-only models such as nemo8)
//   --threads 1|2             workers for both engines (default 1; the ESP32 ran ASR on one core, TTS on two)
//   --sustain SEC             repeat the self-test for SEC seconds and print one line per pass
//   --wav DIR                 save each phrase's TTS audio (24 kHz) and the 16 kHz copy fed to the ASR
//   --only load|tts|asr DIR   run one stage alone (instruction counting); asr reads DIR/L<n>_16k.wav from --wav
//   --no-first-audio          skip the first-audio timing (for instruction counting)
//   --check                   (reference-kernel build only) report QACC saturations; with --dump FILE writes all
//                             TTS samples so two builds can be compared byte for byte
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include "phon.h"
#include "tasr_nemo.h"
#include "tinyasr.h"
#include "tinyasr_lm.h"
#include "tv.h"
#include "tv_kernels.h"

static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static const void *map_file(const char *path, size_t *size)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) { perror(path); exit(1); }
    struct stat st;
    fstat(fd, &st);
    void *p = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (p == MAP_FAILED) { perror("mmap"); exit(1); }
    *size = st.st_size;
    return p;
}

static long status_kb(const char *key)  // VmRSS / VmHWM from /proc/self/status (Linux); getrusage elsewhere
{
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) {
        struct rusage ru;
        getrusage(RUSAGE_SELF, &ru);
#ifdef __APPLE__
        return ru.ru_maxrss / 1024;
#else
        return ru.ru_maxrss;
#endif
    }
    char line[256];
    long v = -1;
    const size_t kl = strlen(key);
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, key, kl) && line[kl] == ':') { v = atol(line + kl + 1); break; }
    fclose(f);
    return v;
}

// ---------------------------------------------------------------- two-worker pool for tasr_parallel (oido NW = 2)
static pthread_t g_thr;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_go_cv = PTHREAD_COND_INITIALIZER, g_done_cv = PTHREAD_COND_INITIALIZER;
static struct { tasr_job_fn fn; void *ctx; int b, e; unsigned go, done; } g_job;

static void *asr_helper(void *u)
{
    (void)u;
    unsigned seen = 0;
    for (;;) {
        pthread_mutex_lock(&g_mu);
        while (g_job.go == seen) pthread_cond_wait(&g_go_cv, &g_mu);
        seen = g_job.go;
        tasr_job_fn fn = g_job.fn;
        void *ctx = g_job.ctx;
        int b = g_job.b, e = g_job.e;
        pthread_mutex_unlock(&g_mu);
        fn(ctx, b, e, 1);
        pthread_mutex_lock(&g_mu);
        g_job.done = seen;
        pthread_cond_signal(&g_done_cv);
        pthread_mutex_unlock(&g_mu);
    }
    return NULL;
}

static void par_for(tasr_job_fn fn, void *ctx, int n)  // same split as oido's firmware par_for
{
    if (n < 2) { fn(ctx, 0, n, 0); return; }
    const int mid = n / 2;
    pthread_mutex_lock(&g_mu);
    g_job.fn = fn; g_job.ctx = ctx; g_job.b = mid; g_job.e = n;
    const unsigned ticket = ++g_job.go;
    pthread_cond_signal(&g_go_cv);
    pthread_mutex_unlock(&g_mu);
    fn(ctx, 0, mid, 0);
    pthread_mutex_lock(&g_mu);
    while (g_job.done != ticket) pthread_cond_wait(&g_done_cv, &g_mu);
    pthread_mutex_unlock(&g_mu);
}

// ---------------------------------------------------------------- resampler, copied from firmware/main/audio.c
#define SPK_RATE 24000
#define IO_RATE 16000
#define RS_TAPS 24
#define RS_PH 320
#define RS_STEP (SPK_RATE * RS_PH / IO_RATE)
#define RS_BUF 1024
typedef struct { int16_t buf[RS_BUF]; int n, ipos, frac; } rs_t;
static float *s_rs_tab;
static void rs_build(void)
{
    s_rs_tab = malloc(sizeof(float) * RS_PH * RS_TAPS);
    const double fc = 7200.0 / SPK_RATE;
    for (int p = 0; p < RS_PH; p++) {
        double sum = 0;
        float *t = s_rs_tab + p * RS_TAPS;
        for (int j = 0; j < RS_TAPS; j++) {
            const double d = (j - (RS_TAPS / 2 - 1)) - p / (double)RS_PH;
            const double x = 2 * fc * d;
            const double sinc = fabs(x) < 1e-9 ? 1.0 : sin(M_PI * x) / (M_PI * x);
            const double u = (d + RS_TAPS / 2.0) / RS_TAPS;
            const double w = 0.42 - 0.5 * cos(2 * M_PI * u) + 0.08 * cos(4 * M_PI * u);
            t[j] = (float)(2 * fc * sinc * (u > 0 && u < 1 ? w : 0));
            sum += t[j];
        }
        for (int j = 0; j < RS_TAPS; j++) t[j] /= (float)sum;
    }
}
static void rs_init(rs_t *r)
{
    memset(r, 0, sizeof(*r));
    r->n = RS_TAPS / 2 - 1;
    r->ipos = RS_TAPS / 2 - 1;
}
static int rs_run(rs_t *r, const int16_t *in, int n, int16_t *out, int cap)
{
    int o = 0;
    while (n > 0) {
        const int take = n < RS_BUF - r->n ? n : RS_BUF - r->n;
        if (take <= 0) break;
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

// ---------------------------------------------------------------- TTS, as firmware/main/tts.c
#define VOICE_F2 0
#define MAX_IDS 512
#define CHUNK_CHARS 80
#define LEAD_SAMPLES (SPK_RATE / 4)  // the firmware starts playback once 250 ms are buffered
static tv_model s_tv;
static int32_t s_ids[MAX_IDS], s_stress[MAX_IDS];
static long s_sat;
typedef struct {
    int16_t *buf;
    int cap, n;
    double t0, t_first, t_lead;  // request time, first sample, LEAD_SAMPLES buffered
} sink_t;
static void on_audio(void *user, const float *pcm, int n)
{
    sink_t *k = user;
    for (int i = 0; i < n; i++) {
        float x = pcm[i];
        x = x > 0.99f ? 0.99f : (x < -0.99f ? -0.99f : x);
        if (k->n < k->cap) k->buf[k->n] = (int16_t)(x * 32767.f);
        k->n++;
    }
    const double t = now_s();
    if (!k->t_first && k->n > 0) k->t_first = t;
    if (!k->t_lead && k->n >= LEAD_SAMPLES) k->t_lead = t;
}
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
    return i;
}
static double s_g2p_ms;
// Render text chunk by chunk into sink; returns seconds of compute.
__attribute__((noinline)) static double tts_render(const char *text, sink_t *sink)
{
    char chunk[256];
    const char *p = text;
    int k = 0;
    double tot = 0;
    s_g2p_ms = 0;
    sink->t0 = now_s();
    while (next_chunk(p, chunk, sizeof chunk) > 0) {
        const char *q = p;
        while (*q == ' ') q++;
        p = q + strlen(chunk);
        const double t0 = now_s();
        const int nid = phon_text(chunk, s_ids, s_stress, MAX_IDS);
        s_g2p_ms += (now_s() - t0) * 1e3;
        if (nid <= 0) { fprintf(stderr, "phonemizer failed: %s\n", phon_error()); continue; }
        tv_options opt = {.speed = 1.0f, .seed = (uint32_t)k++, .max_frames = 3000, .on_audio = on_audio, .audio_user = sink};
        tv_result r = {0};
        if (tv_synthesize(&s_tv, s_ids, s_stress, nid, VOICE_F2, &opt, &r) == 0) tv_free(r.durations);
        s_sat += r.qacc_saturations;
        tot += now_s() - t0;
    }
    return tot;
}

// ---------------------------------------------------------------- WER, as firmware/main/main.c
static int words(const char *s, char w[][24], int max)
{
    int n = 0, k = 0;
    for (const char *p = s;; p++) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c += 32;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '\'') {
            if (k < 23) w[n][k++] = c;
        } else {
            if (k) { w[n][k] = 0; if (++n >= max) break; k = 0; }
            if (!*p) break;
        }
    }
    return n;
}
static int edits(const char *ref, const char *hyp, int *nref)
{
    static char r[256][24], h[256][24];
    static int d[257][257];
    const int nr = words(ref, r, 256), nh = words(hyp, h, 256);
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
    return d[nr][nh];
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
#define SELFTEST_N 8

// ---------------------------------------------------------------- ASR
static tasr_nemo_stream_t *s_stream;
static tasr_nemo_t *s_nm;
static tasr_decoder_t *s_dec;
static int s_utterance;  // --utterance: full-context mode (tasr_nemo_transcribe), all compute after the end of speech
typedef struct { double rtf, finish_ms, audio_s; } asr_res_t;
__attribute__((noinline)) static asr_res_t asr_run(const int16_t *pcm, int n, char *out, int cap)
{
    if (s_utterance) {
        const double t0 = now_s();
        tasr_nemo_transcribe(s_nm, pcm, n, s_dec, out, cap, NULL, 0, NULL);
        asr_res_t r = {.audio_s = n / 16000.0, .finish_ms = (now_s() - t0) * 1e3};
        r.rtf = r.finish_ms / 1e3 / r.audio_s;
        return r;
    }
    tasr_nemo_stream_reset(s_stream);
    const double t0 = now_s();
    for (int o = 0; o < n; o += 320) tasr_nemo_stream_feed(s_stream, pcm + o, n - o < 320 ? n - o : 320);
    const double t1 = now_s();
    tasr_nemo_stream_finish(s_stream, out, cap);
    const double t2 = now_s();
    tasr_nemo_stream_reset(s_stream);
    asr_res_t r = {.audio_s = n / 16000.0, .finish_ms = (t2 - t1) * 1e3};
    r.rtf = (t2 - t0) / r.audio_s;
    return r;
}

static void save_wav(const char *path, const int16_t *pcm, int n, int rate)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    const uint32_t data = n * 2, riff = 36 + data, fmt = 16, br = rate * 2;
    const uint16_t pcmfmt = 1, ch = 1, ba = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcmfmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fwrite(pcm, 2, n, f);
    fclose(f);
}

// 16 kHz mono PCM16 WAV: walks the chunks (ffmpeg adds LIST). Caller frees.
static int16_t *read_wav16(const char *path, int *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char id[4];
    uint32_t len;
    int16_t *pcm = NULL;
    fseek(f, 12, SEEK_SET);
    while (fread(id, 1, 4, f) == 4 && fread(&len, 4, 1, f) == 1) {
        if (!memcmp(id, "data", 4)) {
            pcm = malloc(len + 2);
            *n = (int)(fread(pcm, 2, len / 2, f));
            break;
        }
        fseek(f, len + (len & 1), SEEK_CUR);
    }
    fclose(f);
    return pcm;
}

// --eval DIR: real speech. DIR/refs.tsv lines "name<TAB>reference"; audio in DIR/name.wav (16 kHz mono)
static int eval_dir(const char *dir)
{
    char p[8192], line[4096];
    snprintf(p, sizeof p, "%s/refs.tsv", dir);
    FILE *f = fopen(p, "r");
    if (!f) { perror(p); return 1; }
    static char hyp[8192];
    long err = 0, words = 0;
    double comp = 0, audio = 0, fin_sum = 0, fin_max = 0;
    int clips = 0;
    while (fgets(line, sizeof line, f)) {
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = 0;
        char *ref = tab + 1;
        ref[strcspn(ref, "\n")] = 0;
        snprintf(p, sizeof p, "%s/%s.wav", dir, line);
        int n = 0;
        int16_t *pcm = read_wav16(p, &n);
        if (!pcm) { fprintf(stderr, "skip %s\n", p); continue; }
        const asr_res_t a = asr_run(pcm, n, hyp, sizeof hyp);
        free(pcm);
        int nref;
        const int e = edits(ref, hyp, &nref);
        err += e; words += nref; clips++;
        comp += a.rtf * a.audio_s; audio += a.audio_s;
        fin_sum += a.finish_ms; if (a.finish_ms > fin_max) fin_max = a.finish_ms;
        printf("EVAL %s | %d/%d | %.2f s | RTF %.3f | finish %.0f ms\n  REF: %s\n  HYP: %s\n", line, e, nref, a.audio_s, a.rtf,
               a.finish_ms, ref, hyp);
    }
    fclose(f);
    printf("EVAL_TOTAL | %d clips, %.1f s | WER %.4f (%ld / %ld) | RTF %.3f | finish mean %.0f max %.0f ms | VmHWM %ld KB\n", clips,
           audio, (double)err / words, err, words, comp / audio, fin_sum / clips, fin_max, status_kb("VmHWM"));
    return 0;
}

typedef struct { double tts_c, tts_a, asr_c, asr_a, fin_max, fin_sum; int err, words; } pass_t;

static pass_t selftest(int verbose, const char *wav_dir, FILE *dump)
{
    static int16_t pcm24[SPK_RATE * 10], pcm16[IO_RATE * 10];
    static char hyp[1024];
    pass_t P = {0};
    for (int i = 0; i < SELFTEST_N; i++) {
        sink_t sink = {.buf = pcm24, .cap = SPK_RATE * 10};
        const double tc = tts_render(SELFTEST[i], &sink);
        const int n24 = sink.n < sink.cap ? sink.n : sink.cap;
        if (dump) fwrite(pcm24, 2, n24, dump);
        rs_t rs;
        rs_init(&rs);
        const int n16 = rs_run(&rs, pcm24, n24, pcm16, IO_RATE * 10);
        const asr_res_t a = asr_run(pcm16, n16, hyp, sizeof hyp);
        int nref;
        const int e = edits(SELFTEST[i], hyp, &nref);
        P.tts_c += tc; P.tts_a += n24 / (double)SPK_RATE;
        P.asr_c += a.rtf * a.audio_s; P.asr_a += a.audio_s;
        P.fin_sum += a.finish_ms; if (a.finish_ms > P.fin_max) P.fin_max = a.finish_ms;
        P.err += e; P.words += nref;
        if (verbose)
            printf("LOOP %d | WER %.2f | tts RTF %.3f (g2p %.1f ms) | asr RTF %.3f | finish %.1f ms | audio %.2f s\n  REF: %s\n  HYP: %s\n",
                   i + 1, (double)e / nref, tc / (n24 / (double)SPK_RATE), s_g2p_ms, a.rtf, a.finish_ms, n24 / (double)SPK_RATE,
                   SELFTEST[i], hyp);
        if (wav_dir) {
            char p[512];
            snprintf(p, sizeof p, "%s/L%d_24k.wav", wav_dir, i + 1);
            save_wav(p, pcm24, n24, SPK_RATE);
            snprintf(p, sizeof p, "%s/L%d_16k.wav", wav_dir, i + 1);
            save_wav(p, pcm16, n16, IO_RATE);
        }
    }
    return P;
}

int main(int argc, char **argv)
{
    const char *asr_path = "models/oido_v2b.tnm", *lm_path = "models/oido_v2.tlm", *tts_path = "models/tvoca.bin",
               *phon_path = "models/phonemizer_trim.bin", *wav_dir = NULL, *dump_path = NULL, *eval = NULL;
    int beam = 2, topk = 3, threads = 1, chunk = 0, left = 0;
    double sustain = 0;
    int first_audio = 1;
    const char *only = NULL, *only_dir = NULL;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--asr") && v) asr_path = argv[++i];
        else if (!strcmp(a, "--lm") && v) lm_path = argv[++i];
        else if (!strcmp(a, "--tts") && v) tts_path = argv[++i];
        else if (!strcmp(a, "--phon") && v) phon_path = argv[++i];
        else if (!strcmp(a, "--beam") && v) beam = atoi(argv[++i]);
        else if (!strcmp(a, "--topk") && v) topk = atoi(argv[++i]);
        else if (!strcmp(a, "--threads") && v) threads = atoi(argv[++i]);
        else if (!strcmp(a, "--sustain") && v) sustain = atof(argv[++i]);
        else if (!strcmp(a, "--wav") && v) wav_dir = argv[++i];
        else if (!strcmp(a, "--dump") && v) dump_path = argv[++i];
        else if (!strcmp(a, "--no-lm")) lm_path = NULL;
        else if (!strcmp(a, "--chunk") && v) chunk = atoi(argv[++i]);
        else if (!strcmp(a, "--left") && v) left = atoi(argv[++i]);
        else if (!strcmp(a, "--utterance")) s_utterance = 1;
        else if (!strcmp(a, "--eval") && v) eval = argv[++i];
        else if (!strcmp(a, "--no-first-audio")) first_audio = 0;
        else if (!strcmp(a, "--only") && v) { only = argv[++i]; if (!strcmp(only, "asr") && i + 1 < argc) only_dir = argv[++i]; }
        else { fprintf(stderr, "unknown option %s (see the header of pi_voice_bench.c)\n", a); return 2; }
    }
    if (threads >= 2) {
        setenv("TV_THREADS", "2", 1);
        pthread_create(&g_thr, NULL, asr_helper, NULL);
        tasr_parallel = par_for;
    }
    printf("CONFIG | asr %s | lm %s | beam %d top-k %d | tts %s | phon %s | threads %d | kernels %s\n", asr_path,
           lm_path ? lm_path : "none", beam, topk, tts_path, phon_path, threads,
#ifdef TV_REF_KERNELS
           "tiny-voca reference (QACC emulation)"
#else
           "tiny-voca int32"
#endif
    );
    const long rss0 = status_kb("VmRSS");

    // ---- load (timed like the firmware's boot log)
    double t0 = now_s();
    size_t msz, lsz, tsz, psz;
    const void *mb = map_file(asr_path, &msz);
    tasr_nemo_t *nm = tasr_nemo_load(mb, msz);
    if (!nm) { fprintf(stderr, "cannot load %s\n", asr_path); return 1; }
    s_nm = nm;
    if (!s_utterance && !tasr_nemo_stream_supported(nm)) { fprintf(stderr, "%s is not a streaming model (use --utterance)\n", asr_path); return 1; }
    tasr_decoder_t *dec = NULL;
    if (lm_path) {
        tasr_lm_t *lm = tasr_lm_load(map_file(lm_path, &lsz), lsz);
        if (!lm) { fprintf(stderr, "cannot load LM %s\n", lm_path); return 1; }
        tasr_lm_to_ram(lm);
        dec = tasr_decoder_create(lm, 1025, beam, topk, tasr_lm_weight(lm, 0.3f), tasr_lm_bonus(lm, 0.5f));
    }
    s_dec = dec;
    s_stream = s_utterance ? NULL : tasr_nemo_stream_new(nm, chunk, left, dec);
    if (!s_utterance && !s_stream) { fprintf(stderr, "stream alloc failed\n"); return 1; }
    tasr_nemo_place_weights(nm, (size_t)1 << 30);  // copy every weight to RAM, as PSRAM placement on the board
    const double t_asr = now_s() - t0;
    t0 = now_s();
    tv_kernels_init();
    if (tv_model_init(&s_tv, map_file(tts_path, &tsz), tsz)) { fprintf(stderr, "tts model: %s\n", s_tv.error); return 1; }
    const void *pd = map_file(phon_path, &psz);
    if (phon_init(pd, psz)) { fprintf(stderr, "phonemizer: %s\n", phon_error()); return 1; }
    const double t_tts = now_s() - t0;
    rs_build();
    if (eval) return eval_dir(eval);
    printf("LOAD | asr+lm %.0f ms | tts+phonemizer %.0f ms | RSS %ld -> %ld KB\n", t_asr * 1e3, t_tts * 1e3, rss0,
           status_kb("VmRSS"));

    // ---- first audio for the reply the README times ("Hello! Meow! I heard: hello.")
    if (first_audio) {
        static int16_t buf[SPK_RATE * 10];
        sink_t sink = {.buf = buf, .cap = SPK_RATE * 10};
        const char *reply = "Hello! Meow! I heard: hello.";
        tts_render(reply, &sink);  // warm-up (page faults, caches)
        sink = (sink_t){.buf = buf, .cap = SPK_RATE * 10};
        const double c = tts_render(reply, &sink);
        printf("FIRST_AUDIO | \"%s\" | first sample %.0f ms | 250 ms buffered (playback start) %.0f ms | audio %.2f s | RTF %.3f\n",
               reply, (sink.t_first - sink.t0) * 1e3, (sink.t_lead - sink.t0) * 1e3, sink.n / (double)SPK_RATE,
               c / (sink.n / (double)SPK_RATE));
    }

    // ---- one stage alone, for instruction counting (valgrind): load | tts | asr DIR (L<n>_16k.wav from --wav)
    if (only) {
        static int16_t buf[SPK_RATE * 10];
        static char hyp[1024];
        double audio = 0;
        for (int i = 0; i < SELFTEST_N && strcmp(only, "load"); i++) {
            if (!strcmp(only, "tts")) {
                sink_t sink = {.buf = buf, .cap = SPK_RATE * 10};
                tts_render(SELFTEST[i], &sink);
                audio += sink.n / (double)SPK_RATE;
            } else if (only_dir) {
                char p[512];
                snprintf(p, sizeof p, "%s/L%d_16k.wav", only_dir, i + 1);
                FILE *f = fopen(p, "rb");
                if (!f) { perror(p); return 1; }
                fseek(f, 44, SEEK_SET);  // save_wav's header
                const int n = (int)fread(buf, 2, SPK_RATE * 10, f);
                fclose(f);
                asr_run(buf, n, hyp, sizeof hyp);
                audio += n / 16000.0;
                printf("  HYP: %s\n", hyp);
            }
        }
        printf("ONLY %s | audio %.3f s\n", only, audio);
        return 0;
    }

    // ---- self-test (8 phrases)
    FILE *dump = dump_path ? fopen(dump_path, "wb") : NULL;
    pass_t P = selftest(1, wav_dir, dump);
    if (dump) fclose(dump);
    printf("SELFTEST | loopback WER %.3f (%d errors / %d words) | tts RTF %.3f | asr RTF %.3f | finish mean %.1f max %.1f ms | QACC saturations %ld | audio %.2f s\n",
           (double)P.err / P.words, P.err, P.words, P.tts_c / P.tts_a, P.asr_c / P.asr_a, P.fin_sum / SELFTEST_N, P.fin_max,
           s_sat, P.asr_a);

    // ---- sustained run
    if (sustain > 0) {
        const double end = now_s() + sustain;
        for (int k = 1; now_s() < end; k++) {
            const double ts = now_s();
            pass_t Q = selftest(0, NULL, NULL);
            printf("SUSTAIN %d | t %.0f s | WER %.3f | tts RTF %.3f | asr RTF %.3f | finish max %.1f ms\n", k,
                   ts + (now_s() - ts) - (end - sustain), (double)Q.err / Q.words, Q.tts_c / Q.tts_a, Q.asr_c / Q.asr_a,
                   Q.fin_max);
            fflush(stdout);
        }
    }
    printf("MEM | VmHWM %ld KB | VmRSS %ld KB\n", status_kb("VmHWM"), status_kb("VmRSS"));
    return 0;
}
