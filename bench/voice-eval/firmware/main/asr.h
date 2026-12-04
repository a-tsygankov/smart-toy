// On-device open-vocabulary English speech recognition (Oído v2 streaming Conformer-CTC + GRU LM beam search).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    float audio_s;          // utterance audio fed to the recognizer
    float finish_ms;        // compute after the end of speech (or Answer press) until the final text
    float rtf;              // total recognizer compute / audio duration
    float hang_ms;          // configured end-of-speech silence
    bool forced;            // ended by the Answer button rather than by a pause
    bool empty;             // nothing recognized
} asr_result_t;

typedef void (*asr_partial_cb)(const char *text);
typedef void (*asr_final_cb)(const char *text, const asr_result_t *r);
typedef void (*asr_speech_cb)(bool speaking);

// Load model + LM from flash partitions. internal_reserve: internal SRAM to leave for the rest of the app;
// psram_reserve: PSRAM to leave free after weights are placed.
bool asr_init(size_t internal_reserve, size_t psram_reserve);
void asr_set_callbacks(asr_partial_cb partial, asr_final_cb final, asr_speech_cb speech);
void asr_start(void);    // start a listening session (mic must already be running)
void asr_answer(void);   // finish now, without waiting for the pause
void asr_cancel(void);   // drop everything, no final callback
bool asr_active(void);
void asr_set_hang_ms(int ms);
int asr_get_hang_ms(void);
// Offline check: transcribe 16 kHz PCM synchronously (used by the TTS->ASR loopback self-test).
void asr_transcribe_pcm(const int16_t *pcm, int n, char *out, int outlen, float *rtf);
const char *asr_model_name(void);
// Audio of the last finished utterance (16 kHz), valid until the next asr_start().
int asr_last_audio(const int16_t **pcm);
