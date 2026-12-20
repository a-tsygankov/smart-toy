# Front link v1 · the round-screen device as the simulator's face, ears and voice

- **Status:** Draft for [ADR 0005](../adr/0005-device-front-end.md) (Proposed), December 20, 2026.
- **Machine-readable:** [contracts/front-link-v1.schema.json](../../contracts/front-link-v1.schema.json) (JSON Schema 2020-12) and the example session in [contracts/fixtures/front-link/](../../contracts/fixtures/front-link/).
- **Who builds what:** a shared C++ codec for both ends in `toy/link` (`toy::link`); the laptop side lives in `toy-sim` ("device mode"); the device side is an ESP-IDF firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.75; the eye art is a portable `FaceRenderer` in `toy/core` that both sides compile.

The device is a **front end**: it captures the microphone, plays audio, draws the face and reports touches, buttons and sensors. Everything else (the toy core with its turn logic, half-duplex rule and moods, and the brain) keeps running inside `toy-sim` on the laptop. The device keeps three reflexes of its own: a stop silences it at once, it animates the face between messages, and it shows its own status screens when the laptop is not there.

## 1. Roles and transport

| | Laptop (`toy-sim --device`) | Device (ESP32 front end) |
|---|---|---|
| Socket role | WebSocket **server** | WebSocket **client** |
| Address | `ws://<laptop>:8765/v1/device` (port configurable) | finds the laptop by §3 |
| Sessions | one device at a time; a second hello gets `error busy` | reconnects with backoff 0.5, 1, 2, 4, 8 s (cap 8 s, ±20 % jitter) |

- The device connects to the laptop, the same direction as P01 (toy to house), so the later move to a real P01 toy keeps the same path. `hello.role` tells the two apart.
- Plain `ws://` on the home network in v1. The link carries the child's voice, so §9 lists what keeps it local and what moves to `wss://` later.
- Turn off Nagle on both ends (`TCP_NODELAY`); audio frames are small and must not wait.
- Text frames are UTF-8 JSON objects with a `"type"` field. Unknown types and unknown fields are **ignored** (forward compatible). Binary frames carry audio (§5).
- Maximum text frame 8 KB; maximum binary frame 4 KB in v1.

## 2. Wi-Fi provisioning (device)

1. **USB serial, first.** The device implements the [Improv Wi-Fi serial protocol](https://www.improv-wifi.com/serial/) on its USB console. The SSID and password can then be sent from a browser page using ESP Web Tools, or from a small laptop script (`toy/tools/provision-front`). The same exchange can carry two vendor fields, the laptop address and the pairing token (§9), written to NVS next to the Wi-Fi credentials.
2. **Fallback, later: SoftAP page.** If no network is stored, or none of the stored ones is reachable for 60 s, and the PWR button is held for 3 s, the device opens an access point `SmartToy-XXXX` with a one-page form. It shows the network name and a QR code on the screen.
3. **Not now: BLE provisioning.** Espressif's `network_provisioning` over BLE needs a phone app and about 100 KB more flash and RAM; revisit for a product.

Stored in NVS (namespace `front`): up to 3 networks (SSID, password, last BSSID and channel for a fast reconnect), optional static laptop host and port, pairing token, device name. Holding BOOT for 10 s at power-on wipes the namespace.

The device keeps the association with modem sleep (`WIFI_PS_MIN_MODEM` while the link is up, because `MAX_MODEM` adds up to a beacon interval of delay to every downlink audio frame).

## 3. Finding the laptop

Any number of simulators may run on one network (a Windows PC, a Mac, a Linux box). Each one says who it is and how it is doing; the device lists them and the person picks one.

In order, the device tries:

1. **Stored host** from provisioning, if any (`front host`). Choosing a simulator on the picker clears it.
2. **UDP beacon and probe on port 47800.** Every simulator window broadcasts once a second to `255.255.255.255:47800` and answers a probe sent there. The window always does this unless started with `--no-device` (headless runs only with `--device`):
   ```json
   {"type":"smarttoy.sim","proto":1,"name":"Andrey-PC","host":"192.168.1.174","port":8765,"path":"/v1/device",
    "os":"windows","state":"idle","busy":false,"device":"","toy":"Bobo","lang":"ru","uptime_s":312}
   ```
   The device's probe is `{"type":"smarttoy.probe","proto":1,"device":"front-3a9f"}`. It takes the sender's IP from the datagram, not from the payload.
3. **mDNS (optional, later).** Service `_smarttoy._tcp`, TXT `proto=1`, `path=/v1/device`. On Windows the laptop registers it with `DnsServiceRegister`; the device browses with the ESP-IDF `mdns` component.

### 3.1 Beacon status fields (all optional; a v1 device ignores what it does not know)

| field | meaning |
|---|---|
| `os` | `windows`, `macos`, `linux` or `other` |
| `state` | the toy core's mode: `idle`, `listening`, `thinking`, `speaking`, `sleeping`... |
| `busy` | a device is linked now (a second device would take its place) |
| `device` | the linked device's name, `""` when none |
| `toy` | the toy's name from the simulator's profile, when the brain runs there |
| `lang` | `ru` or `en`, the profile's language |
| `uptime_s` | seconds since the simulator started |

When port 47800 is taken (a second simulator on the same computer on Windows), that simulator still sends beacons from another port but cannot answer probes; on macOS and Linux the port is shared (`SO_REUSEPORT`). If TCP 8765 is taken, a window that was not started with `--device` picks a free port and says so in its beacon.

### 3.2 Choosing one (device)

The device keeps the simulators heard in the last 5 s. After listening for 1.5 s it connects by itself to, in order: the one named by its stored choice (`pick`), the only one heard, or the only free one (not `busy`, or busy with this device). Otherwise it shows the picker.

### 3.3 The picker (device screen)

Title "Choose a simulator", one row per simulator (name and toy; the OS and `linked`, `busy: <device>` or the state below it), four rows a page, and the device's own name, IP, signal and firmware at the bottom. A tap on a row stores that simulator's name as `pick` and connects there at once, dropping the current link if it was another. A tap beside the rows turns the page, or closes the picker when linked. Holding BOOT for 2 s opens it (and closes it again); it closes on its own after 30 s when linked. While it is up, touches do not reach the face. Over USB: `front sims` lists what the device hears, `front sim <name>` or `front sim -` sets or clears the choice.

### 3.4 Where things are kept

The device keeps only how to reach a simulator: Wi-Fi networks, optional host, token, its name, volume cap and `pick`. Conversation history, facts, the child's profile, feedback marks and every other memory stay on the simulator it is linked to. The device is that simulator's remote microphone, speaker, screen and buttons; linking it to another simulator gives the child that simulator's toy.

The laptop's first run on Windows will ask to allow `toy-sim` through the firewall for private networks (inbound TCP 8765 and UDP 47800). The README for device mode says so.

## 4. Session

```
device                                       laptop
  │── hello ─────────────────────────────────▶│
  │◀──────────────────────────────── welcome ─│   (or error + close)
  │◀── eye / scene / sysinfo (initial face) ──│
  │◀──────────────────────────── ping (2 s) ──│
  │── pong ──────────────────────────────────▶│
  │── status (5 s and on change) ────────────▶│
  │── input {squeeze_down} ──────────────────▶│
  │◀──────────────────────────── mic {on} ────│
  │══ binary mic frames (20 ms) ═════════════▶│
  │── input {squeeze_up} ────────────────────▶│
  │◀─────────────────────────── mic {off} ────│
  │◀── eye {expression: thinking} ────────────│
  │◀───────────────── speaker {op:"start"} ───│
  │◀═════════════ binary speaker frames ══════│
  │── speaker_status (100 ms) ───────────────▶│
  │◀── binary frame with flags.last ══════════│
  │── speaker_status {queued_ms: 0} ─────────▶│
```

### hello (device → laptop, first frame)

```json
{"type":"hello","proto":1,"role":"front","device":"front-3a9f","fw":"0.1.0",
 "token":"optional-pairing-token",
 "board":"waveshare-esp32-s3-touch-amoled-1.75",
 "display":{"w":466,"h":466,"shape":"round","styles":["eye","plush","classic"]},
 "audio":{"rate":16000,"format":"pcm16le","frame_ms":20,"full_duplex":true,"codecs":["pcm16le"]},
 "caps":["touch","imu","battery","speaker","mic2","motor:ear"]}
```

- `audio.full_duplex` says the hardware can capture while it plays (true on the AMOLED-1.75: both codecs share one I²S at 16 kHz). It does not mean echo cancellation (`aec`); the laptop's half-duplex rule still turns the mic off while the toy speaks.
- `proto` is the major version. The laptop answers `error upgrade_required` if it does not speak it.
- `display.styles` lists the face renderers compiled into the firmware.
- `caps` names: `touch`, `imu`, `battery`, `rtc`, `speaker` (a speaker is attached), `mic2` (two microphones), `aec` (echo cancellation available, a later full-duplex mode), `motor:<id>` per mechanical output, `led:<id>` per light.

### welcome / error (laptop → device)

```json
{"type":"welcome","proto":1,"session":"b1c2…","rate":16000,"name":"Andrey-PC"}
{"type":"error","code":"upgrade_required","message":"laptop speaks proto 2"}
```

`code` is one of `upgrade_required`, `bad_token`, `busy`, `bad_message`. After an `error` the laptop closes the socket; on `busy` the device retries after 8 s.

### ping / pong (laptop → device every 2 s)

`{"type":"ping","t":123456}` → `{"type":"pong","t":123456,"dt":51234}` where `t` is echoed and `dt` is the device's own monotonic ms. The laptop uses it for the round-trip time and shows it in the simulator's status bar. No word from the device (pong or anything else) for 10 s: the laptop drops the session and the core sees the device as gone (eyes go to the laptop window again).

### status (device → laptop, every 5 s and on a change)

```json
{"type":"status","battery":82,"charging":false,"temp_c":38.5,"rssi":-58,"heap_kb":143,"psram_kb":5120}
```

Maps to HAL `Power::status()`. Missing fields keep their last value.

## 5. Audio

| | Uplink (mic) | Downlink (speaker) |
|---|---|---|
| Format | PCM16LE mono 16 kHz | PCM16LE mono 16 kHz |
| Frame | 20 ms = 320 samples = 640 bytes | 20 ms = 640 bytes (the last frame may be shorter) |
| Bit rate | 256 kbit/s while the mic is on | 256 kbit/s while speaking |
| When | only between `mic {on:true}` and `mic {on:false}` | between `speaker {op:"start"}` and the frame flagged `last`, or `speaker {op:"stop"}` |

16 kHz matches the core, the recogniser and the AMOLED board's codecs, which the [voice bench](../../bench/voice-eval/README.md) already runs at 16 kHz full duplex. The device resamples nothing.

### Binary frame header (4 bytes, both directions)

| Byte | Field | Values |
|---|---|---|
| 0 | `kind` | `1` PCM16LE 16 kHz mono; `2` reserved for Opus (v1.1, §10); other values are ignored |
| 1 | `flags` | bit 0 `first`: first frame of a speaker stream, or first mic frame after `mic on`; bit 1 `last`: last frame of a speaker stream; other bits 0 |
| 2–3 | `seq` | uint16 little-endian, per direction, +1 per frame, wraps |

Then the payload. A gap in `seq` on the uplink is filled with silence by the laptop (the recogniser needs real time); a gap on the downlink is just played through.

### Microphone

- `{"type":"mic","on":true}` starts capture, `{"type":"mic","on":false}` stops it. The laptop's remote `Mic` backend sends these from `Mic::start()` and `Mic::stop()`, so the core's half-duplex rule (no capture while the toy speaks) still decides.
- The device sends one channel. With two microphones (`mic2`), v1 sends the first one; beamforming or ESP-SR's AFE is a later device-side change that keeps the wire the same.
- **Mute** is enforced on the device: while a mute input is active it sends no mic frames even if `mic on`, and reports `input mute_on`.

### Speaker

- `{"type":"speaker","op":"start"}` opens a stream; binary frames follow; the frame with `flags.last` ends it. `{"type":"speaker","op":"stop"}` flushes the device's queue at once (the core's `Speaker::stop()`).
- **Pacing.** The laptop keeps at most 300 ms of audio queued on the device (writes ahead, then paces to real time). The device's buffer holds 2 s; frames beyond that are dropped and counted.
- **Prebuffer.** The device starts the codec after 60 ms of audio or the `last` frame, whichever comes first.
- **speaker_status (device → laptop)** every 100 ms while playing and once when the queue drains:
  ```json
  {"type":"speaker_status","queued_ms":180,"played_frames":42,"underruns":0,"dropped":0}
  ```
  The laptop's `Speaker::pending()` is the audio it has sent minus `played_frames`, corrected by `queued_ms` at each report. That keeps the core's "mouth follows what the child hears" timing right for the laptop preview.
- **Volume:** `{"type":"volume","percent":70}` (HAL `Speaker::setVolume`). The device caps it with its own maximum from NVS.

### Latency targets (measured in phase 2, labelled *board*)

| Path | Target p95 | Made of |
|---|---|---|
| Stop pressed → silence | ≤ 30 ms | device only (local flush) |
| Squeeze → `mic on` → first frame at laptop | ≤ 120 ms | touch poll + input + round trip + 20 ms frame |
| Mic sample → laptop | ≤ 80 ms | 20 ms frame + Wi-Fi + TCP |
| Laptop `Speaker::write` → heard | ≤ 150 ms | Wi-Fi + 60 ms prebuffer + codec |
| `eye` message → drawn | ≤ 50 ms | Wi-Fi + next frame |

## 6. Face and screen

The device **draws the face itself** from a few parameters, using the same portable C++17 renderers as the simulator (`toy/core`: `FaceRenderer` and `SceneRenderer`), so the laptop never streams pixels. Messages are sent **on change**, not per frame.

### eye (laptop → device)

```json
{"type":"eye","style":"eye","expression":"listening","mood":"happy","mood_level":0.8,
 "look":{"x":0.2,"y":-0.1},"accent":"#ffcc00","dim":false,"muted":false,"brightness":80}
```

| Field | Values |
|---|---|
| `style` | a name from `hello.display.styles` (the core's `FaceStyle`: `eye`, `plush`, `classic`; `minion` is accepted as another name for `eye`); unknown falls back to the device's default |
| `expression` | `neutral`, `listening`, `talking`, `muted`, `sleepy`, `hot`, `thinking` (core `Expression`) |
| `mood`, `mood_level` | `neutral`, `happy`, `excited`, `sad`, `surprised`, `curious`, `sleepy`, `caring`; 0..1 (core `Mood`) |
| `look` | optional gaze override, −1..1; absent = the device's idle gaze |
| `accent` | `#rrggbb` iris or skin tint (the child's favourite colour), or `null` |
| `dim`, `brightness` | idle dimming; panel brightness 0–100 (HAL `Eyes::setBrightness`) |
| `muted` | draw the muted marker |
| `mode` | reserved: `face` (default) or `off` (panel off) |

Fields left out keep their last value. **On the device, not on the wire:** blinking, idle gaze drift and the mouth while speaking. The mouth follows the audio the device is actually playing (level and zero-crossing rate, as the core does today), so it is in sync with what the child hears, whatever the Wi-Fi delay. A character with no mouth (the minion eye, `GoggleEyeRenderer`) uses the same level, plus the microphone's loudness while listening (`EyePose::hearLevel`, also measured on the device), to move the pupil and lids. Idle saccades are drawn on the device too.

**Render size.** At 466×466 the device draws at half size (`CoreConfig::eyeRenderScale = 2`, 233×233) and enlarges it; the eye took about 1.3 ms a frame at that size on a PC. The ESP32-S3 frame time is measured in phase 2.

New characters add optional fields to `eye` (for example `pupil` 0..1 or `lid` 0..1, which would map onto the minion eye's pupil size and upper lid; not used yet); a renderer ignores fields it does not use, and the schema allows extra fields.

### scene and caption (laptop → device)

```json
{"type":"scene","kind":"number","text":"Маша","number":4,"rgb":"#3366ff"}
{"type":"caption","text":"Как тебя зовут?"}
```

`kind` is the core's `SceneKind`: `eyes`, `caption`, `number`, `colour`, `celebrate`. The device draws it with the core's `SceneRenderer` and its compiled-in Latin + Cyrillic font. `caption` is a subtitle line under the face (empty string hides it).

### sysinfo (laptop → device)

```json
{"type":"sysinfo","title":"Laptop link","lines":["Andrey-PC 192.168.1.20","RTT 14 ms","Brain: local, LLM groq"],"ms":5000}
```

A text page for `ms` milliseconds (0 = until the next `eye`/`scene`). Up to 8 lines; the device wraps and fits them to the round panel. On the device it is `ToyCore::showPage(title, lines, ms)`: the minion eye dives into its pupil and shows the lines inside it, stepping through a long page. A squeeze returns to the face.

### text (laptop → device)

```json
{"type":"text","text":"Сейчас будет сказка!","ms":4000}
```

One block of free text in the face's text panel (`ToyCore::showText(text, ms)`), up to 400 characters.

### Screens the device shows on its own

Without a session it never shows a blank panel:

| State | Screen |
|---|---|
| No Wi-Fi stored | "Connect me" with the device name; QR for the SoftAP once that exists |
| Joining Wi-Fi / looking for the laptop | sleepy face with a small status line ("Wi-Fi…", "Looking for the laptop…") |
| Connected, before the first `eye` | neutral face |
| Link lost | sleepy face, mic off, speaker flushed, reconnecting |
| Long-press of BOOT (2 s) | local info page: firmware, IP, RSSI, laptop name, RTT, battery, heap |

## 7. Inputs and sensors (device → laptop)

```json
{"type":"input","kind":"squeeze_down","t":51234}
```

| `kind` | From (AMOLED-1.75) | Maps to |
|---|---|---|
| `squeeze_down` / `squeeze_up` | hold the touch screen or BOOT, then release; later an FSR or switch inside the plush on a header GPIO | HAL `SqueezeDown` / `SqueezeUp` |
| `stop` | double tap on the screen (PWR short press too, if the AXP2101 reports it) | HAL `StopPressed` (device has already flushed its speaker) |
| `mute_on` / `mute_off` | a mute switch on a header GPIO, if fitted | HAL `MuteOn` / `MuteOff` |
| `tap`, `long_press` | touch gestures, reported as well as squeeze | not in the HAL yet; the laptop logs them |
| `shake`, `pickup`, `tilt` | QMI8658 IMU (optional `x`, `y`, `z` in g) | not in the HAL yet; for later games and the minion eye's "dizzy" look |

`t` is the device's monotonic ms. The device debounces; the laptop must not need to.

## 8. Mechanics

```json
{"type":"motor","id":"ear","deg":120,"ms":250}
{"type":"motor","id":"ear","off":true}
{"type":"led","id":"cheeks","rgb":"#ff8080","ms":300}
```

- `id` names an output listed in `hello.caps` as `motor:<id>`; default `ear` (today's HAL `Motor`). `deg` 0..180, `ms` is the move time (the device ramps; 0 = jump), `off` releases the servo (HAL `Motor::disable`).
- The AMOLED-1.75 has three free GPIOs and a UART on its 2.54 mm header. A hobby servo there needs its own 5 V supply with a common ground; the device's LEDC drives the signal. Which parts the minion body actually moves (eyelid, arms, goggle) is open; each becomes a named `motor:<id>` without a protocol change.
- **Device safety:** it stops every motor when the link drops, on `stop`, and above its temperature limit, and it clamps each motor to the range stored for it in NVS.

## 9. Privacy and safety

- The link stays on the home network. Nothing on it goes to the internet; the laptop's brain sends text to an LLM as it does today, never audio.
- The device sends microphone audio only while the laptop has turned the mic on and mute is off, and shows the `listening` face while it does (the laptop sets it; the device also forces a small mic marker on its own whenever it is sending).
- **Pairing token.** A random 128-bit token is created by `toy-sim` (shown in its device panel) and given to the device during provisioning. With a token configured on the laptop, a hello without it gets `bad_token`. It keeps a neighbour's device or a stray script from attaching to the simulator; it does not encrypt.
- **Later (before the toy leaves the bench):** `wss://` with the laptop's self-signed certificate pinned by fingerprint during provisioning. mbedTLS needs tens of KB of internal RAM on the S3 (not measured here); check it next to the display buffers before switching.

## 10. Versions and what comes next

- **v1.0** (this document): PCM, `ws://`, UDP discovery, everything above.
- **v1.1, backward compatible:** Opus (`kind 2`, 16 kHz, 20 ms, about 24 kbit/s, negotiated by `audio.codecs` in hello and `welcome.codec`), mDNS, `led`, IMU events, full duplex with `aec` (the laptop then leaves the mic on while speaking and does barge-in).
- **v2:** the toy core moves onto the device (ADR 0001 topology T1) and the device speaks P01 to the brain. The audio frames and the `eye`/`scene` vocabulary are meant to carry over into P01's `reply.*` and display scene messages.
