// Audio on the Waveshare AMOLED-1.75: ES7210 mic ADC and ES8311 speaker DAC share one I2S port (full duplex, one
// clock). Both are opened once at boot at AUDIO_IO_RATE and never reconfigured. Capture is the ASR rate; TTS
// produces AUDIO_SPK_RATE and audio_spk_write resamples it to the I/O rate.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_IO_RATE 16000
#define AUDIO_MIC_RATE 16000
#define AUDIO_SPK_RATE 24000  // rate callers hand to audio_spk_write (tiny-voca output)

void audio_init(void);
// Start capture; a high-priority task fills the ring (mono int16, mic 1).
void audio_mic_start(void);
void audio_mic_stop(void);
// Read mono 16 kHz samples from the capture ring; returns samples read (0 on timeout).
int audio_mic_read(int16_t *out, int max_samples, int timeout_ms);
void audio_mic_flush(void);
void audio_spk_start(void);
void audio_spk_stop(void);
// Blocking write of mono int16 samples at AUDIO_SPK_RATE (resampled to the I/O rate).
void audio_spk_write(const int16_t *pcm, int n);
int audio_spk_errors(void);
void audio_set_volume(int vol);
// Diagnostics: RMS of the last capture block (after DC removal), and capture overflows.
float audio_mic_rms(void);
uint32_t audio_mic_overflows(void);

// Streaming AUDIO_SPK_RATE -> 16 kHz windowed-sinc resampler (also used by the loopback self-test).
#define AUDIO_RS_BUF 1024
typedef struct {
    int16_t buf[AUDIO_RS_BUF];
    int n, ipos, frac;
} audio_rs_t;
void audio_rs_init(audio_rs_t *r);
int audio_rs_run(audio_rs_t *r, const int16_t *in, int n, int16_t *out, int cap);  // returns samples written
