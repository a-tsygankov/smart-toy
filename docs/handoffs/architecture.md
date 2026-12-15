# Handoff · architecture, thermals and base-station optimization

November 29, 2026, revision 3; revision 4 on December 14, 2026 adds the software layers and the simulator (§10); revision 5 the same day adds the local brain and the introduction scenario (§10); revision 6 the same day adds LLM understanding of the child, revision 7 the toy's memory of what the child says, revision 8 jokes, games and ongoing talk after the introduction, revision 9 the toy's voice as a brain setting, revision 10 its pitch, revision 15 the plush face with moods, revision 16 the one-step deploy setup for the hosted simulator, revision 17 its language switch, and revision 18 reviewer comments with context and their daily analysis (§10). The original handoff plus review additions, with part numbers checked against manufacturer pages and US store links in §9. Decisions are provisional until the bench measurements in §8 are recorded in the [journal](../journal.md).

**Decision.** Use a hub-and-spoke design. A Seeed Studio XIAO ESP32S3 Sense inside the plush is a thin client: it captures audio and stills, draws the eyes and plays streamed replies. A local house runs speech, the conversation model, vision, voice and memory. Heavy compute and its heat stay out of the polyester stuffing, and replies can still begin within about 2 seconds.

## What changed from revision 1

| Area | Revision 1 | Now (revisions 2–3) |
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
| Parts | Unverified list | §9 gives the checked part numbers, prices and stock seen on November 29, 2026, with several US stores per part. |

## 1. Edge hardware (the toy)

| Part | Choice | Notes |
|---|---|---|
| MCU | XIAO ESP32S3 Sense, SKU 113991115 (ESP32-S3R8). Has 8 MB PSRAM, 8 MB flash and an external U.FL antenna | Order the **Sense** variant. The OV2640 is discontinued. Seeed now fits a fixed-focus OV5640 and may ship OV3660 units during the transition. Confirm that the pinned esp32-camera release detects the sensor you received. |
| Microphone | Onboard PDM mic on the Sense board | There is only one mic and no playback reference for echo cancellation. Run audio **half-duplex**: mute capture while the toy speaks, and use a squeeze to interrupt instead of talking over it. Capture at 16 kHz and advertise that rate to the house. |
| Audio out | MAX98357A I²S Class D breakout (Adafruit 3006) and a 3 W 4 Ω enclosed speaker (Adafruit 3351, 70 × 30 × 17 mm, 26.4 g, JST-PH lead) | Power the amp's VIN from the battery or 5 V rail, never from 3V3. From a 1S cell the amp delivers less than 3 W. Cap the volume in firmware, and check loudness against the toy standard (§3) once the speaker sits inside the body. |
| Eyes | Waveshare 1.28-inch LCD Module, SKU 19192 (GC9A01, 240×240, SPI, 3.3/5 V). Its PH2.0 8-pin header carries VCC, GND, DIN, CLK, CS, DC, RST and BL. | Wire BL to a PWM pin, which the 10% dimming needs. Measure the frame rate while Wi-Fi streams. Don't use Seeed's Round Display for XIAO (104030087): Seeed's pin table shows it using all 11 pads, leaving none for the amplifier. |
| Squeeze and ear | Switch or FSR and one micro servo, per the [component research](../research/components.md) | The servo gets its own rated rail with a common ground. |
| Antenna | The supplied external antenna, high in the capsule | Keep it away from the cell, the speaker magnet and the servo. Stuffing and the child's body detune it, so measure RSSI with the toy assembled. |

### Pin budget (proposed; GPIO numbers checked against Seeed's pin map)

D0–D5 are GPIO1–6, D6/D7 are GPIO43/44 and D8–D10 are GPIO7–9.

| Pads | Use |
|---|---|
| D8 / D9 / D10 | SPI SCK / MISO / MOSI, shared by the LCD and the Sense microSD (whose CS is on internal GPIO21) |
| 3 pads | LCD CS, DC and backlight PWM. Tie RST to an RC network or use a software reset. |
| 3 pads | I²S BCLK, LRCLK and DIN for the MAX98357A |
| 1 pad | Squeeze input |
| 1 pad | Servo PWM |

That uses all 11 pads, with nothing left for battery-voltage sensing. There are two ways to free pads:
- **Skip the microSD.** This frees D9. Seeed's solder pad J3 disconnects the card from the SPI pins.
- **Use an I²C bus.** Move the squeeze, the servo (through a PWM expander) and a MAX17048 fuel gauge (I²C address 0x36) onto two pads.

D6/D7 are UART0, which is fine because logs go over native USB. GPIO21 is both the Sense microSD CS and the board's user LED. The camera (GPIO10–18, 38–40, 47, 48) and the mic (CLK GPIO42, DATA GPIO41) use internal pins.

## 2. Power and battery (added)

- **Charge externally.** The XIAO ESP32S3 Sense V1.51 schematic shows an SGM40567 linear charger set to about 110 mA (24000/220 kΩ), with no thermistor net. That rate would take about 20 hours to fill a 2200 mAh cell, and nothing in that path watches temperature. Leave the XIAO's BAT pads unused.
- **Wire in the thermistor.** Use Adafruit's bq24074 board (4755). Cut its THERM jumper and wire a 10 kΩ NTC to that pad and the pack's negative lead. Its default charge rate is 1 A, and a jumper selects 500 mA, which is gentler on a 2200 mAh cell. Adafruit cells have no built-in thermistor, so clip a 10 kΩ epoxy NTC (Adafruit 372, B 3950) against the cell. TI's thermistor thresholds are specified for a particular NTC curve, so check the trip temperatures against the bq24074 datasheet.
- **Check the 3.3 V rail.** Feed the XIAO's 5V pad from the charger's power-path output. Confirm that the onboard regulator still holds 3.3 V at the cell's minimum voltage.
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

**Speech engines (update, December 14, 2026).** The [RU/EN speech engine comparison](../research/speech-engines-ru-en.md) recommends sherpa-onnx as the one speech runtime for the simulator, the house and any Arm board. Candidates for the house: Parakeet TDT 0.6B v3 (RU+EN in one model) or GigaAM v3 (Russian, MIT) for recognition; Supertonic 3, Kokoro, Piper or Silero v5 for the voice, chosen by a blind listening test. On a Pi-class board inside the toy: streaming Zipformer or T-one for Russian and Moonshine for English. The ESP32-S3 cannot run Russian speech; it keeps VAD, an optional Russian wake word (ESP-SR WakeNet10 or microWakeWord) and cached clips. Nothing here is measured yet.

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
- **Consider a Pi 5.** If a Pi is bought new for this role, a Pi 5 is roughly 2–3× faster at the same job. An 8 GB Pi 4 now costs nearly as much (§9).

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

1. **Planning docs updated.** The master plan, P04, P06 and the [hardware handoff](hardware.md) now target the XIAO assembly, half-duplex 16 kHz audio, the external charger and the capsule.
2. **XIAO bring-up on the bench, USB-powered.** Confirm the camera sensor ID, PDM capture at 16 kHz, MAX98357A playback, GC9A01 eye animation and the servo, first individually and then all together while streaming. Record dropped audio frames, eye frame rate, resets, peak current and the internal temperature.
3. **Squeeze-to-talk round trip** to the Ubuntu house over the P01 contract. Measure the latency budget stage by stage.
4. **Capsule mock-up** with cell bay, vents and antenna position. Run the 60-minute thermal test inside stuffing, then the TX-power and RSSI sweep.
5. **Only then** add the external charger, untethered operation and wakeword experiments. Benchmark a Pi (a Pi 5 if buying new, §9) against the Ubuntu house on the same fixtures.

## 9. Parts and where to buy

Checked November 29, 2026. Prices are for one unit before tax and shipping, and stock changes daily.
- **Page checked:** the store page was opened and read.
- **Search listing:** the link came from a search result because the store blocked automated reading (Amazon, Micro Center and Mouser returned 403/503). Confirm the part number on the page before ordering.

### Toy

| Part | Verified part number and facts | Where to buy (US unless noted) |
|---|---|---|
| Board, camera and mic | Seeed **113991115**, XIAO ESP32S3 Sense. Camera is OV5640 (fixed focus) or OV3660. A pre-soldered-header version is sold separately. | [Seeed](https://www.seeedstudio.com/XIAO-ESP32S3-Sense-p-5639.html): $18.90, page checked, stock not shown · [DigiKey 1597-113991115-ND](https://www.digikey.com/en/products/detail/seeed-technology-co-ltd/113991115/18724504): $17.38, 0 in stock, restock listed for Feb 12, 2027 · [Mouser 713-113991115](https://www.mouser.com/ProductDetail/713-113991115): search listing · [Micro Center](https://www.microcenter.com/product/713919/seeed-studio-xiao-esp32-s3-sense): search listing · [Amazon](https://www.amazon.com/113991115-Development-Boards-Kits-Embedded/dp/B0DRTJL754): search listing · Pre-soldered: [Seeed](https://www.seeedstudio.com/Seeed-Studio-XIAO-ESP32S3-Sense-Pre-Soldered-p-6335.html), [Amazon](https://www.amazon.com/Seeed-Studio-ESP32S3-Sense-Pre-Soldered/dp/B0DRNW6KMG) |
| I²S amplifier | Adafruit **3006**, MAX98357A, 3.2 W into 4 Ω at 5 V, 2.7–5.5 V supply. SparkFun **DEV-14809** is a same-chip alternative. | [Adafruit 3006](https://www.adafruit.com/product/3006): $5.95, in stock · [DigiKey 1528-1696-ND](https://www.digikey.com/en/products/detail/adafruit-industries-llc/3006/6058477) · [Micro Center](https://www.microcenter.com/product/613583/adafruit-industries-max98357a-i2s-3w-class-d-amplifier-breakout): search listing · [SparkFun DEV-14809](https://www.sparkfun.com/sparkfun-i2s-audio-breakout-max98357a.html): $7.50, page showed both "in stock" and "backorder" · [DigiKey, SparkFun board](https://www.digikey.com/en/products/detail/sparkfun-electronics/14809/9644297) |
| Speaker | Adafruit **3351**, 3 W 4 Ω enclosed, 70 × 30 × 17 mm, JST-PH 2-pin lead. A plain-wire version also exists; retailers give it conflicting SKUs. | [Adafruit](https://www.adafruit.com/product/3351): $3.95, in stock · [Mouser](https://www.mouser.com/ProductDetail/Adafruit/3351?qs=JnzaLlyswt6j45IYpyaLvw%3D%3D): search listing · [Micro Center](https://www.microcenter.com/product/612828/adafruit-industries-mono-enclosed-speaker-3w-4-ohm): search listing |
| Eye display | Waveshare **SKU 19192**, 1.28-inch LCD Module, non-touch. GC9A01, 240×240, PH2.0 8-pin header with an included cable. | [Waveshare](https://www.waveshare.com/1.28inch-lcd-module.htm): $14.99, page checked · [Waveshare wiki and pinout](https://www.waveshare.com/wiki/1.28inch_LCD_Module) · [Amazon](https://www.amazon.com/Waveshare-1-28inch-LCD-Module-Resolution/dp/B08V5538C6): search listing · [Amazon two-pack](https://www.amazon.com/waveshare-1-28inch-Resolution-Interface-Embedded/dp/B0CPPSF6HV) for two eyes: search listing · [RobotShop](https://www.robotshop.com/products/waveshare-240x240-general-128inch-round-lcd-display-module-65k-rgb): search listing |
| Eye display, not recommended | Seeed **104030087**, Round Display for XIAO. Its pads: D0 battery ADC, D1 LCD CS, D2 SD CS, D3 DC, D4/D5 I²C (touch and RTC), D6 backlight, D7 touch interrupt, D8–D10 SPI. Has its own charger (about 485 mA) and RTC. | [Seeed](https://www.seeedstudio.com/1-28-Round-Touch-Display-for-Seeed-Studio-XIAO-ESP32.html): $18.00 · [DigiKey 1597-104030087-ND](https://www.digikey.com/en/products/detail/seeed-technology-co-ltd/104030087/18724505): $18.00, 117 in stock |
| Charger with thermistor input | Adafruit **4755**, TI bq24074. USB-C, DC or solar input, power-path output, optional 10 kΩ NTC. Alternative Adafruit **6091**, bq25185, with a TH thermistor pad. | [Adafruit 4755](https://www.adafruit.com/product/4755): $14.95, in stock · [DigiKey](https://www.digikey.com/en/products/detail/adafruit-industries-llc/4755/13231325) · [Pimoroni](https://shop.pimoroni.com/products/adafruit-universal-usb-dc-solar-lithium-ion-polymer-charger-bq24074) (UK, ships to the US) · [Setup guide](https://learn.adafruit.com/adafruit-bq24074-universal-usb-dc-solar-charger-breakout) · [Adafruit 6091](https://www.adafruit.com/product/6091) |
| Cell thermistor | Adafruit **372**, 10 kΩ ±1% epoxy NTC, B 3950, leads rated to 105 °C | [Adafruit](https://www.adafruit.com/product/372): $4.00, in stock · [DigiKey 1528-2091-ND](https://www.digikey.com/en/products/detail/adafruit-industries-llc/372/6051772) |
| Cell | Adafruit **1781**, protected 18650 (PKCELL ICR18650 2200 mAh) with a JST-PH 2-pin lead. **Out of stock.** No built-in thermistor. A larger alternative is Adafruit **354**: 4400 mAh, two protected cells in parallel. Marketplace 18650 packs with a third NTC wire exist; check cell maker, protection board and connector polarity before using one. | [Adafruit 1781](https://www.adafruit.com/product/1781): $9.95, out of stock · [Micro Center 1781](https://www.microcenter.com/product/636273/adafruit-industries-lithium-ion-cylindrical-battery-37v-2200mah): search listing, limited stock · [Adafruit 354](https://www.adafruit.com/product/354): stock not checked · [Amazon, XINLANTECH 18650 with NTC lead](https://www.amazon.com/dp/B0FDSHY56C): found only through its manual, unverified |
| Fuel gauge (if you take the I²C route) | Adafruit **5580**, MAX17048, I²C 0x36, STEMMA QT. SparkFun's MAX17048 board (SPX-17715) is retired. | [Adafruit](https://www.adafruit.com/product/5580): $5.95, in stock · [DigiKey](https://www.digikey.com/en/products/detail/adafruit-industries-llc/5580/16719287) · [Pimoroni](https://shop.pimoroni.com/en-us/products/adafruit-max17048-lipoly-liion-fuel-gauge-and-battery-monitor-stemma-jst-ph-qt-qwiic) |
| Ear servo | Pololu **2818**, FEETECH FS90: 9 g, about 120°, 1.5 kg·cm at 6 V, takes a 3.3 V signal. Alternative Adafruit **169**, TowerPro SG92R. Avoid the continuous-rotation FS90R. | [Pololu 2818](https://www.pololu.com/product/2818): $8.40, add-to-cart shown · [Arduino Store USA, FEETECH 9 g 120°](https://store-usa.arduino.cc/products/feetech-mini-servo-motor-120-degrees-9g): search listing, confirm the model · [Adafruit 169](https://www.adafruit.com/product/169): $5.95, out of stock · [RobotShop generic 9 g, 4.8 V](https://robotshop.com/products/9g-micro-servo-motor-4-8v): $3.97 in a cached search result, maker and positional range unconfirmed |
| Squeeze sensor | Adafruit **166** is now an Alpha MF01A-N-221-A01 (0.3–10 N), no longer the Interlink 402. SparkFun **SEN-09375** is a 0.5-inch FSR; Pololu **1696** is a 0.6-inch FSR. The momentary-switch option in the [component research](../research/components.md) still needs a part chosen. | [Adafruit 166](https://www.adafruit.com/product/166): $3.95, out of stock · [SparkFun SEN-09375](https://www.sparkfun.com/force-sensitive-resistor-0-5.html): search listing · [Pololu 1696](https://www.pololu.com/product/1696): search listing · [DigiKey, SparkFun FSR](https://www.digikey.com/en/products/detail/sparkfun-electronics/SEN-09375/17828293): not stocked, 12-week lead time |
| Capsule | 3D-printed in-house (P06) | — |

### Optional Pi house

| Part | Verified part number and facts | Where to buy |
|---|---|---|
| Raspberry Pi 4, 8 GB | Raspberry Pi SC0195 (DigiKey 2648-SC0195(9)-ND). At $165–190 it now costs about the same as a Pi 5 8 GB ($200), so buy a Pi 5 if buying new. | [Adafruit 4564](https://www.adafruit.com/product/4564): $190, 50 in stock · [CanaKit PI4-8GB](https://www.canakit.com/raspberry-pi-4-8gb.html): $165, board only · [SparkFun DEV-16811](https://www.sparkfun.com/raspberry-pi-4-model-b-8-gb.html): $170, in stock · [DigiKey](https://www.digikey.com/product-detail/en/raspberry-pi/RASPBERRY-PI-4-MODEL-B-8G/12159401): search listing |
| Pi 4 cooling | Official Raspberry Pi 4 Case Fan, **SC0448**, for the official case (Adafruit 4301). Raspberry Pi's page committed to production only until at least January 2026. | [Adafruit 4794](https://www.adafruit.com/product/4794): fan and heatsink, $7.25, search listing · [DigiKey 2648-SC0448-ND](https://www.digikey.com/en/products/detail/raspberry-pi/SC0448/13281681): 28-week lead time · [Raspberry Pi](https://www.raspberrypi.com/products/raspberry-pi-4-case-fan/) · [Official case, Adafruit 4301](https://www.adafruit.com/product/4301) |
| Raspberry Pi 5, 8 GB | Adafruit **5813** | [Adafruit 5813](https://www.adafruit.com/product/5813): $200, in stock · [Raspberry Pi reseller list](https://www.raspberrypi.com/products/raspberry-pi-5/) |
| Pi 5 cooling | Official Active Cooler, **SC1148** | [Adafruit 5815](https://www.adafruit.com/product/5815): $13.50, in stock · [Pimoroni](https://shop.pimoroni.com/products/raspberry-pi-5-active-cooler) (UK) · [Waveshare](https://www.waveshare.com/Raspberry-Pi-5-Official-Active-Cooler.htm) |

### Cost estimate

This is the lowest reasonable cost, using the cheapest listed option for each part at the prices above. It excludes tax and shipping and assumes the existing Ubuntu host is the house.

| Part | Cheapest option | Price |
|---|---|---|
| XIAO ESP32S3 Sense | Seeed (DigiKey lists $17.38 but is out of stock until February 2027) | $18.90 |
| Round LCD | Waveshare 1.28-inch, SKU 19192 | $14.99 |
| Amplifier | Adafruit 3006 | $5.95 |
| Speaker | Adafruit 3351 | $3.95 |
| Charger with thermistor input | Adafruit 4755 | $14.95 |
| Thermistor | Adafruit 372 | $4.00 |
| Cell | Adafruit 1781 (out of stock) | $9.95 |
| Ear servo | Generic 9 g servo from RobotShop's [9 g micro servo, 4.8 V](https://robotshop.com/products/9g-micro-servo-motor-4-8v) listing, search listing (a Pololu FS90 is $8.40) | $3.97 |
| Squeeze sensor | FSR such as Adafruit 166 (out of stock); a plain momentary switch is cheaper | $3.95 |
| **Electronics** | | **≈ $81** |
| Plush shell | [Pluto the Alien 16-inch shell](https://www.thezoofactory.com/product/16-pluto-the-alien/), price from the [body research](../research/bodies.md) | $22.95 |
| Small parts | Leads, connectors, mounting, window and fabric; allowance from the [component research](../research/components.md) | $15–35 |
| Capsule | 3D-printed filament, assuming an owned printer (estimate) | ~$3 |
| **Battery-powered toy** | | **≈ $120–140** |

**Cheaper stages and cuts:**
- **USB-powered bench build.** This is what §8 steps 2–4 use. It leaves out the charger, thermistor and cell (−$28.90), so the electronics come to about **$52**, or $48 without the servo.
- **Scrap-fabric shell.** Sewing one instead of buying Pluto saves about $20.
- **Momentary switch.** Using one instead of the FSR saves a few dollars.

**What raises the total:**
- **Shipping.** The cheapest set comes from four sellers: Seeed, Waveshare, Adafruit and RobotShop or Pololu. To cut the number of shipping charges, buy the amplifier, speaker, charger, thermistor and cell together from Adafruit, and the display from Amazon.
- **Stock.** The cell and the FSR were out of stock, so a substitute may cost more. The Adafruit 354 pack's price wasn't checked.
- **I²C route.** Add the fuel gauge ($5.95) plus a PWM/GPIO expander, whose price hasn't been researched.
- **Optional Pi house.** A Pi 5 8 GB ($200) and the Active Cooler ($13.50) add about $214.

## 10. Software layers and the hardware simulator (revision 4, December 14, 2026)

The toy's software is split so the board can change (ESP32-S3 today, a Raspberry Pi or other Arm Linux board later) without rewriting behaviour.

- **Layers ([ADR 0001](../adr/0001-hardware-abstraction-layer.md), accepted).** A portable C++17 toy core holds the reflexes (squeeze, stop, mute, eye animation, thermal and battery rest, durable turn queue, offline songs and games) and the P01 client. It talks only to HAL interfaces in `toy/hal/include/toy/hal/hal.hpp`: `Clock`, `Storage`, `Transport`, `Mic`, `Speaker`, `Eyes`, `Inputs`, `Motor`, `Camera`, `Power`. Backends implement them: `sim` (now), `esp32` (XIAO, next), `linux` (when a Pi or Arm board is chosen). All other behaviour sits behind the P01 protocol (§7) and can run on the house or on a Linux board inside the toy; only the brain URL changes.
- **Simulator ([ADR 0002](../adr/0002-toy-simulator.md), accepted).** A native desktop `sim` backend with SDL2, rather than a VM, WSL2 or an emulator, because none of those simulate the round LCD, PDM mic, amplifier or servo. `toy-sim` shows the eyes at any resolution on a round or rectangular panel (presets for the GC9A01, the AMOLED-1.75, an ST7789 and a Pi screen), takes squeeze, stop, mute, shutter, battery and temperature from the keyboard and mouse, draws the ear servo angle, and uses the PC microphone and speaker or WAV files. Headless mode with a virtual clock and event scripts runs in CI on Linux and Windows. It builds on Windows with Visual Studio 2022 and on Linux or WSL2; see [toy/README](../../toy/README.md).
- **What the simulator proves.** Core logic and reflex ordering: half-duplex capture and playback, stop silences at once, mute drops the capture, rest above 50 °C with hysteresis to 45 °C and at 5% battery, eye layout for any panel. It does not prove I²S timing, SPI frame rate, acoustics in the plush, servo load or temperatures; those remain bench work in §8. Label its results *simulated*.
- **Core ↔ brain seam (revision 5).** The core now hands every finished turn to a `BrainLink` (`toy/core/include/toy/core/brain_link.hpp`) and plays and shows the reply. Each call is one P01 message: `begin` = `hello`, `turn` = `turn.begin`/audio/`turn.end`, `noAnswer` = a no-answer event, `stopped` = `stop`, `poll` = `reply.*` plus a display scene. A reply carries speech PCM, the caption, a scene (eyes, caption, number, colour, celebrate) and whether the toy waits for an answer. With no brain the core still plays each turn back (`--brain parrot`).
- **Local brain and the introduction scenario (revision 5).** `toy/brain` is a portable C++17 library with no HAL or core dependency: a rule-based RU/EN understanding of short answers (names, nicknames, yes/no and corrections, ages in digits or words, 14 colours with Russian endings, free answers), the child profile, and the introduction scenario (hello → child's name → toy's nickname → age → favourite colour → favourite animal → summary; recall by name next time, resume after an interruption, re-prompt on silence, "start over", language switch). `toy/bridge` runs it in-process behind `BrainLink` with pluggable `Recognizer` and `Voice` interfaces. In the simulator, recognition is sherpa-onnx with Parakeet TDT 0.6B v3 on the PC microphone (RU+EN, offline, downloaded by `toy/tools/get-stt`, loaded at run time; typed words as fallback), and the voice is Windows SAPI, espeak-ng or a synthetic babble (tests). The profile lives in HAL `Storage`. This is the "local brain" of ADR 0001: the same scenario can run on a Linux board inside the toy, and a P01 client implementing `BrainLink` will move it to the house without touching the core. The C++ scenario is the reference behaviour for P03's house dialogue, whatever language that is written in.
- **Windows build notes.** On a PC without the VS 2022 C++ workload, the VS 2019 toolset works (`-G "Visual Studio 16 2019" -A x64`); where CMake cannot verify HTTPS, SDL2 can be downloaded by hand and passed with `FETCHCONTENT_SOURCE_DIR_SDL2` (details in `toy/README.md`). Speech recognition files come from `toy/tools/get-stt.ps1` into `.toy-sim\stt`.
- **Talking face.** The eye renderer draws a cartoon face: eyes plus a mouth. While speaking, the mouth is driven by the reply audio at the position the child is hearing (speaker queue accounted for): peak level over 20 ms sets how open it is (fast open, slower close) and the zero-crossing rate sets wide versus round. No phoneme timing is needed, so it works with any TTS and with audio streamed from the house. Idle smile, listening "o", thinking "hmm".
- **Display scenes.** The core draws names and numbers in a compiled-in anti-aliased Latin + Cyrillic font (DejaVu Sans, 15 and 30 px, about 50 KB of 4-bit glyphs in flash) laid out for round or rectangular panels, fills the panel with the favourite colour and tints the eyes with it afterwards. Font memory and draw time on the ESP32 are not measured yet.
- **LLM understanding (revision 6).** The brain asks a language model what the child meant before the scenario answers: intent (answer, yes, no, restart, language switch, chat, unclear), facts (name, toy name, age, colour id, animal), a short reaction in the child's language, and a concern flag. It sits on the brain side of the P01 boundary (ADR 0001): `toy/brain` has an `Understander` interface (`understanding.hpp`), an `LlmChain` over an injected `HttpClient` (`llm.hpp`), and the checks in `safety.hpp`; the simulator supplies WinHTTP or libcurl and reads keys from env or `setup-secrets.local.ps1`. The scenario keeps control of the flow and of what is stored: model facts are validated (names and animals as a few words of letters, age 1–14, colour from the fixed list) and the rule parsers fill gaps, so with no network the toy is exactly the offline script. Providers in order, all free tiers through OpenAI-compatible APIs: Groq → Cloudflare Workers AI → OpenRouter `:free` → Gemini; the model is chosen from each provider's live model list by preference patterns, not hard-coded. Failures fall through within a 6 s turn budget (401/403 off for the run, 429 rest by Retry-After or an hour for daily quotas, 404 re-pick the model, 400 retry without optional parameters, 5xx/timeouts rest 30 s). Replies are filtered on the toy side (two sentences, no markup, links, blocked words or requests for personal details; questions only in free talk); concern phrases (RU/EN list plus the model's flag) get a fixed gentle reply that points to a trusted grown-up. Measured on the owner's PC with Gemini Flash-Lite: about 0.5–0.7 s per turn. The house brain (P03) should keep the same contract; a TypeScript or Java port needs only the prompt, the JSON shape and the checks.
- **Memory of the child (revision 7).** `ChildProfile` keeps `memories` (day, topic, one sentence), capped at 60, de-duplicated, stored with the profile as `memory=` lines (profile format version 2; older readers ignore them). The LLM returns up to three new memories per turn under fixed topics; `safety::cleanMemory` refuses identifying or private details. The last 20 go back to the model as context in free talk; concerns are stored as the child's own words under topic `concern`, kept when the list is full, and never sent to a model or kept in the recent-turns context. After the introduction a stated change of age, colour or animal updates the profile. The simulator shows it all with F3 and `--show-memory`; on the house this becomes the parent's view (P05).
- **Companion mode (revision 8).** After the introduction `toy::brain::Companion` (`companion.hpp`) runs jokes and three games: riddles (10 Russian folk riddles, 10 classic English ones, a hint after the first miss, the answer after the second or on "не знаю" / "I give up"), guess my number 1 to 10 (higher or lower, answer after five tries) and guess the animal (up to three clues). "Ещё" repeats, "хватит" / "stop" ends, silence re-asks once and then ends the game. Offline it is all keyword rules and built-in content with a seeded xorshift RNG (headless runs stay repeatable; the window seeds from the clock). With an LLM, `Understanding` gains `activity` (joke, play, riddle, number, animal, stop) and `correct` (the model judges a riddle or animal guess loosely: diminutives, synonyms, the other language); `DialogueContext` carries the running game (kind, question, expected answer) and the prompt forbids saying the answer. The model may write a fresh joke (used only when it is a complete question-and-answer), a guess never changes the profile, a repeated activity for the running game is ignored, and free talk in the middle of a game is answered and then the game question comes back. The greeting for a known child now quotes a recent memory (never a concern) and offers a joke or a game; so do the end of the introduction and the offline free-talk line. Games stay brain-side of the P01 boundary; on the house they become the first "activities".
- **The toy's voice as a setting (revision 9).** Which voice speaks each language is a brain setting, not a core or backend choice (ADR 0001): `toy/brain/voices.hpp` has `VoiceInfo` (stable id, name, engine, gender, languages, licence note), `VoiceSettings` (`voice.ru=<id>`, `voice.en=<id>`, stored as its own HAL `Storage` blob `brain.voice`, so "start over" keeps it) and `VoiceBox`, a `Voice` that speaks with the voice chosen for the reply's language. Backends only register the voices they can run, each with a factory, so models load the first time they speak. A voice that speaks both languages is chosen for both, so the toy keeps one character; a missing voice falls back to the first one for that language, then to babble. For the parent app this maps onto two P01 messages to add to the contract: `voices.list` (the `VoiceInfo` list, with licence notes) and `settings.set` with `voice.ru` / `voice.en`, answered by the brain saying a short hello in the new voice (`LocalBrainLink::preview`). Simulator voices, all through sherpa-onnx 2.0.4 where neural: Supertonic 3 (10 speakers, RU+EN from raw text, OpenRAIL-M), Piper RU Irina/Denis/Dmitri/Ruslan (VITS; sherpa-onnx 2.x dropped eSpeak, so the simulator phonemizes with Piper's own `espeak-ng.dll` the way piper-phonemize does), and the Windows SAPI voices including the OneCore ones (Irina, Pavel). Every one was round-tripped through Parakeet on the owner's PC with the right words. On the house the same `VoiceBox` sits in front of whatever engines P03 runs.
- **Voice pitch (revision 10).** `VoiceSettings` also holds `voice.pitch` (semitones, −4..+12, default +3 for a slightly cartoonish voice), and `VoiceBox` applies it to whatever voice speaks (`toy/brain/voice_effects.hpp`: WSOLA time-stretch by 2^(n/12), then a windowed-sinc resample back to the original length, so the duration and the mouth timing stay the same and the formants rise with the pitch, which is what makes it sound like a cartoon). It is std-only and costs about 20–30 ms per sentence on the PC; on the house it runs after P03's synthesis. The parent app sets it with the same `settings.set` message (`voice.pitch`), and the brain answers with a short line at the new pitch. In the simulator: `[` / `]`, `--pitch N`, `run-sim.ps1 -Pitch N`. The start command with all options is at the top of the repository README.
- **Age adaptation and grown-up marks (revision 11, accepted).** Review of main showed age is collected (1–14) and sent to the model as a fact, but nothing adapts to it: the prompt is fixed at "aged 3 to 10" and "a 4-year-old understands", the safety filter and length caps are the same for every age, and built-in jokes, riddles and the number range (1–10) are one-size. [ADR 0003](../adr/0003-age-adaptation-and-feedback.md) proposes an age-band table (2, 3–4, 5–6, 7–8, 9–10+) read by the prompt, the content picker and a band-aware post-check, with an offline evaluation set instead of an inline judge; and a feedback path where a grown-up marks a toy line (simulator key, later the parent app over P01 `feedback.add`) and the brain stores notes in `brain.feedback` and applies them as prompt rules, "instead of X say Y" examples and a hard block on the marked line or built-in item. Notes can only make the toy stricter. The owner chose five bands (2, 3–4, 5–6, 7–8, 9–10+) and a mark scope split by reason (rude, scary, not funny or wrong fact: whole family; too hard or too easy: that child). Not built yet.
- **Age bands and grown-up marks, built (revision 12).** `toy/brain/age.hpp` holds the band table (2, 3–4, 5–6, 7–8, 9–10+; unknown age talks as 3–4; a pinned band from a grown-up wins; the stored age grows a year after it was said). The band drives the prompt (style, limits, joke kind, example reply), a deterministic post-check (`safety::fitToBand`: sentences and words per sentence, long words, scary words up to 6) and the built-in content (age-tagged jokes and riddles, number range 1–3 to 1–100, animal clue count). `toy/brain/feedback.hpp` keeps a grown-up's marks (`brain.feedback` in storage, apart from the profile): each reply now carries its source (built-in item id, `llm:<provider/model>`, `script`), marks go into the prompt as rules and better-line examples, marked built-in items are never picked again and a model reply repeating a marked line is dropped. Scope: rude, scary, not funny, wrong fact and other for the whole family; too hard, too easy, wrong for age for that child. In the simulator: X, F6, B, `--band`, script `mark` and `band` lines. For P01 this adds `feedback.add`/`feedback.list`/`feedback.set` and `settings.set age_band`, still to be written into the contract.
- **Hosted simulator for reviewers (revision 13, accepted: option A).** The owner wants more people to try the toy, mark its lines and tune it from a link. [ADR 0004](../adr/0004-hosted-simulator.md) compares four ways on Cloudflare: (A) core + brain compiled to WebAssembly and served as static assets, with a small TypeScript Worker that holds the LLM keys (`/api/llm` proxy), stores ADR 0003 marks in D1 and serves versioned behaviour packs; (B) the brain in a Durable Object behind P01, the toy in the browser; (C) the native `toy-sim` streamed from a Cloudflare Container; (D) a review site only, sessions recorded on PCs. Recommended: A now, moving to B once P01 exists. Tuning works through a **behaviour pack** (prompt sections, age-band table, jokes and riddles, extra blocked words) that the brain loads at start and reviewers edit as drafts the owner publishes; reviewers can only make the toy stricter. Speech in the browser is typed, Web Speech or optional Whisper on Workers AI (~4 neurons per 5-second turn); the voice is the browser's or one sherpa-onnx WASM Piper voice, since Workers AI has no Russian TTS. Grown-up reviewers only, behind Cloudflare Access; no audio stored. Fits the free Workers plan. The owner chose A on December 14, 2026. Not built yet.
- **Hosted simulator, first version (revision 14).** `toy/backends/web/src/web_main.cpp` puts the unchanged core, brain and bridge behind a C API for the browser (Emscripten 7.0.5, pthreads for the brain's `std::async` LLM calls; 0.5 MB of WebAssembly). It reuses `SimBoard`; storage is an in-memory map filled from and written back to the server, the brain's `HttpClient` is a synchronous XHR from the pthread to the Worker's `/api/llm`, the recogniser takes the browser's words, and the voice is the browser's `speechSynthesis` with a babble track for the mouth. `web/src/worker.ts` signs reviewers in (name + passcode now, Cloudflare Access when configured), keeps each reviewer's `brain.*` blobs in D1 (`smart-toy-sim`), proxies LLM calls with keys held as secrets and answers the brain's Cloudflare provider from the Workers AI binding, caps calls per reviewer, and lists everyone's marks. Deployed by `.github/workflows/web.yml` on pushes to `main`. See [web/README](../../web/README.md).

- **Hosted simulator deploy setup (revision 16).** `web/setup-cloudflare.ps1` gets the deploy going from the owner's Windows PC: GitHub and Cloudflare browser sign-ins, account choice, a deploy token from Cloudflare's pre-filled token page (a script cannot mint tokens; the token is verified against the account's Workers and the `smart-toy-sim` D1 database), a generated reviewer passcode, the repository secrets set with `gh secret set`, then the `web` workflow run and followed to the link. Values live in the git-ignored `setup-secrets.local.ps1` so reruns are silent; tokens are never printed. It needs Node.js 22.19 or newer (wrangler 4); older Node is caught up front.
- **Hosted simulator language switch (revision 17).** RU/EN buttons on the page send the child's own language request to the brain, so the switch goes through the same path as speech and is saved in the reviewer's `brain.profile`; no new C API.
- **Face and moods (revision 15).** The core draws the face through a `FaceRenderer` interface. `PlushFaceRenderer` is the new default: an analytic, anti-aliased, ball-lit plush face in portable C++17, one pass over the pixels with no frame-sized scratch buffer, so it stays in the core and runs on the ESP32. The first flat face stays as `classic`. `BrainReply` gains `mood` (neutral, happy, excited, sad, surprised, curious, sleepy, caring), which belongs in the P01 `reply.start`. The LLM names a mood with its reaction, and `brain::guessMood` picks one otherwise; a concern always gets `caring`. The core shows the mood while the line is said and for 3.5 s after. The mouth follows the voice: open with loudness, wide or round with the zero-crossing rate, teeth on hissing sounds. On the owner's PC a 240×240 frame takes 1.1 ms; the ESP32-S3 has not been measured. Options for a richer face on a Pi (Rive, OpenGL) and a designer pipeline (Lottie via LVGL 9/ThorVG) are compared in [face rendering](../research/face-rendering.md).
- **Reviewer comments and daily analysis (revision 18).** Each mark and each free-text comment on the hosted simulator is stored in the D1 `comments` table (migration `0002_comments.sql`) with its context: toy status, voice and browser, the deployed commit (`BUILD_SHA`), the face as a small JPEG at the line and at the comment, the last 120 conversation and diagnostic lines, and the last 8 LLM exchanges, which the web backend's `HttpClient` now keeps in a ring (`toy_llm_trace()`, bodies capped at 12 KB, model-list GETs skipped). The Worker adds `POST /api/comments` (signed-in, 900 KB cap) and `GET /api/comments/export` (bearer `FEEDBACK_EXPORT_TOKEN`). A daily scheduled Claude session reads new rows read-only through the Cloudflare connector, analyses each by [docs/feedback-reports/PROCEDURE.md](../feedback-reports/PROCEDURE.md) (verdict, severity, likely cause at the deployed commit, fix options by kind: code, LLM guard, context, prompt, content) and opens a report pull request in `docs/feedback-reports/`; it never changes code or Cloudflare. Reports anonymise reviewers and children because the repository is public.
- **Next.** The [P09 plan](../superpowers/plans/packages/09-simulator.md): a blind listening test of the voices through the toy speaker (children's preference); recognition accuracy on children's voices; P01 client and WebSocket transport with the house or a mock brain (phase 2); camera stills (3); fault injection and fidelity (4); `qemu-aarch64` and Espressif QEMU ESP32-S3 builds in CI (5); optional browser build (6).
