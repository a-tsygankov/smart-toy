// On-device English TTS: dizione phonemizer + tiny-voca int8 neural voice (F2, female, 24 kHz = AUDIO_SPK_RATE).
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float first_audio_ms;   // tts_speak() call -> first sample handed to the speaker
    float audio_s;          // seconds of speech produced
    float synth_s;          // seconds spent in G2P + synthesis
    float rtf;              // synth_s / audio_s
    int chunks, underruns;
    bool cancelled;
} tts_result_t;

typedef void (*tts_done_cb)(const tts_result_t *r);

#include <stddef.h>
// Call first thing at boot: maps the model and builds its internal-SRAM tables before anything fragments the heap.
bool tts_reserve(void);
bool tts_init(void);
void tts_set_done_cb(tts_done_cb cb);
void tts_speak(const char *text);  // asynchronous; opens the speaker, calls done_cb when finished or stopped
void tts_stop(void);
void tts_print_ids(const char *text);  // diagnostics: phoneme ids for a text
// Record the next tts_speak() output to this WAV path (NULL: do not record).
void tts_set_record(const char *path);
bool tts_busy(void);
void tts_set_profile(bool on);  // print the engine's time per stage after each chunk
// Synchronous render without playback (self-test). Returns samples at AUDIO_SPK_RATE written to out.
int tts_render(const char *text, int16_t *out, int cap, float *rtf);
