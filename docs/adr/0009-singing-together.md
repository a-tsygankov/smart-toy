# ADR 0009 · Singing together: the toy listens while it sings

- **Status:** Accepted (December 21, 2026): the owner chose "in steps, turns first" (the Decision below). Step 1 built the same day, step 2 on December 22 (see Outcome); step 3 not started.
- **Deciders:** project owner
- **Related:** [Sing-along research](../research/sing-along.md) §2 and §8 (together mode, HAL needs), [singing games](../research/singing-games.md) (games 2, 3, 14, 15), [singing voice](../research/singing-voice.md) (DiffSinger in `toy-sim`), [ADR 0001 HAL](0001-hardware-abstraction-layer.md), [ADR 0005 device front end](0005-device-front-end.md) and [front link v1](../protocols/front-link-v1.md), `toy/brain/src/companion_songs.cpp`, `toy/brain/include/toy/brain/music.hpp` (`Performer`), `toy/core/src/toy_core.cpp`, `toy/backends/esp32/main/board.cpp`

## Context

Andrey asked (December 21, 2026) for interactive singing: the toy (or both) start a song, the toy listens to the child's voice and reacts: it joins in when the child pauses or forgets the words, sings the chorus with them, and so on.

What the toy does today:

- **Songs are turns, and listening needs a squeeze.** Finish the line and echo songs (`companion_songs.cpp`) sing up to a gap, then set `expectAnswer` with `answerWaitMs` (5 to 7 s by band). The child squeezes, sings or says the word, lets go, and the recogniser (Parakeet) plus the rules decide. Silence means the toy sings the word itself. `ToyCore` is half duplex: the mic is closed while the toy plays.
- **A song is one mixed buffer.** `Performer` renders the sung phrases (DiffSinger in `toy-sim`, PSOLA elsewhere) and the tone underneath into one mono PCM stream. There is no separate vocal track whose loudness could change while it plays.
- **The HAL has no echo reference.** `Speaker` reports only `pending()`; `Mic` has no capture timestamp and no "can capture while playing" flag (sing-along §8).
- **The round-screen board can do echo cancellation in hardware.** The Waveshare ESP32-S3-Touch-AMOLED-1.75 runs ES8311 (speaker) and ES7210 (mics) on one I2S clock, and Waveshare's hardware reference lists the ES7210 as "four-channel audio ADC connected to two onboard microphones and a playback-reference path". The firmware opens two of the four channels today; which of them is the reference is *to verify*. The board has no speaker yet, so `toy-sim --device --laptop-speaker` plays on the PC while the board's mic listens.

Why it is hard: in a plush the speaker sits centimetres from the mic, so the toy's own singing is far louder at the mic than a child a metre away. Recognising *words* in a child's singing is harder still: Parakeet is already weak on Russian singing from a clean synthetic voice (singing voice §4), and published online lyrics-to-audio alignment tracks adult opera singers with about 0.8 s mean error, 78 to 89 % within 1 s, and about 280 ms built-in delay ([Brazier and Widmer 2021](https://arxiv.org/abs/2107.14496)). That is too coarse to decide "the child forgot the next word".

## The key idea: the toy keeps the clock, and joining is a volume change

Every option below shares one design, because it removes most of the latency problem:

1. **The toy leads the song and keeps its time.** It always knows which note and word come next, so it never has to work out where the child is from the words; it only has to know *whether the child is singing right now*.
2. **The toy's vocal always plays, in time, as a separate track.** When the child sings, the vocal is turned down (or off) and only the tune and backing go on; when the child stops, the vocal comes back up. "Joining in" is a 100 ms volume ramp on audio that is already playing, not a new phrase to synthesise, so it can happen at the next syllable.
3. **The question asked of the mic is yes or no: is the child singing?** Voice activity plus a steady pitch for at least about 150 ms. That works on singing in any language, does not need the words, and a yes/no is far more robust to leftover echo than speech recognition.
4. **Ducking makes the echo small exactly when it matters.** While the child sings, the toy's vocal is quiet, so there is little of the toy at the mic. The hard case, both singing loud at once, is the chorus, where the toy needs no decision: it just sings.

```
pack / performance                           mic (+ echo reference where there is one)
  vocal stem ──► gain ─┐                       │
  tune/backing stem ───┼─► mix ─► speaker      ▼
  timing map ─┐        ▲              echo cancel or echo gate ─► VAD + pitch ─► "child singing?" every 20 ms
  (notes, words,       │                                                       │
   lines, chorus)      └──────── singing-together controller ◄─────────────────┘
                                  child sings → duck vocal to −18 dB (silent at a "child's line")
                                  child silent ≥ ~1 beat where notes are due → vocal back at next syllable
                                  chorus → full vocal, no decision; "стоп"/squeeze → stop at once
```

**What the child hears, by situation:**

| Situation | Toy does |
|---|---|
| Child starts singing with the toy | Vocal fades to a soft guide within about 0.3 s; tune keeps going |
| Child pauses or forgets in the middle of a line | After about one beat of silence where notes are due, the vocal comes back at the next syllable, softly first (a prompt), full if the silence goes on |
| Child comes back in | Vocal fades back to the guide |
| Chorus (marked in the song) | Both sing; the vocal is full; the eye "sings" with them |
| A line marked for the child (echo songs, finish the line) | Toy stays silent with only the tune; if nothing comes it sings the line softly, as today |
| Child is late at a line start | The toy waits up to a beat at the line boundary (a small fermata) before going on |
| Child talks instead of sings, or says "стоп" / "хватит", or squeezes | Stop the song at once (the existing stop reflex); speech-like voice with no steady pitch goes to the recogniser |
| Child silent for two lines | Toy sings on alone, then asks "Поём дальше?" at the end of the verse, as the three-silences rule does today |

No grading, no "wrong words", no recordings: the toy reacts only to *singing or not singing*, which keeps the rule of sing-along §1 and §7.

## Options considered

The options differ in **how the toy hears the child while sound is playing**.

### A. No echo cancellation: open the mic only in the child's parts

The toy plays nothing (or only soft beat clicks) while the child is expected to sing, and listens then; whenever the toy sings, it does not listen. Listening opens automatically, with no squeeze. Beat clicks, if used, are skipped by the detector because the toy knows exactly when it plays them.

- **Gives:** the finish-the-line and echo songs without the squeeze, and a toy that waits for a slow child and fills in a forgotten word within about half a second. Child-and-toy lines in turns, choruses sung by the toy with the child joining unheard.
- **Does not give:** joining in when the child stops in the middle of a line the toy is also singing, or noticing the child singing along during the toy's lines.
- **Runs on:** everything as it is: `toy-sim` with the PC's mic, `toy-sim` with the board, the hosted simulator, a future XIAO. No new libraries; only a VAD and a pitch tracker (YIN, a few hundred lines; SwiftF0 later).
- **Cost:** small. A change to the song games, a hands-free listening window in `ToyCore`, and the pitch tracker.

### B. Echo gate: predict how loud the toy's own sound is at the mic

No sample-exact cancellation. A short chirp at song start measures how loud the toy's playback is at the mic in a few frequency bands; during the song the detector compares the mic's energy with the predicted echo of what was just played and says "child" only when the mic is clearly above it (for example 6 dB over the prediction, with a steady pitch that is not the toy's own note).

- **Gives:** duck-and-join while the toy's vocal is ducked, which is the main case. With the vocal at full, only a loud child is noticed.
- **Works across two clocks.** The board's mic and the PC's speaker (`--laptop-speaker`) run on different clocks over Wi-Fi, which breaks a sample-exact canceller; an energy comparison over 50 to 100 ms windows does not care.
- **Runs on:** every setup, in the brain (PC) or on the board.
- **Cost:** small to medium; needs tuning on real rooms and toys, and a few false "child" or "no child" decisions are expected near loud notes.

### C. Real echo cancellation where the speaker and mic share a clock (recommended for together mode)

Subtract the toy's own sound from the mic with an adaptive filter fed the exact samples played.

| Setup | Canceller | Notes |
|---|---|---|
| Round board with its own speaker (when it arrives) | ESP-SR audio front end (AFE): AEC + VAD, 16 kHz, one mic + the ES7210 playback-reference channel, the reference as the last interleaved channel | Espressif's ESP32-S3 benchmark for one mic plus reference with AEC, VAD and wake word: about 8 % CPU for feeding plus 15 % for fetching on one core, 72 KB internal RAM, 0.7 MB PSRAM ([ESP-SR benchmark](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/benchmark/README.html)). The board has 8 MB PSRAM. The AFE also gives a VAD state per frame. |
| `toy-sim` on a PC, PC mic and PC speaker | Windows: the system's AEC with the toy's output chosen as the reference (`IAcousticEchoCancellationControl`, Windows 11 build 22621 and later). Linux/macOS: [webrtc-audio-processing](https://www.freedesktop.org/software/pulseaudio/webrtc-audio-processing/) 2.1 (BSD, Meson; "tested on Linux only") or speexdsp (BSD) | Laptop speakers and mics are made for calls, so this is the easiest place to start. |
| Hosted simulator in a browser | `getUserMedia({audio: {echoCancellation: true}})` | Chrome's canceller takes the reference from the browser's own output, but whether it reliably removes Web Audio playback (not only WebRTC call audio) is *to verify* in Chrome, Safari and Firefox. |
| Board mic, PC speaker (today's `--laptop-speaker`) | Not sample-exact: two clocks, Wi-Fi jitter | Use B here. |

- **Gives:** everything in the table above, including noticing the child during the toy's full-volume lines (within limits: one mic and a small speaker in a plush is the hardest case, sing-along §8), and a cleaner signal for the later steps (the child's key and tempo).
- **Cost:** medium. New HAL pieces (play position, capture time, full-duplex flag, an `EchoCanceller` seam, sing-along §8), stems from `Performer`, ESP-SR in the firmware, and a change to the front link (below).

### D. Follow the child: score following and lyric alignment

The child leads: the toy tracks where the child is in the song by pitch and note onsets (online DTW against the known melody) and by words, and follows their tempo and key.

- **Gives:** the most "human" duet, and rounds.
- **Cost and risk:** high. Children drift in pitch and tempo, sing words wrong or hum, and lyric tracking is about a second off even for adult singers (above). Needs C underneath.
- **Verdict:** a later step (sing-along phase 4 and singing games #14 and #15), not the first build. Small parts of it fit earlier: waiting at a line start for a late child (in all options) and moving to the child's key at the next verse once C gives a clean pitch.

### Not considered further

- **Lyric recognition as the trigger** for "forgot the words": too slow and too inaccurate on children's singing (above); a child humming "la la" or singing their own words is fine anyway.
- **Headphones or a clip-on mic for the child:** not a toy.
- **A cloud service** for any of it: the child's voice would leave the house (sing-along §7).

## Where each part runs

The split keeps [ADR 0001](0001-hardware-abstraction-layer.md): fast reactions in the core, near the speaker and mic; songs and understanding in the brain.

| Part | Where | Why |
|---|---|---|
| Song, stems and timing map (notes, words, lines, chorus, child's lines) | Brain (`Performer`, song catalogue) | It already renders the songs |
| Mixer with a vocal gain, the "child singing?" detector, the duck/join decisions, stop | Core, on whatever plays the audio | A decision must reach the speaker within about 100 ms; a round trip through the brain would not |
| Echo cancellation | Backend (ESP-SR on the board, the OS or webrtc on a PC, the browser) behind an `EchoCanceller` seam | Hardware-specific |
| Recognising "стоп" or speech during a song | Brain, on short voiced segments that do not look like singing | Uses the existing recogniser |

**Latency budget.** At 100 beats per minute a beat is 600 ms. Detecting silence where a note was due takes about 300 to 400 ms (children start late, so the detector waits for a note's onset plus a margin), the volume ramp 100 ms, and the toy joins at the next syllable onset: in practice the child hears the toy come back within one or two syllables. That is how a grown-up prompter sounds too.

**Device mode (the round board as the toy's front end).** The front link sends one mixed PCM stream and the laptop runs up to 300 ms ahead ([front link v1](../protocols/front-link-v1.md)). A vocal gain decided on the laptop would reach the speaker up to 300 ms late, and the board's echo canceller needs the exact samples it plays. So together mode on the board needs **front link v1.1**: two audio streams in each frame (tune/backing and vocal), a timing map sent with the song, and the board doing the detection (ESP-SR VAD after AEC, YIN pitch) and the vocal gain locally, reporting "child singing" events to the laptop for logs and the brain. Gap mode (option A) needs no link change: the board already streams its mic.

## Decision

**Proposed, for the owner to confirm:** build in steps, each usable on its own.

1. **Step 1, option A (hands-free turns), everywhere.** Finish the line and echo songs listen without a squeeze during the child's part; a VAD plus YIN pitch decides "sang / spoke / silent"; the toy fills in a forgotten word after about one beat instead of 5 to 7 s; a small wait for a late child at line starts. `Performer` starts producing separate vocal and tune stems and a timing map (needed by every later step). Runs in `toy-sim`, the hosted simulator and device mode with no new libraries.
2. **Step 2, option C with B as the fallback: duck and join.** The "help me sing" mode from the table above and choruses together, first in `toy-sim` with the PC's own mic and speaker (Windows AEC or webrtc), then on the board once its speaker is fitted (ESP-SR AFE, front link v1.1). Where no sample-exact canceller is possible (board mic with the PC speaker), the echo gate (B).
3. **Step 3, parts of D:** the child's key at the next verse, gentle tempo following, rounds and harmony for 7 and up.

Why: step 1 gives most of what the child notices (no squeeze, a quick prompt when they forget) on every setup at once, and builds the stems and timing that steps 2 and 3 need anyway. Step 2 puts the hard part (echo) first where it is easiest (a PC made for calls), and the board's hardware reference path means the toy itself can do it later without new hardware. D is left until there is real data from children.

## Consequences

- **Privacy and the squeeze rule change.** The mic opens without a squeeze during a song the child started or accepted. It stays a turn-like window: only inside a song, the eye shows that the toy is listening, the audio is processed in memory and dropped, only "sang / did not sing" counts are kept, nothing goes to the cloud. A song still never starts on its own. This needs the owner's yes (question 2) and the parent app should show it.
- **HAL additions** (sing-along §8): play position and capture time on one clock, a full-duplex capability flag, an `EchoCanceller` seam; the core picks gap or together mode from the flag.
- **`Performer` and songs:** stems (vocal, tune/backing) and a timing map per performance; song lines gain `chorus` and `child` marks. Existing songs keep working (no marks: the toy sings everything as today).
- **Front link v1.1** for together mode on the board: two streams, a timing map message, a vocal-gain reflex on the board, "child singing" events. Old firmware keeps gap mode.
- **Testing without children's recordings.** Scripted runs in `toy-sim` with a WAV as the "child" (adult volunteers singing, pausing on purpose), played into the mic path, and checks on when the toy joined; the board's echo reduction measured with a song played and a fixed voice recording from a second speaker. No child audio is collected (journal rule).
- **CPU:** YIN and the gate are negligible; ESP-SR AEC about a quarter of one ESP32-S3 core by Espressif's figures; on a PC well under 5 % of a core.

## Outcome: step 1 built (December 21, 2026)

The owner's other open questions (below) were not answered, so the recommended defaults were taken: listen without a squeeze only inside a song, the toy leads the tempo, and singing counts whatever the words.

- **`toy/core/voice_detector.hpp`** (`VoiceDetector`, portable C++17): per 20 ms frame, loudness against a running noise floor and YIN pitch; voice = loud enough and periodic; "started" after 100 ms of voice in a row; held notes (pitch within 0.7 semitone for 140 ms) adding up to 280 ms mean *sang*, otherwise *spoke*. The first 120 ms after the toy stops are ignored (its last note still rings).
- **`ToyCore`**: `BrainReply` gains `handsFree` and `handsFreeStartMs`. When such a reply (with `expectAnswer`) ends, the mic opens by itself (the eye shows listening). No voice by `handsFreeStartMs`: `noAnswer()` at once instead of after the 5 to 7 s answer wait. A voice that started and then is quiet for 700 ms ends the turn. A squeeze in the window turns it into a normal held turn; stop and mute close it at once. `BrainLink::turn` gains a `TurnInfo` overload (`handsFree`, `sang`, `voiceMs`). `CoreConfig::handsFree` (default on) and `CoreStatus::handsFree`, `heard`, `handsFreeWindows`, `handsFreeSilent`.
- **Brain**: `Companion::setHandsFree` (through `IntroductionScenario::setHandsFreeSongs`) marks finish-the-line and echo gaps hands-free, with a start wait of two beats plus 0.3 s (0.8 s at 3–4, 1.5 s at 2), clamped to 1.2–4 s, and drops "squeeze my paw when you sing". `setHeardSinging` (from `TurnInfo::sang`, through `LocalBrainLink`) makes a sung turn fill the gap even when the recogniser caught no words or other words. A turn with no words inside a song no longer gets "Ой, не слышно!": the toy sings the words and goes on.
- **Where:** `toy-sim` with the PC's mic and with the round board (its mic opens the same way through the front link). `--hands-free on|off` (default on, off headless). The hosted simulator keeps the squeeze, because it gets words from the browser's recogniser, not audio.
- Not built (later steps): stems and a timing map from `Performer`, waiting for a late child at line starts, echo cancellation, duck and join.

## Outcome: step 2 built (December 22, 2026)

Andrey asked to keep working without supervision and had not said which Windows he runs, so step 2 does not depend on an operating-system echo canceller: it measures the echo at run time and uses the echo gate (option B), which works on every setup, including the board's mic with the PC's speaker. A sample-exact canceller (option C) can later plug in under it; the gate then simply measures a much smaller echo.

- **Request.** "Давай споём вместе", "спой со мной", "sing together", "sing with me" (`SongRequest::together`). With hands-free on and the last together song heard, the toy says "Давай споём вместе «…»! Я начну, а ты подпевай. Забудешь слова — я помогу." and sings the whole song with no gaps. Otherwise (no real mic, or the core could not listen last time) the same request gives finish the line, heard without a squeeze.
- **Brain.** `togetherPart` marks a sung part; `Performer` puts its voice on its own track (`Together::vocal`, the same length as the main audio) and the tune, louder than usual (0.16 instead of 0.07), on the main track with the talk; `Together::notes` lists every sung note's window (sample start and end, pitch, line start) and `beatMs`. `LocalBrainLink` sends them as `BrainReply::vocal`, `sung`, `beatMs`.
- **Core.** A reply with a vocal track opens the mic while it plays (mode stays Speaking). It mixes the voice in just before queuing, at most 60 ms ahead, with a gain ramped over 120 ms. **Echo check:** until the first sung note (or 400 ms of played sound) it compares the mic with what was played, frame by frame, taking the loudest 20 ms of the last 300 ms as the reference (the delay is unknown), and keeps the 80th percentile of the difference as the echo level. After that a mic frame counts as the child only if it is periodic, over the noise floor and louder than the predicted echo plus 8 dB. **Duck and join:** 100 ms of the child's voice turns the toy's voice down to 0.2 (about −14 dB); when the child has been quiet for a beat (at least 0.4 s) during a note, the voice comes back at 0.55, then to full after two more quiet beats; the child singing again turns it down again. **Fallbacks:** no mic samples within 0.7 s of playing (a backend that cannot hear while it plays): mic closed, full voice, the toy sings alone; `CoreConfig::together` off or muted: the voice is mixed in at once. Stop, a squeeze or mute end it at once.
- **Report.** At the end the core sends `TogetherReport` (listened, echo dB, child's singing time, times turned down and back in, finished or stopped) through `BrainLink::together`; the brain uses `listened` to choose together or turns next time, and the simulator logs it: `(sang together: listening, echo -9 dB, child 2.0 s, down 1, back in 1)`.
- **Where.** `toy-sim` (PC mic and speaker, or the board's mic); `--hands-free off` turns both steps off. The hosted simulator never asks for it (no audio from the browser).
- **Not built:** chorus and child-only line marks, a sample-exact echo canceller (Windows AEC, webrtc, ESP-SR on the board), front link v1.1 so the board ducks locally, step 3. In device mode the laptop decides, so a change is heard up to the link's lead later (about 0.3 s).

**Later:** [ADR 0011](0011-talking-over-the-toy.md) (December 23, 2026) opens the microphone without a squeeze in ordinary talk too, because Andrey asked for it, and adds a sample-exact canceller that singing together does not use yet.

## Open questions for the owner

1. **Which option to start with.** Recommended: the steps above (A now, then C with B as fallback, D later). Alternatives: go straight to C in `toy-sim` on the PC (the "joins when I stop" duet sooner, but only on the PC at first), or stop at A (no echo work at all).
2. **Listening without a squeeze during a song.** Recommended: yes, only inside a song the child started or accepted, with the eye showing it, nothing stored. Alternative: keep the squeeze (then only step 1's quicker fill-in is possible, and the child must squeeze while singing).
3. **First target for singing together:** `toy-sim` with the PC's own mic and speaker (recommended), or wait for the board's speaker. And is the PC on Windows 11 22H2 (build 22621) or later, which the Windows echo-cancellation reference API needs? If not, webrtc-audio-processing has to be built for Windows.
4. **Who leads the tempo.** Recommended: the toy leads at the song's tempo and only waits up to a beat at line starts. Alternative: follow the child's tempo (option D, later).
5. **How the toy rejoins.** Recommended: softly first (a prompt), full if the silence goes on, back to soft as soon as the child sings. Alternative: always full volume when it joins.
