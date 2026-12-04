// Evaluation recordings (WAV + CSV) on the microSD card. Everything is a no-op without a card.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    FILE *f;
    char *buf;
    int rate;
    uint32_t samples;
} rec_wav_t;

bool rec_init(void);
bool rec_enabled(void);
int rec_next_turn(void);                                     // 0 when recording is off
void rec_path(char kind, int turn, char *out, size_t cap);   // kind: 'U' heard, 'R' reply, 'L' loopback
rec_wav_t *rec_wav_open(const char *path, int rate);         // 16-bit mono
void rec_wav_write(rec_wav_t *w, const int16_t *pcm, int n);
void rec_wav_close(rec_wav_t *w);
void rec_wav_save(const char *path, const int16_t *pcm, int n, int rate);
void rec_log(const char *fmt, ...);                         // appends one line to LOG.CSV
