# Embedded audio research: AEC, buffering, wake words, Opus and ESP32 performance

Date: 2026-12-23. Research proposal; no firmware changes, device flashes or physical measurements. Smart-toy baseline [84b09dc](https://github.com/a-tsygankov/smart-toy/tree/84b09dcdf09a760b2b32c34def0d249ecfec0fe6). Preserve C++17 core, HAL, BrainLink, front-link v1 and offline reflexes. Focus on the existing round Waveshare ESP32-S3-Touch-AMOLED-1.75 (not the 1.75C); verify actual board revision before changes. XIAO ESP32S3 Sense is a separate hardware profile, not assumed to expose the same reference.

## 1. Executive findings

**Follow-up decision proposal:** [Dedicated AEC research](acoustic-echo-cancellation.md) and [AEC implementation plan](../handoffs/aec.md) refine AUD-01/02/03/07/08. Start with standalone ESP-SR FD (one microphone plus verified reference), then compare complete AFE, two-mic FD and AECNet1. The more detailed AEC handoff takes precedence over the preliminary AFE-first ordering below; no accepted ADR is changed.
- First priority: enable and verify the existing board's analog playback-reference input, then compare standalone ESP-SR FD, complete AFE, existing DuplexEar and desktop AEC alternatives. Do not advertise AEC capability until verified.
- Second priority: instrument and harden existing queues, local stop, mic privacy and sample-clock alignment; do not increase latency by simply enlarging queues.
- Third: test WakeNet integrated with AFE, then microWakeWord for a custom RU/EN phrase. A child-configurable arbitrary nickname is not automatically a trained wake word.
- Fourth: negotiate optional 16 kHz mono Opus (front-link already reserves kind 2); PCM remains default until quality, CPU, latency and battery measurements favor compression. Keep WebSocket.
- Preserve audio ownership and physical mute independent of network, model and display. No raw audio telemetry or unattended cloud upload.

## 2. Repository baseline and hardware opportunity
| Area | Current implementation |
|---|---|
| Board | ES8311 playback, ES7210 capture, shared I2S clocks; 16 kHz; board.cpp uses standard I2S and reads two interleaved samples, sends only first channel after DC removal |
| Tasks | app_main.cpp pins speaker/mic to core 1; 20 ms blocks; 16-entry mic queue, zero-wait enqueue; socket receives downlink into Playout |
| Wire | PCM16LE mono 16 kHz, 20 ms, 640 bytes per frame; TCP_NODELAY; kind 2 reserved |
| Playout | 60 ms prebuffer, 300 ms host pacing target, 2 s hard capacity; status 100 ms |
| Echo | Desktop DuplexEar and VoiceDetector; board advertises hardware duplex but not AEC; host normally half-duplex |
| Dependencies | ESP-IDF >=5.5, esp_codec_dev, esp_websocket_client; display uses internal DMA strips |
| Diagnostics | heap/PSRAM status; ADR 0015 performance log; board CPU/load not fully measured |

The [manufacturer hardware reference](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75/blob/main/HARDWARE_REFERENCE.md#i2s-audio-interface) identifies MIC1/MIC2 as acoustic microphones, MIC3 as ES8311 analog playback reference and MIC4 as unconnected. Its maintained BSP uses four-slot TDM RX and documents serialized order **MIC1, MIC3, MIC2, MIC4**. This is not the same as AFE logical MMR order. The BSP voice profile is 24 kHz; smart-toy is 16 kHz. Validate slot routing, bit clocks and codec register settings against exact BSP and hardware; do not simply change channel count or assume the third serialized sample is reference. The current mono/two-channel path does not expose the reference. [XiaoZhi issue #2229](https://github.com/78/xiaozhi-esp32/issues/2229) describes the same board's slot-to-MMR integration problem; treat issue as corroborating evidence, not proof a particular patch is merged. The official board has ESP32-S3R8, 8 MB PSRAM and 16 MB flash. Confirm available partition and OTA space, not just total flash.

## 3. Echo cancellation (AEC)
Acoustic echo is toy speech captured by its own microphones. AEC estimates the path from a time-aligned playback reference to the captured signal and subtracts the predicted echo. It is not merely VAD or noise suppression. AEC cannot fully undo clipping, speaker distortion or acoustic feedback. Double-talk (child and toy together) must preserve near-end speech. Speaker volume, plush enclosure, placement and motor noise change the path.

```mermaid
flowchart LR
  Net[Downlink PCM or Opus] --> Dec[Decode and playout]
  Dec --> DAC[ES8311 and speaker]
  DAC --> Air[Acoustic path]
  Air --> Mic[Two microphones]
  DAC --> Ref[Analog reference MIC3]
  Mic --> ADC[ES7210 TDM capture]
  Ref --> ADC
  ADC --> Map[Slot mapping and 16 kHz framing]
  Map --> AFE[ESP-SR AFE AEC VAD WakeNet]
  AFE --> Enc[Clean mono PCM or Opus]
  Enc --> Host[Existing BrainLink and recognizer]
  Stop[Local mute / stop] --> Dec
  Stop --> Enc
```

### Candidates
| Candidate | Location | Strength | Limitations / disposition |
|---|---|---|---|
| ESP-SR standalone FD | S3 | lightweight AEC with hardware-aligned reference | first experiment, one microphone; see dedicated AEC report |
| ESP-SR AFE FD | S3 | integrated AEC/VAD/WakeNet; hardware-aligned reference | follow-up comparison, memory and contention |
| Existing DuplexEar | desktop | already integrated; deterministic simulator tests | retain baseline and fallback for non-AEC devices; sensitive to clipping/clock drift |
| WebRTC APM/AEC3 | house/desktop | mature real-time echo processing with render reference | larger native dependency; network playout timing must be known; not first S3 candidate |
| SpeexDSP echo canceller | house or embedded experiment | lightweight C library, explicit reference, fixed-point option | integration/quality needs comparison; no proven board result |
| Half-duplex + local stop | device | predictable, works without AEC | retain fail-safe; not natural conversation |

ESP-SR AFE documentation supports M/R channel declarations and queried feed/fetch frame sizes. Feed the exact expected signed 16-bit interleaved data, not arbitrary 320-sample blocks. Reblock cleaned output to existing 20 ms transport frames. Use MR (one mic plus reference) first, MMR next, and measure. No cascading host AEC on already cleaned signal by default. If analog reference unreliable, test actual rendered digital PCM including gain and silence as an alternative, with measured delay. Use a sample counter and monotonic timestamps across capture/render. Reference must reflect playback, not queued network audio. Reset or re-align on stream restart, underrun and route change.

### Published resource indication (not board measurements)
[ESP-SR current AFE resource table](https://docs.espressif.com/projects/esp-sr/en/latest/audio_front_end/README.html) reports on S3 @240 MHz, high-performance configuration: one-mic FD ~46 KB internal RAM, ~936 KB PSRAM and 47.6% of one core's processing time; two-mic FD ~46 KB internal, ~1259 KB PSRAM and 89.4% of one core. Feed/fetch percentages summed; not total firmware load, and not proof either configuration runs acceptably alongside AMOLED, Wi-Fi and Opus. Test current ESP-SR v3 API versus a pinned compatible v2 release (registry lists v3.0.0; avoid mixing V2/V3 examples). Strip unused models and components, record exact versions, licenses and binary partition sizes.

### AEC protocol and safety
Existing front-link distinguishes hardware full_duplex from aec. Only advertise aec after init/self-check and validated route; capability downgrade on failure. Host must explicitly negotiate duplex; retain old half-duplex peers. Use local VAD/barge-in event to duck or silence speaker promptly; host determines whether utterance changes game. Do not count echo or silence as child turns. Local stop/mute takes precedence; flush speaker, decoder and DMA according to measured hardware behavior. Use playback generation IDs internally and negotiate stream identifiers on wire if needed; discard late frames from canceled generation. When muted, disable local wake detection/capture as permitted by shared-clock driver; at minimum ensure no samples leave device or enter retained cache. Display unambiguous mic/wake status, including listening during playback (ADR 0011 follow-up). Test before accepting real child data.

## 4. Audio buffering and transport
Existing 60 ms prebuffer and 300 ms host pacing target are sensible. The 2-second capacity is a hard safety bound, not desired latency. At 16 kHz mono PCM16, 32 bytes/ms:
| Duration | Mono PCM | 3-channel AFE input |
|---|---:|---:|
| 20 ms | 640 B | 1920 B |
| 60 ms | 1920 B | 5760 B |
| 120 ms | 3840 B | 11520 B |
| 300 ms | 9600 B | 28800 B |
| 2 s | 64000 B | 192000 B |

Propose fixed-capacity rings/block pool, preallocated DMA-capable buffers, no heap allocation or network blocking in hot capture/render loops. Maintain sample counts, queue high-water, deadline miss, dropped frames, discontinuities, oldest-frame age, under/overruns and per-stream generation. Current 16 mic blocks represent 320 ms maximum backlog; audit enqueue failures and stale frames, report gaps, abort/repair incomplete turns rather than silently treating truncated speech as complete. Flush capture queues on mute, turn end, disconnect and new generation; never replay an obsolete microphone block into a new turn.

Adaptive playout experiment: start at 60 ms, test 40/60/80/120 ms, bounded increases on underruns and decrease after stable playback; never allow more buffering to delay stop. Host paces based on queue feedback and playback counters, not wall-clock guess. Use silence on underrun; record discontinuity for AEC alignment. Separate capture, codec, socket and playout workers with bounded queues. A priority stop control must remain responsive even when TCP data backs up; local stop does not await host. TCP head-of-line blocking can stall delivery; Opus reduces traffic but cannot remove TCP retransmission delay. Keep wire format backward compatible, sequence per stream, validate length/format before allocation, use negotiated max frame sizes. Network impairment tests (Linux tc netem or controlled proxy): latency, burst jitter, bandwidth cap, reconnect and stalled reader. Do not silently drop acknowledged P01 durable turns; streaming gaps must be explicit and durable-turn digest semantics remain intact.

## 5. Wake-word detection
| Candidate | Strength | Risks / choice |
|---|---|---|
| WakeNet 9/10 family via ESP-SR | native integrated AFE and offline detection; reference-aware | default experiment; verify phrase availability, license/authorization and child RU/EN accuracy |
| microWakeWord | small streaming TFLite Micro models, custom training pipeline | best custom fixed nickname/phrase experiment; training and domain-specific validation required |
| openWakeWord | easy local-house baseline for custom detection | audio must reach house if used always-on; privacy, network and latency burden |
| Push/squeeze/touch | existing deterministic input | retain always; default before reliable KWS |

Train/test custom microWakeWord with licensed synthetic samples, varied adult/child-like speech (synthetic does not prove child performance), Russian/English accents, diminutives, phonetic confusers, TV, music, toy's own voice, silence and motor noise. Keep independent speakers and environments across train/test splits; report false accepts/hour and false reject percentage, threshold sweep, detection latency, RAM and idle current. Tune threshold and consecutive probability window; do not choose threshold using test data. Do not imply arbitrary personalized name support: first use a short predefined activation phrase; parent may set a supported model, child nickname remains separate. If later training personalized phrase, guardian consent, review, local deletion, and separate quality gate required. Avoid requiring a two-year-old to articulate a complex phrase.

State machine: muted (no wake); idle wake enabled only with parent permission, local inference and visible indicator; wake detected -> short audible/visual cue -> bounded listening window; stop/mute/timeout returns idle; disconnected -> local offline controls, no unbounded retained audio. Optional 300–500 ms pre-roll in volatile ring only while authorized; upload only after wake/explicit activation and according to consent. XiaoZhi documents a 2 s/64 KB wake PCM ring, but do not copy its retention length automatically. Prevent self-trigger with cleaned AFE stream, own-voice negative tests and cooldown; verify barge-in separately. Wake words are not speaker authentication. No wake-word cloud transmission by default.

## 6. Opus implementation
PCM is adequate on healthy LAN; compression matters for congestion, battery/network tradeoffs and concurrent audio/vision. [RFC 6716](https://www.rfc-editor.org/rfc/rfc6716.html) defines Opus. [RFC 7587](https://www.rfc-editor.org/rfc/rfc7587.html) describes RTP carriage and bitrate ranges; we use raw packets over the existing WebSocket, not RTP. Start 16 kHz mono, 20 ms (320 samples), VOIP speech application, target 24 kbit/s VBR, complexity 0/2/5 comparison; test 16/24/32 kbit/s against PCM with speech, names, whispered/child-like utterances and singing. Codec lookahead adds delay; measure it rather than assume 20 ms total. Keep music/singing on PCM or a separately negotiated quality mode if required. Fixed-point libopus is portable; compare [Espressif esp_audio_codec](https://components.espressif.com/components/espressif/esp_audio_codec) (supported encoder/decoder) with [Xiph libopus](https://github.com/xiph/opus) for CPU, stack, license, interoperability and flash footprint. Pin versions and capture notices; review component license and binary redistribution terms.

| Format | Payload bitrate per direction | Mean bytes per 20 ms |
|---|---:|---:|
| PCM16 | 256 kbit/s | 640 |
| Opus 16 | 16 kbit/s | 40 |
| Opus 24 | 24 kbit/s | 60 |
| Opus 32 | 32 kbit/s | 80 |

At 24 kbit/s nominal, payload reduction is 90.625% (10.67x); actual packet sizes vary and framing/TCP/TLS overhead excluded. Duplex payload about 512 vs 48 kbit/s, before overhead. No claimed latency or energy saving without measurement. Espressif's published v2.7.0 test at 48 kHz stereo, 90 kbit/s, complexity 0 reports encoder 29.4 KB heap / 24.9% CPU, decoder 26.6 KB / 5.86%; task stack excluded, test differs from proposed 16 kHz mono. Measure actual combination with AFE; these numbers are not additive forecasts.

Wire proposal: negotiate codecs in hello/welcome as front-link v1.1 already envisages; fall back to PCM for unsupported peers. One raw Opus packet per binary frame (kind 2); packet boundaries preserved, no Ogg header, enforce max packet and decoded sample count. Define stream start/reset, final padding/valid sample count, codec switch only between streams, frame numbering, explicit gaps/discontinuities, error handling, golden vectors and interop between device encoder/host decoder and reverse. Validate malicious/truncated packets and cancellation races. Keep AEC reference from decoded actual playout, not encoded bytes. Disable DTX and in-band FEC initially: TCP reliably orders packets, FEC adds little for retransmission stalls, DTX needs explicit timeline and may complicate VAD/AEC. Later test DTX independently with silence timing preserved; do not add UDP or RTP merely for codec use. Opus PLC only for explicitly known gaps, not replaying canceled audio.

## 7. Embedded performance optimization
Prioritize profiling before changing scheduling. Existing shared I2S and display DMA already reduce copying. Keep a single codec owner and avoid reopening during each turn (current board already opens at init). Verify 16 kHz 4-slot TDM and playback clock compatibility; consult [ESP-IDF I2S docs](https://docs.espressif.com/projects/esp-idf/en/v5.4.5/esp32s3/api-reference/peripherals/i2s.html) and pinned BSP/IDF source; validate with logic analyzer/loopback. No ad hoc mismatched clocks.

| Area | Proposed optimization | Measurement |
|---|---|---|
| Memory | fixed-size pools; bulk queues/model data in PSRAM where safe; DMA and hot working set in appropriate internal memory; no allocations in ISR | free/min internal heap, largest block, PSRAM, fragmentation, stack high-water |
| CPU | keep capture/playback deadline tasks; place AFE/codec workers after profiling, no busy loops; avoid competing high-priority display work | per-core runtime, per-stage p50/p95/p99, missed 20 ms deadlines |
| Display | retain strip DMA, reduce redraw/dirty regions or frame rate during audio; don't block audio on GPU-like animations | audio underruns vs fps and touch latency |
| Network | keep TCP_NODELAY; compare WIFI_PS_MIN_MODEM vs WIFI_PS_NONE only during active turns, restore idle power policy | RTT, jitter, p95 audio latency, current |
| Power | disable unused models/radios/sensors where safe, dim screen, bounded idle wake mode; measure with real battery/power meter | mA idle/listening/speaking, mWh per activity, surface temp |
| TLS | prioritize authenticated WSS/pinned provisioning before child use; measure handshake, largest internal heap and reconnect | success and resource headroom with AFE/Opus/display |
| Build | pin SDK/component/model revisions, partition sizes, idf.py size-components, map file, release build flags | flash/OTA fit, size deltas, reproducible builds |

Use heap_caps_get_minimum_free_size, heap_caps_get_largest_free_block, task stack high-water and runtime stats; check actual IDF units. No blanket use of PSRAM for DMA: allocation capabilities and DMA peripheral constraints vary. Reserve internal memory for DMA, TLS and critical tasks; derive margin from measurements (suggest >=20% measured worst-case allocatable internal heap/stack headroom as an initial engineering target, not universal threshold). Keep debug logging off audio hot path; aggregate counters, no raw speech. Measure thermal/battery safety in final plush enclosure, never extrapolate bare board. Fix speaker clipping and acoustic isolation before trying heavier AEC. Keep physically safe speaker volume and power limits.

## 8. Benchmark and phased handoff
Extend bench/duplex and bench/voice-eval; retain deterministic fixtures and add hardware-capture test harness with synthetic/licensed audio. Use same input/ref signals and measured ground-truth timing; report per-board revisions, enclosure, firmware/model versions, volume, distance, Wi-Fi RSSI and test count. Existing simulated-room DuplexEar results are not real acoustic evidence.

| Package | Work | Dependencies / exit |
|---|---|---|
| AUD-01 | Capture/queue metrics, test fixtures, local stop/mute and stale frame tests | start now; baseline PCM behavior unchanged |
| AUD-02 | Verify ES7210 four-slot mapping, analog reference waveform, sample clock and levels | physical board; correct MMR mapping and stable capture/playback |
| AUD-03 | Standalone ESP-SR FD one mic first; compare raw, DuplexEar, AFE and house AEC | 02; reliable double-talk, no false self-turns, measured resource budget |
| AUD-04 | Adaptive bounded playout and network impairment bench | 01; no silent frame loss, stop latency not regressed |
| AUD-05 | WakeNet and microWakeWord experiments, local permission/indicator | 03; RU/EN accuracy and idle energy reported |
| AUD-06 | Optional Opus negotiation and codec interop/quality | 01; both directions pass, PCM backward compatibility |
| AUD-07 | Combined AFE + wake + codec + display + WSS soak test | 03–06; stable heap, stacks, deadlines, reconnect/stop/mute |
| AUD-08 | Hardware validation in plush and production privacy/safety review | 07; owner-approved results before enabling default |

```mermaid
flowchart TD
  A[AUD-01 Baseline and counters] --> B[AUD-02 Reference capture]
  B --> C[AUD-03 AFE]
  A --> D[AUD-04 Buffers]
  A --> E[AUD-06 Opus]
  C --> F[AUD-05 Wake]
  C --> G[AUD-07 Combined soak]
  D --> G
  E --> G
  F --> G
  G --> H[AUD-08 Enclosure validation]
```

### Test matrix and proposed gates (not results)
- Quiet, toy-only speech, child-like speech, double-talk, singing, TV, motor noise, different volumes/distances, clipping, drift, silence; evaluate raw vs cleaned.
- Echo return loss enhancement (ERLE) on echo-only segments; double-talk near-end attenuation and word/name recall separately. Aim >=15 dB median ERLE in nonclipping controlled setup and >=90% scripted interruption detection; no false self-turns in fixed test suite. These targets require tuning; real children may differ.
- End-to-first-audio target from architecture <=2 s, device mic sample to host <=80 ms, host write-to-audible <=150 ms (existing front-link targets). Measure p50/p95/p99, plus local stop-to-silence (proposed <=100 ms p95) and barge-in detection-to-silence (<=250 ms p95). Do not add durations measured on overlapping stages. Test actual audio output, not merely queued timestamps.
- Opus: compare WER and name exact match RU/EN, singing blind test, CPU/heap/flash vs PCM; target no material regression (initial WER delta <=2 percentage points on labeled synthetic corpus; review names separately).
- Wake: report false accepts per hour across long negative corpus; target <=0.1/h and <=10% false rejects in defined synthetic test set, separate adult/child evidence, no false self-trigger in fixture. Short test cannot establish rare-event rate.
- Combined 8 h soak, reconnect and cancellation stress, Wi-Fi congestion, low battery, TLS handshake, screen animation; zero crashes, memory leak or stale playback observed; instrument queue drops. Track thermal limit per hardware safety requirements, not arbitrary software target.
- Mute and stop are deterministic safety invariants: zero captured/uploaded audio after policy boundary, no playback after cancellation beyond measured hardware drain, no wake while muted. Verify device/host indicator and physical controls.
- Proposed commands: existing native CTest per toy/README; bench/duplex/README build and room.py fixtures; ESP-IDF pinned build using repo instructions, idf.py size-components; new hardware capture/test scripts with anonymized metrics. Run actual hardware bench before marking success. Keep release versioning and feature flags; document exact commands, failures and firmware hash.

## 9. Recommended decision
Do not migrate firmware wholesale to XiaoZhi. Reuse architecture lessons: one shared AFE for wake and speech, separate codec/network tasks, bounded pre-roll, generation-based cancellation and local reference. The most valuable change is exposing the existing analog reference and running standalone FD with one microphone first. Opus is independently useful but lower priority on healthy LAN. Add features under explicit flags until measured together. Board-side full duplex is a different feature from desktop duplex and must not be represented as already complete. No accepted ADR or front-link version changed in this report.

## References (primary unless noted; consulted 2026-12-23)
- Smart-toy [front-link v1](../protocols/front-link-v1.md), [ADR 0011](../adr/0011-talking-over-the-toy.md), [ADR 0015](../adr/0015-performance-log.md), [duplex bench](../../bench/duplex/README.md), [ESP32 board code](../../toy/backends/esp32/main/board.cpp), [task code](../../toy/backends/esp32/main/app_main.cpp).
- Waveshare [hardware reference](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75/blob/main/HARDWARE_REFERENCE.md), [repository](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75).
- Espressif [ESP-SR component](https://components.espressif.com/components/espressif/esp-sr), [AFE API and resource table](https://docs.espressif.com/projects/esp-sr/en/latest/audio_front_end/README.html), [WakeNet](https://docs.espressif.com/projects/esp-sr/en/latest/wake_word_engine/README.html), [ESP-SR source](https://github.com/espressif/esp-sr).
- XiaoZhi [audio architecture](https://github.com/78/xiaozhi-esp32/blob/main/main/audio/README.md), [audio service](https://github.com/78/xiaozhi-esp32/blob/main/main/audio/audio_service.cc), [board input audit](https://github.com/78/xiaozhi-esp32/blob/main/docs/audio-codec-input-audit.md), [issue 2229](https://github.com/78/xiaozhi-esp32/issues/2229) (community report).
- [microWakeWord training](https://github.com/kahrendt/microWakeWord), [ESPHome implementation](https://esphome.io/components/micro_wake_word/), [openWakeWord](https://github.com/dscripka/openWakeWord).
- [SpeexDSP echo API](https://github.com/xiph/speexdsp/blob/master/include/speex/speex_echo.h), [WebRTC source](https://webrtc.googlesource.com/src/).
- [Opus RFC 6716](https://www.rfc-editor.org/rfc/rfc6716.html), [RTP RFC 7587](https://www.rfc-editor.org/rfc/rfc7587.html), [Espressif codec](https://components.espressif.com/components/espressif/esp_audio_codec), [libopus](https://github.com/xiph/opus).
- ESP-IDF [I2S](https://docs.espressif.com/projects/esp-idf/en/v5.4.5/esp32s3/api-reference/peripherals/i2s.html), [heap capabilities](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/mem_alloc.html), [RAM optimization](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/performance/ram-usage.html), [Wi-Fi performance/power save](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/wifi-driver/wifi-performance-and-power-save.html).

All upstream versions and licenses must be pinned and verified when implementing; published resource figures are configuration-specific. No real-board tests or dependency integration performed.
