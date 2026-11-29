# Handoff · architecture, thermals and base-station optimization

November 29, 2026, revision 2. The original handoff plus review additions. Decisions are provisional until the bench measurements in §8 are recorded in the [journal](../journal.md).

**Decision.** Use a hub-and-spoke design. A Seeed Studio XIAO ESP32S3 Sense inside the plush is a thin client: it captures audio and stills, draws the eyes and plays streamed replies. A local house runs speech, the conversation model, vision, voice and memory. Heavy compute and its heat stay out of the polyester stuffing, and replies can still begin within about 2 seconds.

## What changed from revision 1

| Area | Revision 1 | Revision 2 |
|---|---|---|
| Toy MCU | XIAO ESP32S3 Sense | **Adopted.** Replaces the owned Waveshare ESP32-S3-Touch-AMOLED-1.75 as the toy board. The AMOLED stays untouched for Siri-Tiri and as a two-mic audio reference. |
| Display | "Waveshare round display" | A standalone 240×240 SPI round LCD module such as Waveshare's 1.28-inch GC9A01. The owned AMOLED-1.75 is a complete ESP32-S3 board, so it can't act as a display for the XIAO. |
| Pins, power, charging | Not covered | New §2 and §3. The 11 XIAO pads are fully used. The XIAO's own charger has no thermistor input, so charging moves to an external charger. |
| Brain | Raspberry Pi 4 | The **Ubuntu house** is the main brain. The Pi 4 is an optional alternate house, used only once measured latency justifies it. |
| Speech recognition | Whisper tiny.en | Multilingual whisper.cpp base/small for Russian and English, plus Vosk small RU for game commands. |
| Vision | LLaVA | OpenCV colour game first. A vision-language model only for a defined game, and only on the Ubuntu house. |
| Turn start | Wakeword | **Squeeze-to-talk first.** microWakeWord becomes phase 2, behind a parent toggle. |
| Pi tuning | `-b 128` sized to fit L2 | Pick batch size with `llama-bench`; use a 64-bit OS, persistent tuning and an 8 GB board. |
| Protocol | Open question | §7 reuses the P01 WebSocket contract. |

## 1. Edge hardware (the toy)

| Part | Choice | Notes |
|---|---|---|
| MCU | XIAO ESP32S3 Sense, SKU 113991115. Has 8 MB PSRAM, 8 MB flash and an external U.FL antenna | Order the **Sense** variant. Recent units ship with an OV3660 instead of an OV2640, so confirm that the pinned esp32-camera release detects the sensor you received. |
| Microphone | Onboard PDM mic on the Sense board | There is only one mic and no playback reference for echo cancellation. Run audio **half-duplex**: mute capture while the toy speaks, and use a squeeze to interrupt instead of talking over it. Capture at 16 kHz and advertise that rate to the house. |
| Audio out | MAX98357A I²S Class D breakout and a 3 W 4 Ω enclosed speaker | Power the amp's VIN from the battery or 5 V rail, never from 3V3. From a 1S cell the amp delivers less than 3 W. Cap the volume in firmware, and check loudness against the toy standard (§3) once the speaker sits inside the body. |
| Eyes | 1.28-inch GC9A01 240×240 SPI round LCD | Wire the backlight to a PWM pin, which the 10% dimming needs. Measure the frame rate while Wi-Fi streams. Seeed's Round Display for XIAO stacks directly on the board but takes most of the pads, so check its pin map before choosing it. |
| Squeeze and ear | Switch or FSR and one micro servo, per the [component research](../research/components.md) | The servo gets its own rated rail with a common ground. |
| Antenna | The supplied external antenna, high in the capsule | Keep it away from the cell, the speaker magnet and the servo. Stuffing and the child's body detune it, so measure RSSI with the toy assembled. |

### Pin budget (proposed; verify against the Sense expansion schematic)

| Pads | Use |
|---|---|
| D8 / D9 / D10 | SPI SCK / MISO / MOSI, shared by the LCD and the Sense microSD (whose CS is on internal GPIO21) |
| 3 pads | LCD CS, DC and backlight PWM. Tie RST to an RC network or use a software reset. |
| 3 pads | I²S BCLK, LRCLK and DIN for the MAX98357A |
| 1 pad | Squeeze input |
| 1 pad | Servo PWM |

That uses all 11 pads, with nothing left for battery-voltage sensing. Either skip the microSD, which frees D9, or move the squeeze, servo and a fuel gauge onto a 2-wire I²C bus with a small expander. D6/D7 are UART0, which is fine because logs go over native USB. The camera (GPIO10–18, 38–40, 47, 48) and the mic (GPIO41/42) use internal pins.

## 2. Power and battery (added)

- **Charge externally.** The XIAO's onboard charger has no NTC input, so leave its BAT pads unused. Use a TI BQ24074-class charger that has a thermistor (TS) input, with a 1S cell that has a protection PCB and a 10 kΩ NTC lead. Feed the XIAO's 5V pad from the charger's power-path output. Confirm that the onboard regulator still holds 3.3 V at the cell's minimum voltage.
- **Protect the cell from squeezing.** A squeeze-to-talk toy gets compressed on purpose. Prefer a hard-case cell (cylindrical, or prismatic in a holder) over a bare pouch, and put it in its own rigid bay away from the squeeze pad, the PCB and the charger. Size the capacity from a measured play cycle.
- **Charge only on the bench at first.** While prototyping, take the capsule out of the plush to charge it, with an adult present.
- **Throttle in firmware.** Read the ESP32-S3's internal temperature sensor. Above a set threshold, refuse camera captures, dim the display and end the session with a spoken "I need a rest".

## 3. Thermal mitigation

Revision 1 measures:
- **Rigid enclosure.** Mount all PCBs inside a hollow 3D-printed inner capsule to keep a pocket of air around them. No electronics touch the stuffing directly.
- **Battery isolation.** Keep the LiPo in a separate compartment from the ESP32-S3 and the charging IC. The charging circuit must use an NTC thermistor to cut power if temperature spikes (§2 says how).
- **Passive venting.** Use the display faceplate, a mesh speaker grille and breathable ear fabric as passive vents for the capsule.
- **Sleep and dimming.** Keep the camera off until a capture request, and dim the backlight to 10% after brief inactivity.
- **Lower TX power.** Reduce the ESP32-S3's Wi-Fi transmit power in firmware.

Additions:
- **Squeeze starts a turn.** A wakeword means continuous capture and inference, which costs battery and heat and keeps a microphone live in a child's bedroom. Add microWakeWord on the device only, as a parent-controlled option, after squeeze-to-talk works.
- **Use modem sleep rather than disconnecting.** Keep the Wi-Fi association with `WIFI_PS_MAX_MODEM` while idle. Reconnecting and DHCP add seconds to the first reply. Enter deep sleep only after a long idle period, and measure reconnect time with a static IP and a stored BSSID/channel.
- **Step TX power down with evidence.** `esp_wifi_set_max_tx_power()` takes units of 0.25 dBm. Lower it step by step while logging RSSI and retransmits from the farthest play room with the toy stuffed. Fewer retries can save more heat than a lower power setting.
- **Cut airtime.** Radio time is the main heat source. Send stills only on demand, and consider Opus audio after the PCM baseline works (§7).
- **Measure and set pass/fail limits.** Place thermocouples in the capsule air, on the cell surface and on the outer fabric. Run a 60-minute worst case inside stuffing at room temperature: continuous streaming, full brightness, maximum volume, camera every 30 s. Take limits from the cell datasheet (commonly 45 °C maximum while charging) and from the accessible-surface limits in ASTM F963 (US) and IEC 62115 (electric toys). Read those standards before an untethered prototype reaches a child.

## 4. Base station (the brain)

| Role | Ubuntu house (primary) | Pi 4 (optional alternate) |
|---|---|---|
| Speech to text | Multilingual whisper.cpp base/small for free conversation. Vosk small RU for constrained game commands. Silero or WebRTC voice activity detection for end-of-speech. | Vosk for commands. Multilingual Whisper only if measured latency is acceptable. |
| Conversation | llama.cpp server. Choose the model by the house's measured CPU/GPU/RAM (record the specs; still unknown). | Small Q4 model, with replies a few tokens per second. Use it for scripted games rather than open chat. |
| Vision | OpenCV HSV colour game first. A vision-language model only for a defined game with measured accuracy. | Colour game only. A vision-language model turn is far too slow on a Pi 4. |
| Voice | Piper or Silero Russian/English voices. Licensing is in the [software research](../research/software.md). | Piper |
| Memory | SQLite household store per P02 (provenance, corrections, deletion ledger). A vector index is optional later. | Same schema if promoted |

**Rejected:**
- **DigitalOcean VPS:** 2–4 s of network plus CPU-inference latency, high recurring cost for GPU instances, and child audio leaving the house.
- **Raspberry Pi Zero 2 W:** about 40 s per turn with 512 MB RAM, and severe thermal throttling.

**Latency budget (added).** Measure from end of speech to first audible syllable, with a target of 2 s or less. Record each stage separately: end-pointing silence (about 300–500 ms), STT finalization, time for the LLM to produce its first sentence, TTS first chunk, then network and playback buffer. Stream LLM output into TTS sentence by sentence, and send audio as soon as the first chunk exists. Cached greetings and songs play instantly and cover slow turns.

## 5. Raspberry Pi 4 optimization (if the Pi is used)

Revision 1 steps, with corrections:

```bash
# Max-performance governor. Lost on reboot: persist it with a systemd unit or cpufrequtils.
echo performance | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor
# Transparent Hugepages. First check the path exists on the Pi kernel; benchmark "always" vs "madvise".
echo always | sudo tee /sys/kernel/mm/transparent_hugepage/enabled
```

```bash
# Native builds of llama.cpp and whisper.cpp (ARM NEON), no Ollama wrapper
cmake -B build -DGGML_NATIVE=ON
cmake --build build --config Release
```

```bash
# Four physical cores. Treat batch sizes as starting points, not settled values.
./build/bin/llama-server -m model.gguf -t 4 -b 128 --ubatch-size 128
```

Additions:
- **Hardware and OS.** Use an 8 GB Pi 4 with 64-bit Raspberry Pi OS, an active-cooling case and models on a USB 3 SSD for faster loads. Check `vcgencmd get_throttled` after every benchmark run.
- **Benchmark quantizations.** The Cortex-A72 lacks the dot-product instructions newer ARM kernels rely on. Compare Q4_0, Q4_K_M and Q8_0 with `llama-bench` (prompt and generation speed) rather than assuming Q4_K_M is fastest.
- **Sweep batch sizes.** Choose `-b`/`-ub` from a `llama-bench` sweep. The A72's shared L2 is 1 MB, and the claim that 128 fits it hasn't been measured.
- **Consider a Pi 5.** If a Pi is bought new for this role, a Pi 5 is roughly 2–3× faster at the same job.

## 6. What stays on the toy, what goes to the house

| Toy | House |
|---|---|
| Squeeze detection, eye animation, half-duplex audio capture and playback, JPEG capture on request, mute/stop, cached songs and tap games when the house is down | Speech recognition, conversation, colour and vision games, voice synthesis, memory, parent authority, pause commands |

## 7. Toy ↔ house protocol (follow-up from revision 1)

Use the existing P01 contract in the [master plan](../superpowers/plans/2026-11-29-smart-toy.md) rather than MQTT. MQTT adds a broker and isn't designed for ordered, per-turn binary audio. WebSocket already matches the plan and the Xiaozhi/Elato references.

- **Connection.** Authenticated WSS `/v1/device`. The `hello` message advertises `capture_rate: 16000`, half-duplex audio, the camera sensor model and the display size.
- **Audio up.** `turn.begin`, then binary PCM16LE frames of 20 ms (640 bytes at 16 kHz), then `turn.end` with frame count and SHA-256. The house answers with `turn.saved` and a receipt.
- **Audio down.** `reply.start`/`audio`/`end` frames carrying `playback_id`. Muting the mic while playing is the device's job. A squeeze sends `stop`.
- **Stills.** The house sends a capture request tied to `turn_id`. The toy returns one JPEG on the same socket, or a refusal if the shutter or capture-enable is off. No continuous video.
- **Later.** Opus framing to cut airtime, negotiated through `hello` capabilities.

## 8. Repository impact and next bench steps

1. **Update planning docs.** The master plan, P04 (device) and P06 (mechanics) name the Waveshare ESP32-S3 as the toy board. Update their board profile, pin map, half-duplex audio, external charger and capsule dimensions. In [hardware handoff](hardware.md) steps 1–2, replace Waveshare bring-up with the XIAO bring-up in step 2 here.
2. **XIAO bring-up on the bench, USB-powered.** Confirm the camera sensor ID, PDM capture at 16 kHz, MAX98357A playback, GC9A01 eye animation and the servo, first individually and then all together while streaming. Record dropped audio frames, eye frame rate, resets, peak current and the internal temperature.
3. **Squeeze-to-talk round trip** to the Ubuntu house over the P01 contract. Measure the latency budget stage by stage.
4. **Capsule mock-up** with cell bay, vents and antenna position. Run the 60-minute thermal test inside stuffing, then the TX-power and RSSI sweep.
5. **Only then** add the external charger, untethered operation and wakeword experiments. Benchmark the Pi 4 against the Ubuntu house on the same fixtures.

**Bill of materials to price** (stock and prices unverified): XIAO ESP32S3 Sense, MAX98357A breakout, 3 W 4 Ω enclosed speaker, 1.28-inch GC9A01 round LCD module, BQ24074-class charger with TS input, protected 1S cell with NTC, micro servo, squeeze switch or FSR, and the 3D-printed capsule.
