# P04 · ESP32 firmware and host emulation

**Own** firmware/{CMakeLists.txt,main/,components/,partitions.csv}, firmware/host-tests/, tests/device/. ESP-IDF with a portable C++ state machine, board-specific drivers and Unity/CTest. Target the XIAO ESP32S3 Sense with a GC9A01 round LCD, a MAX98357A I²S amplifier and the onboard PDM mic, per the pin budget in the [architecture handoff](../../../handoffs/architecture.md). Reuse Xiaozhi driver and message patterns where they fit; no upstream board profile for this combination has been confirmed. Provide simulator-friendly interfaces for clock, flash, transport, display, microphone, speaker, shutter and motor.

### 1. Prove device behavior on a host

- [ ] Define Idle, Listening, Sending, Speaking, Paused and Offline states. Physical stop cancels current capture, playback and movement immediately. Physical mic mute disables capture independently of network state. Local squeeze provides eye feedback while connectivity is negotiated.
- [ ] Implement a bounded encrypted retry queue with write-before-send and remove-after-saved. Persist IDs through reset. Reconcile device enrollment and capture permission on reconnect. Specify queue size using actual flash/SD and audio format; at the XIAO's 16 kHz mono 16-bit capture, 30 seconds requires 0.96 MB before overhead (1.44 MB at 24 kHz). Set a shorter capture limit if storage cannot support it.
- [ ] Test partial write, lost acknowledgement, full queue, repeated press, mic mute during upload and expired command. Document which bytes were captured before muting. On overflow signal recording unavailable and keep tap games usable.
- [ ] Run cmake -S firmware/host-tests -B build/fw-host, cmake --build build/fw-host and ctest --test-dir build/fw-host --output-on-failure. Replay P01 vectors unchanged.

### 2. Bring up the exact board

- [ ] Confirm the board revision, camera sensor (OV5640 or OV3660), external storage and pin map. Set up 16 kHz PDM capture, half-duplex I²S playback (capture muted while speaking, a squeeze interrupts), GC9A01 eyes with PWM backlight dimming, and the local listening animation. Advertise the capture rate and half-duplex audio in hello. Include an encrypted credential store, scoped device enrollment and certificate validation. Never ship a shared device secret.
- [ ] Schedule bounded audio buffers above animation and camera transfers. Animate ears outside capture by default. Return one JPEG per house capture request on the same socket, bound to that turn, or a refusal when the shutter or capture-enable is off. Keep Wi-Fi associated in modem sleep while idle. Step TX power down while logging RSSI from inside the stuffed body. Read the internal temperature sensor and refuse captures, dim the display and end the session above a set threshold.
- [ ] Run idf.py -C firmware set-target esp32s3 and idf.py -C firmware build in the pinned toolchain. Report image size, partition headroom and board-dependent tests. Use an adult bench to measure interruption latency, power-cycle replay and audio gaps. With no hardware, submit host tests and build output and leave physical results pending.
