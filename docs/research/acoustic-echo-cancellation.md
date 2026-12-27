# Acoustic echo cancellation — smart-toy research

Date: 2026-12-23. Proposed research, not a measured implementation. Companion to [embedded audio research](embedded-audio-and-esp32-optimizations.md) and [AEC implementation handoff](../handoffs/aec.md). Baseline 84b09dc. Preserve ADR 0011, front-link v1, C++ core and local stop/mute.

## Objective and existing implementation

Enable natural interruptions, short commands (стоп, нет, stop, no), conversation during playback and sing-along without self-recognition. The desktop already has DuplexEar and a synthetic-room bench. The physical board is hardware-duplex but is currently used half-duplex and sends MIC1. Do not equate desktop duplex tests with embedded acoustic validation.

## Signal model

Microphone y[n] = child[n] + h*x[n] + noise[n]. The playback reference x[n] drives an adaptive estimate of the acoustic path h; subtract the predicted echo and optionally suppress residual echo. Double-talk protection must preserve the near-end child. AEC cannot reconstruct clipped input or fully cancel nonlinear speaker distortion. Speaker gasket, acoustic isolation, unobstructed microphone ports and servo isolation are prerequisites for good physical performance.

```mermaid
flowchart LR
  TTS --> Player[Actual playback]
  Player --> DAC[ES8311]
  DAC --> Speaker
  Speaker --> Air[Acoustic path]
  Child --> Mic[Acoustic microphones]
  Air --> Mic
  DAC --> Ref[MIC3 analog reference]
  Mic --> ADC[ES7210 TDM]
  Ref --> ADC
  ADC --> Map[Verified channel mapping]
  Map --> AEC[Adaptive AEC and residual suppression]
  AEC --> VAD[Speech / singing detector]
  VAD --> Host[Existing host ASR and brain]
  Stop[Physical stop or mute] --> Player
  Stop --> VAD
```

The [Waveshare hardware reference](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75/blob/main/HARDWARE_REFERENCE.md) identifies MIC1 and MIC2 as acoustic microphones, MIC3 as analog playback reference, MIC4 unused. The BSP documents TDM order MIC1, MIC3, MIC2, MIC4; logical microphone/reference ordering differs. Confirm actual PCB revision, codec settings, sample rate, slots and gain on hardware. Existing standard I2S capture does not expose MIC3. Do not assume the same routing on XIAO or 1.75C. Compare analog reference with actual rendered digital PCM, including gain, underrun silence and clock alignment. Analog reference cannot compensate for every downstream amplifier/speaker nonlinearity.

## Published ESP-SR resource comparison

[Standalone AEC documentation](https://docs.espressif.com/projects/esp-sr/en/latest/acoustic_echo_cancellation/README.html), ESP32-S3 at 240 MHz, 16 kHz. Figures are manufacturer-reported, not measured on smart-toy; buffers excluded. Verify exact SDK/model version and benchmark configuration before implementation.

| Mode | Mics | Internal RAM KB | PSRAM KB | Frame ms | CPU time / one core |
|---|---:|---:|---:|---:|---:|
| FD low cost | 1 | 12.4 | 106 | 32 | 20.3% |
| FD low cost | 2 | 12.4 | 176 | 32 | 40.3% |
| DR low cost | 1 | 0.2 | 132 | 32 | 19.0% |
| DR low cost | 2 | 0.2 | 254 | 32 | 30.0% |
| AECNet1 | 1 | 14.2 | 868 | 64 | 53.7% |
| AECNet1 | 2 | 28.2 | 1695 | 64 | 97.2% |

[Complete AFE documentation](https://docs.espressif.com/projects/esp-sr/en/latest/audio_front_end/README.html) gives approximately 47.6% / 936 KB PSRAM for one-mic FD and 89.4% / 1259 KB PSRAM for two-mic FD in its high-performance configuration. Both use about 46 KB internal RAM. These configurations are not identical functionality or quality tests; CPU figures are not whole-device utilization.

**Revised recommendation:** start standalone FD one mic plus reference; compare FD two mic, AECNet1 one mic and complete AFE only after baseline. DR is lower priority because standalone DR lacks the nonlinear residual suppression of FD. Complete AFE is valuable for integrated wake word, VAD and noise suppression; do not assume it is required for initial AEC. Two-mic neural mode leaves little single-core headroom. Measure combined scheduling with Wi-Fi, screen, codec, TLS and motors.

## Library comparison

| Backend | Platform | Role / tradeoff |
|---|---|---|
| DuplexEar | existing desktop | regression baseline, no new dependency |
| ESP-SR FD | S3 | preferred first embedded candidate, native reference |
| ESP-SR AECNet1 | S3 | experimental neural residual suppression; more CPU, frame delay |
| ESP-SR AFE | S3 | integrated wake/VAD/NS experiment |
| SpeexDSP | desktop, possible S3 | portable C API, explicit synchronized reference, fixed-point option |
| WebRTC AEC3 | desktop/house/ARM | mature alternative; native build integration and reverse-stream timing |
| XiaoZhi | ESP32 | reference for AFE routing and tasks, not firmware replacement |
| Microsoft AEC Challenge | offline research | datasets and evaluation; not a drop-in embedded engine |

SpeexDSP example: speex_echo_state_init(320, 3200), set sampling rate to 16000, then speex_echo_cancellation(state, mic, reference, clean). This is a 20 ms frame / 200 ms filter-tail experiment, not a validated setting. WebRTC APM typically takes 10 ms blocks and separate capture/reverse streams. For ESP-SR use the pinned esp_aec.h API and query frame size rather than hardcoding the table. Investigate version/license/redistribution and platform compatibility before adoption.

## Processing profiles

| Activity | Starting mode | Goal |
|---|---|---|
| Conversation | FD low cost, NORMAL residual suppression; compare AGGR | clear words and natural interruption |
| Singing | FD low cost, NORMAL, separate vocal detector | preserve sustained notes and quiet child singing |
| Listening without playback | keep reference continuity / bypass after echo tail if validated | preserve ASR accuracy |
| Difficult echo | AECNet1 experiment | suppress residual interference |

Compare NORMAL/AGGR/VERYAGGR where supported; stronger suppression can damage near-end audio. Singing requires separate evaluation; speech VAD is not a reliable singing detector. Switch modes only at controlled boundaries; reset/convergence and artifacts must be tested. Background TV is not the toy's playback reference, so AEC alone cannot identify a child or eliminate arbitrary noise.

## Integration options

A: embedded AEC -> clean mono stream -> existing host ASR; preferred for local interruption and shared-clock reference. B: synchronized raw mic/reference -> host AEC; useful diagnostic/desktop alternative; only in authorized bench mode, not production streaming by default. C: embedded AEC plus optional host enhancement; do not cascade two echo cancellers without measured gain. Explicitly negotiate AEC capability after verification; preserve legacy half-duplex.

At 16 kHz, 32 ms = 512 samples/channel (1024 bytes PCM16); 64 ms = 1024 (2048 bytes). Current wire frame is 20 ms / 320 samples. Preallocated sample-counted reblocking must bridge arbitrary frame sizes without dropping samples or drifting; test partial blocks, discontinuity, reset, generation changes. Record actual capture/render timestamps and hardware sample counters. No reference from queued but unplayed audio. Preserve stop/mute as independent local reflex. A mute must prohibit outbound or retained audio and wake detection even if shared I2S clocks continue running.

## AEC Lab and evaluation

Expand bench/duplex rather than creating a competing simulator. Import aligned WAV fixtures (reference, raw microphones, optional isolated near-end and clean output); preserve sample rate, alignment, board and gain metadata. Synthetic generator varies echo delay, room impulse response, drift, child-to-echo ratio, clipping, noise, motor interference and changing acoustic path. Support licensed Microsoft AEC Challenge fixtures. Never upload real child audio in diagnostics by default. Compare identical inputs, backend versions, frame sizes and parameters. Capture actual board output for ESP-SR if host binaries unavailable. Lab UI should allow aligned waveform comparison, synchronized playback of raw/reference/clean, parameter sweep, metrics table and JSON export; no fake metrics.

ERLE = 10 log10(input echo power / residual echo power), measured on echo-only windows; 20 dB means 1% residual power. Do not use ERLE alone during double-talk. Measure near-end attenuation/distortion, ASR WER and exact name accuracy RU/EN, missed interruptions, false self-turns, first-syllable loss, singing preservation, p50/p95/p99 algorithm latency, CPU/core, memory/stack, energy and thermals. Separate acoustic improvement from end-to-end ASR improvement.

Suggested initial gates (not measured results): median ERLE >=15 dB in controlled nonclipping echo-only cases; >=90% scripted interruption detection; zero self-turns in fixed negative fixture; p95 local stop <=100 ms, detection-to-silence <=250 ms; no material near-end recognition regression vs near-end-only baseline (initial WER delta <=2 percentage points on defined corpus, review short commands separately). Thresholds must be tuned on development data and evaluated on held-out fixtures. Physical child speech, singing and plush acoustic performance remain unvalidated. No production enablement based solely on synthetic fixtures.

## References
- [ESP-SR standalone AEC API, sample recordings, benchmarks](https://docs.espressif.com/projects/esp-sr/en/latest/acoustic_echo_cancellation/README.html)
- [ESP-SR AFE](https://docs.espressif.com/projects/esp-sr/en/latest/audio_front_end/README.html), [source](https://github.com/espressif/esp-sr)
- [Waveshare board](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75), [XiaoZhi routing issue 2229](https://github.com/78/xiaozhi-esp32/issues/2229), [XiaoZhi source](https://github.com/78/xiaozhi-esp32)
- [SpeexDSP](https://github.com/xiph/speexdsp), [echo API](https://www.speex.org/docs/api/speex-api-reference/group__SpeexEchoState.html)
- [WebRTC Audio Processing](https://webrtc.googlesource.com/src/+/refs/heads/main/api/audio/audio_processing.h)
- [Microsoft AEC Challenge](https://github.com/microsoft/AEC-Challenge)
- [ADR 0011](../adr/0011-talking-over-the-toy.md), [duplex bench](../../bench/duplex/README.md), [front-link](../protocols/front-link-v1.md), [ADR 0015](../adr/0015-performance-log.md)

No dependencies installed, code executed or physical measurements made for this report. Published figures carried forward from the preceding research; confirm them against pinned releases.
