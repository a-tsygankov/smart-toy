# P04 · ESP32 firmware and host emulation

**Own** firmware/{CMakeLists.txt,main/,components/,partitions.csv}, firmware/host-tests/, tests/device/. ESP-IDF with a portable C++ state machine, board-specific drivers and Unity/CTest. Begin from the pinned Waveshare files in the research. Provide simulator-friendly interfaces for clock, flash, transport, display, microphone, speaker, shutter and motor.

### 1. Prove device behavior on a host

- [ ] Define Idle, Listening, Sending, Speaking, Paused and Offline states. Physical stop cancels current capture, playback and movement immediately. Physical mic mute disables capture independently of network state. Local squeeze provides eye feedback while connectivity is negotiated.
- [ ] Implement a bounded encrypted retry queue with write-before-send and remove-after-saved. Persist IDs through reset. Reconcile device enrollment and capture permission on reconnect. Specify queue size using actual flash/SD and audio format; at 24 kHz mono 16-bit, 30 seconds requires 1.44 MB before overhead. Set a shorter capture limit if storage cannot support it.
- [ ] Test partial write, lost acknowledgement, full queue, repeated press, mic mute during upload and expired command. Document which bytes were captured before muting. On overflow signal recording unavailable and keep tap games usable.
- [ ] Run cmake -S firmware/host-tests -B build/fw-host, cmake --build build/fw-host and ctest --test-dir build/fw-host --output-on-failure. Replay P01 vectors unchanged.

### 2. Bring up the exact board

- [ ] Confirm board revision, recovery image, external storage and pin map. Set up 24 kHz codec/display and local listening animation. Include an encrypted credential store, scoped device enrollment and certificate validation. Never ship a shared device secret.
- [ ] Schedule bounded audio buffers above animation and camera transfers. Animate ears outside capture by default. Check one-shot JPEG via separate Sense if used. Pair that endpoint to the same household and bind each image to a specific requested game turn.
- [ ] Run idf.py -C firmware set-target esp32s3 and idf.py -C firmware build in the pinned toolchain. Report image size, partition headroom and board-dependent tests. Use an adult bench to measure interruption latency, power-cycle replay and audio gaps. With no hardware, submit host tests and build output and leave physical results pending.
