# AEC implementation plan and agent handoff

Date: 2026-12-23. Status: proposed. Read [AEC research](../research/acoustic-echo-cancellation.md), [embedded audio roadmap](../research/embedded-audio-and-esp32-optimizations.md), AGENTS.md, ADR 0011, front-link v1 and existing bench/duplex. Rebase and coordinate with active agents before coding. No merge/deploy without owner request. This plan refines AUD-01/02/03/07/08; it does not create a second audio stack.

## Architecture contract

Keep C++17 core/HAL/BrainLink and host activity state. Introduce a small portable EchoCanceller interface, with explicit format, frameSamples(), process(mic span, ref span, output span), reset(reason), stats(). Document channel layout, length, error semantics, ownership and thread affinity. Support Disabled, DuplexEar, SpeexDSP, WebRTC AEC3, EspSrFd, EspSrAecNet1, EspSrAfe behind optional build flags. No ESP-specific dependency in portable core/WASM. Start with existing DuplexEar adapter; preserve behavior. Use sample-counted bounded reblocking between backend frame and 20 ms wire. Keep reference and capture on common sample timeline; no allocation/network I/O in hot audio callbacks. AEC backend cannot change conversation state directly. Stop/mute preempts processing and stale playback via local generation ID; capability advertised only after verified init, negotiation and hardware validation.

```mermaid
flowchart TD
  A[AEC-01 Fixtures and interface] --> B[AEC-02 SpeexDSP]
  A --> C[AEC-03 WebRTC AEC3]
  A --> D[AEC-08 Lab UI]
  A --> E[AEC-04 Hardware reference]
  E --> F[AEC-05 Standalone FD]
  F --> G[AEC-06 Neural and AFE]
  A --> H[AEC-07 Barge-in]
  F --> H
  H --> I[AEC-09 Speech and singing]
  G --> I
  I --> J[AEC-10 Combined stress]
  J --> K[AEC-11 Plush release gate]
  B --> D
  C --> D
  F --> D
```

## Work packages
| ID | Priority | Owner / deliverable | Gate |
|---|---|---|---|
| AEC-01 | P0 | Core/bench: interface, unchanged DuplexEar baseline, fixed seeded fixture manifest, metrics and reblocking tests | native regression, exact sample accounting, repeatable JSON |
| AEC-02 | P1 | Desktop DSP: optional pinned SpeexDSP adapter, filter tail sweep, aligned reference | identical fixtures, CPU/quality comparison, license notices |
| AEC-03 | P1 | Desktop DSP: optional pinned WebRTC APM/AEC3 adapter, 10 ms framing/reverse stream | portable build or documented platform limits, identical fixture report |
| AEC-04 | P0 hardware | Firmware: verify actual ES7210 TDM mapping, MIC3 analog waveform, sample clocks, gain/clipping | scope or synchronized WAV proof, no assumption from board name |
| AEC-05 | P1 | Firmware: standalone ESP-SR FD one mic + reference, optional flag, cleaned mono path | pinned build/size report, hardware resource and double-talk results before enable |
| AEC-06 | P2 | Firmware: FD two mics, suppression sweep, AECNet1 one mic and complete AFE comparison | measurable benefit vs FD, combined resource headroom; reject regressions |
| AEC-07 | P1 | Core/firmware: local detection, duck/stop, cancellation generation, negotiated AEC capability, indicators | no stale playback, mute enforced, latency measured; simulator first |
| AEC-08 | P1 | Simulator UI: AEC Lab based on existing bench and shared sim-ui, WAV import, aligned playback, metrics export | synthetic demo, no invented numbers, accessible controls |
| AEC-09 | P1 | Evaluation: RU/EN short commands, quiet speech, names, singing and moving echo path | labeled held-out comparison, subjective singing checks; physical validation |
| AEC-10 | P1 | Integration: AEC + wake word + Opus + display + WSS, resource/thermal/power soak | 8h proposed stress gate, no leaks/crashes or cancellation failure |
| AEC-11 | release gate | Hardware: final enclosure, speaker isolation, mic ports, motors, volume and thermal checks | owner-approved physical results, documented fallback |

AEC-01, 02, 03, 08 and simulator portions of 07 can proceed without physical hardware. Separate branches for adapters, shared interface and UI; land interface/fixture format first. Firmware builds can proceed with features disabled, but do not claim physical success. AEC-04 blocks enabling AEC-05 on device. Do not change memory-engine contracts or game rules in these PRs.

## Suggested test and artifact layout
Use bench/duplex/ existing room.py and duplex_bench.cpp as base; extend rather than duplicate. Proposed fixture manifest includes fixture ID, sample rate, paths/hash, source/license, ground-truth near-end intervals, echo-only intervals, reference alignment, delay/drift, noise/distortion, random seed. Generated WAVs and model binaries stay out of git unless explicitly approved. Results JSON includes backend/version/config, board/OS/build, fixture hash, ERLE, near-end WER/name match, false alarms/misses, first audio loss, latency distribution and CPU/heap/stack. Mark unavailable metrics null, not zero. AEC Lab visualizes actual aligned arrays and exported metrics; only synthetic/authorized data. Keep raw recordings out of cloud telemetry.

## Implementation and acceptance details
1. Contract tests: exact 10/20/32/64 ms reblocking, arbitrary chunk segmentation, gap/reset, sample count conservation, no stale reference across generations, mute/disconnect queue purge. Baseline unchanged when feature disabled.
2. Compare algorithms on echo-only, near-end-only, double-talk, clipping, changing delay/room, 800 ppm drift, silence, television, motors, music and singing. Separate development/tuning corpus from held-out evaluation. Use same recognizer configuration and input. Report sample count and confidence limits where meaningful.
3. Hardware fixture: capture four-slot ADC and actual playback with synchronized timestamps in explicit bench mode; check MIC3 signal vs speaker output, silence, gain changes, slots and clipping. No recording of real children for initial testing. Confirm PCB/SDK revision. Verify 16 kHz capture/playback clock compatibility with the BSP.
4. Embedded: first one-mic FD; query esp_aec frame length; preallocate internal/PSRAM according to API and DMA capabilities. Keep speaker/mic deadlines, measure CPU each core, minimum/largest heap, stack, PSRAM, queue occupancy, flash/OTA. Test initialization failure and capability downgrade to half-duplex. No second host AEC by default.
5. Barge-in: differentiate local duck from confirmed turn/stop; keep physical stop unconditional. Preserve first syllable with bounded authorized volatile pre-roll. False detector alarm resumes only valid generation. No wake or outbound/retained samples while muted. Clear visual listening/mute status even during playback. Legacy peer ignores new capability safely.
6. Profiles: compare NORMAL vs AGGR, test singing separately; do not switch algorithms mid-frame or reset without explicit boundary. Use neural backend only if it demonstrably improves speech/quality and fits budgets.
7. Gates: proposed >=15 dB median echo-only ERLE, >=90% scripted interruption detection, zero fixed-fixture self-turns, p95 stop <=100 ms and detected barge-in-to-silence <=250 ms. WER delta target <=2 points on defined corpus; inspect short stop words separately. No physical acceptance on synthetic tests alone. Record power/thermal limits from hardware safety requirements.
8. Commands: run native CMake/CTest per toy/README.md, build bench/duplex per its README, execute seeded fixtures, build pinned ESP-IDF target per toy/backends/esp32/README.md, idf.py size-components; add exact commands and output to each PR. These commands are proposed, not run in this documentation task.

## Owner decisions / rollout
Default backend remains existing half-duplex on board until physical verification; desktop baseline retained. Decide custom wake phrase separately under AUD-05. Approve resource/quality tradeoffs after AEC-05 results; AECNet1/AFE not mandatory. Decide whether diagnostic raw-capture UX is needed beyond lab; keep it disabled in child sessions. No production child testing before privacy, physical safety and owner review. Documentation-only work does not bump runtime versions; implementation PRs follow repository version policy.
