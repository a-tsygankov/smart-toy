/* Host reference run of sanoTTS (upstream arduino/src, reference kernels): phoneme ids -> 22.05 kHz WAV.
 * Used to tell device-port bugs from model behaviour. Build: tools/host/build.sh
 *   host_tts OUT.wav ID ID ID ...      prints samples and seconds */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "snt_tts.h"
#include "snt_port.h"

void snt_par_run(snt_par_fn f, int n, void *ctx) { f(0, n, ctx); }
int snt_scratch_id(void) { return 0; }
int64_t snt_now_us(void) { return 0; }

static void *load(const char *p) {
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    void *b = malloc(n); if (fread(b, 1, n, f) != (size_t)n) exit(1); fclose(f); return b;
}
typedef struct { short *pcm; int n, cap; } sink_t;
static int cb(const float *x, int n, void *u) {
    sink_t *s = u;
    for (int i = 0; i < n && s->n < s->cap; i++) {
        float v = x[i] * 32767.f; s->pcm[s->n++] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    return 0;
}
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    int n = argc - 2; int32_t *ids = malloc(4 * n);
    for (int i = 0; i < n; i++) ids[i] = atoi(argv[i + 2]);
    snt_config c = {0};
    c.front_blob = load("models/front_q8.bin"); c.dec_blob = load("models/model_q8.bin");
    c.arena_size = 64u << 20; c.arena = aligned_alloc(16, c.arena_size);
    sink_t s = {malloc(2 * 22050 * 60), 0, 22050 * 60};
    snt_stats st = {0};
    int rc = snt_synthesize(&c, ids, n, cb, &s, &st);
    FILE *f = fopen(argv[1], "wb");
    struct __attribute__((packed)) { char a[4]; unsigned sz; char b[8]; unsigned fs; unsigned short fmt, ch; unsigned rate, br; unsigned short al, bits; char d[4]; unsigned ds; }
      h = {"RIF", 36 + 2 * s.n, "WAVEfmt", 16, 1, 1, 22050, 44100, 2, 16, "dat", 2 * s.n};
    memcpy(h.a, "RIFF", 4); memcpy(h.b, "WAVEfmt ", 8); memcpy(h.d, "data", 4);
    fwrite(&h, sizeof h, 1, f); fwrite(s.pcm, 2, s.n, f); fclose(f);
    printf("HOST | ids %d | rc %d | frames %d | samples %d (%.2f s)\n", n, rc, st.frames, s.n, s.n / 22050.0);
    return rc;
}
