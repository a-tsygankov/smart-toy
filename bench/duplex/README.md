# How well the toy hears a child over its own voice

Offline measurement for [ADR 0011](../../docs/adr/0011-talking-over-the-toy.md): the core's `DuplexEar` and `VoiceDetector` on a simulated room, without a speaker or a microphone.

1. Put 16 kHz mono 16-bit WAV files in a working folder: `toy0.wav` to `toy3.wav` (the toy's lines, for example from `toy-sim --say`) and `kid0.wav` to `kid7.wav` (what the child says).
2. `python room.py OUT echo_db kid_db delay_ms ppm drive` (needs numpy) writes `OUT_ref.wav` (sent to the speaker), `OUT_mic.wav` (heard in the room) and `OUT_marks.txt` (where the child speaks). `echo_db` and `kid_db` are levels in the microphone, `ppm` is the drift between the two sound clocks, `drive` how hard the speaker distorts. Example: `python room.py b -8 -22 180 0 1`.
3. `duplex_bench OUT_ref.wav OUT_mic.wav OUT_marks.txt CLEAN.wav [STT_DIR]` prints how much echo was removed, the delay found, which of the child's utterances were noticed, and false alarms. With a speech recogniser folder it also prints what is recognised before and after cleaning.

Build the bench by hand against a finished `toy` build folder. It is not part of the CMake project:

```
T=toy; B=build
LIBS=$(find $B -name 'libtoy_*.a')
g++ -std=c++17 -O2 -I$T/core/include -I$T/hal/include -I$T/brain/include -I$T/bridge/include \
  -I$T/backends/sim/src -I$T/backends/sim/third_party bench/duplex/duplex_bench.cpp \
  $T/core/src/duplex_ear.cpp $T/core/src/voice_detector.cpp $LIBS $LIBS -lpthread -ldl -o duplex_bench
```

Results are in the ADR. They are simulated: a real speaker, room and child have not been measured.
