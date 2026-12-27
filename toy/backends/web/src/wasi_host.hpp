// What the program around the toy's WebAssembly supplies when there is no
// browser: the Rust simulator (backends/rust/src/host.rs implements these).
// Text is UTF-8 with a final zero. Buffers the program returns come from this
// module's malloc and are freed here.
#pragma once

#include <cstdint>

#include "toy/brain/voice_effects.hpp"
#include "toy/brain/voices.hpp"

#define EMSCRIPTEN_KEEPALIVE __attribute__((used, visibility("default")))
#define TOY_HOST(name) __attribute__((import_module("toy_host"), import_name(name)))

constexpr int kHostVoiceBusy = -1;  // still being made
constexpr int kHostVoiceNone = -2;  // no voice, or it failed: babble instead

extern "C" {

// Blocks the calling thread. Returns the HTTP status, or 0 and the reason in
// *out. The program adds the keys and refuses hosts it does not know.
TOY_HOST("http") int host_http(const char* method, const char* url, const char* body, int timeoutMs, char** out,
                               int* retryAfterSec);
TOY_HOST("transcribe") char* host_transcribe(const int16_t* pcm, int count, uint32_t rate, const char* lang);
TOY_HOST("voice_start") void host_voice_start(const char* text, const char* lang, uint32_t rate);
// Samples ready, kHostVoiceBusy or kHostVoiceNone.
TOY_HOST("voice_poll") int host_voice_poll();
TOY_HOST("voice_read") void host_voice_read(int16_t* out, int count);
TOY_HOST("voice_cancel") void host_voice_cancel();
// Seconds to add to UTC for the local time now.
TOY_HOST("utc_offset") int host_utc_offset();

}  // extern "C"
