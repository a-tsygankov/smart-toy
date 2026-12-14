// tiny-voca kernels for Linux aarch64 (Raspberry Pi 4, Cortex-A72) and other hosts.
//
// Upstream ships two backends: ESP32-S3 PIE assembly and tv_kernels_ref.c, a portable C file that emulates the S3's
// 20-bit saturating QACC lanes with a compare on every multiply-accumulate. There is no NEON path.
//
// This backend accumulates in plain int32. When no QACC lane saturates (the engine requires 0 saturations), the sum is
// the same integer, so the output is identical; pi_voice_bench --check compares it with the reference backend sample
// for sample. The A72 is ARMv8.0: no SDOT, so the int8 products use SMULL/SADDW (NEON) or plain C elsewhere.
//
// tv_parallel2 runs its second job on a persistent helper thread when TV_THREADS=2 (the S3 firmware does the same on
// its second core). TV_THREADS=1 (default) is serial.
#include "tv_kernels.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(__aarch64__) || defined(__ARM_NEON)
#include <arm_neon.h>
#define TV_NEON 1
#endif

uint64_t tv_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + ts.tv_nsec / 1000;
}

void *tv_alloc(size_t n) {
    void *p = NULL;
    if (posix_memalign(&p, 16, n + 64)) {
        fprintf(stderr, "tv: out of memory (%zu bytes)\n", n);
        abort();
    }
    return p;
}
void tv_free(void *p) { free(p); }

// ---------------------------------------------------------------- helper thread for tv_parallel2
static int g_threads = 1;
static pthread_t g_thr;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv_go = PTHREAD_COND_INITIALIZER, g_cv_done = PTHREAD_COND_INITIALIZER;
static void (*g_fn)(void *);
static void *g_arg;
static unsigned g_go, g_done;

static void *helper(void *unused) {
    (void)unused;
    unsigned seen = 0;
    for (;;) {
        pthread_mutex_lock(&g_mu);
        while (g_go == seen) pthread_cond_wait(&g_cv_go, &g_mu);
        seen = g_go;
        void (*fn)(void *) = g_fn;
        void *arg = g_arg;
        pthread_mutex_unlock(&g_mu);
        fn(arg);
        pthread_mutex_lock(&g_mu);
        g_done = seen;
        pthread_cond_signal(&g_cv_done);
        pthread_mutex_unlock(&g_mu);
    }
    return NULL;
}

void tv_kernels_init(void) {
    static int started;
    if (started) return;
    started = 1;
    const char *t = getenv("TV_THREADS");
    g_threads = t && atoi(t) >= 2 ? 2 : 1;
    if (g_threads == 2 && pthread_create(&g_thr, NULL, helper, NULL)) g_threads = 1;
}

void tv_parallel2(void (*fn)(void *), void *a, void *b) {
    if (g_threads < 2) { fn(a); fn(b); return; }
    pthread_mutex_lock(&g_mu);
    g_fn = fn;
    g_arg = b;
    const unsigned ticket = ++g_go;
    pthread_cond_signal(&g_cv_go);
    pthread_mutex_unlock(&g_mu);
    fn(a);
    pthread_mutex_lock(&g_mu);
    while (g_done != ticket) pthread_cond_wait(&g_cv_done, &g_mu);
    pthread_mutex_unlock(&g_mu);
}

int tv_linear_prepare(tv_linear *L) { (void)L; return 0; }
void tv_linear_release(tv_linear *L) { (void)L; }

// ---------------------------------------------------------------- int8 linear, weights [Npad/16][K][16]
// acc[16] for one row t and one block of 16 outputs. Without saturation the chunked QACC sum with preloads
// (sum over chunks of (pre + dot_chunk) - pre) is just the full dot product.
static inline void block16(const int8_t *xt, const int8_t *wb, int K, int32_t acc[16]) {
#ifdef TV_NEON
    int32x4_t a0 = vdupq_n_s32(0), a1 = a0, a2 = a0, a3 = a0;
    for (int k = 0; k < K; k++) {
        const int8x16_t w = vld1q_s8(wb + (size_t)k * 16);
        const int8x8_t x = vdup_n_s8(xt[k]);
        const int16x8_t lo = vmull_s8(vget_low_s8(w), x), hi = vmull_s8(vget_high_s8(w), x);
        a0 = vaddw_s16(a0, vget_low_s16(lo));
        a1 = vaddw_s16(a1, vget_high_s16(lo));
        a2 = vaddw_s16(a2, vget_low_s16(hi));
        a3 = vaddw_s16(a3, vget_high_s16(hi));
    }
    vst1q_s32(acc, a0);
    vst1q_s32(acc + 4, a1);
    vst1q_s32(acc + 8, a2);
    vst1q_s32(acc + 12, a3);
#else
    for (int j = 0; j < 16; j++) acc[j] = 0;
    for (int k = 0; k < K; k++) {
        const int32_t xv = xt[k];
        const int8_t *w = wb + (size_t)k * 16;
        for (int j = 0; j < 16; j++) acc[j] += xv * w[j];
    }
#endif
}

typedef struct {
    const tv_linear *L;
    const int8_t *x;
    void *out;
    const tv_epilogue *e;
    int T, b0, b1;
} mm_job;

static void mm_run(void *p) {
    const mm_job *j = p;
    const tv_linear *L = j->L;
    const int K = L->K, N = L->N;
    int32_t acc[16];
    for (int b = j->b0; b < j->b1; b++) {
        const int8_t *wb = L->wq + (size_t)b * K * 16;
        const int nn = N - b * 16 < 16 ? N - b * 16 : 16;
        for (int t = 0; t < j->T; t++) {
            block16(j->x + (size_t)t * K, wb, K, acc);
            for (int i = 0; i < nn; i++) {
                const int n = b * 16 + i;
                tv_epilogue_put(j->e, j->out, (size_t)t * N + n, (float)acc[i] * (L->in_scale * L->ws[n]) + L->bias[n]);
            }
        }
    }
}

long tv_linear_run(const tv_linear *L, const int8_t *x, int T, void *out, const tv_epilogue *e) {
    const int nblocks = (L->N + 15) / 16;
    if (nblocks < 2 || g_threads < 2) {
        mm_job j = {L, x, out, e, T, 0, nblocks};
        mm_run(&j);
        return 0;
    }
    const int split = nblocks / 2;
    mm_job a = {L, x, out, e, T, 0, split}, b = {L, x, out, e, T, split, nblocks};
    tv_parallel2(mm_run, &a, &b);
    return 0;
}

void tv_dot_rows_i8(const int8_t *x, const int8_t *W, int N, int K, int32_t *out) {
    for (int n = 0; n < N; n++) {
        const int8_t *w = W + (size_t)n * K;
#ifdef TV_NEON
        int32x4_t s = vdupq_n_s32(0);
        for (int k = 0; k < K; k += 16) {
            const int8x16_t a = vld1q_s8(x + k), b = vld1q_s8(w + k);
            const int16x8_t p = vmull_s8(vget_low_s8(a), vget_low_s8(b));
            const int16x8_t q = vmull_s8(vget_high_s8(a), vget_high_s8(b));
            s = vpadalq_s16(s, p);
            s = vpadalq_s16(s, q);
        }
        out[n] = vaddvq_s32(s);
#else
        int32_t s = 0;
        for (int k = 0; k < K; k++) s += x[k] * w[k];
        out[n] = s;
#endif
    }
}
