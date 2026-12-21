# Singing with the child: sing-along and "guess the song"

December 17, 2026. Design and research only; nothing here is built. Facts about models and licences were checked on the linked pages on this date; anything marked *to verify* was not.

See also [ADR 0009, singing together](../adr/0009-singing-together.md) (December 21, 2026): options for listening while the toy sings and a recommended order. And [Singing games](singing-games.md) (December 20, 2026): the wider set of singing and music games by age band and a revised build order.

## Summary

- **Two modes.** *Sing with me* (the toy leads a song and the child joins in, karaoke style) and *Guess my song* (the child sings or hums a bit of a song, the toy recognises it, says its name and joins in at the right place).
- **Start with turn-taking, not singing over each other.** The toy board runs audio half-duplex today (one PDM mic, no echo reference, see the [architecture handoff](../handoffs/architecture.md) §1). A "karaoke gap" game, where the toy sings a line and leaves the last word or the next line for the child, works on that hardware as it is and is already the age-3 game in the P03 plan. Singing *together* needs the toy to listen while it plays, which needs echo cancellation and a play-position API in the HAL.
- **Songs are prepared offline as small packs**, not generated live: a melody (MIDI notes), lyrics with word timings, an instrumental backing track and the toy's sung guide vocal, plus an index for recognition. The toy only plays and follows; heavy models run once at preparation time on a PC.
- **The singing voice is the hardest model choice.** Recommended route: render the toy's vocals ahead of time with an open singing-voice-synthesis model (DiffSinger, Apache-2.0) or, cheaper, the toy's own speaking voice pitched onto the melody, and compare both by ear against a recorded human performer.
- **"Guess my song" is easy when the catalogue is ours and small.** Match the child's words (the speech recogniser already in the brain) against the lyrics, and the tune (a pitch tracker plus key- and tempo-free melody matching) against the melodies. With tens or hundreds of songs this is a lookup, not a Shazam-scale search. Shazam-style audio fingerprints do not work on a child's singing; they only recognise a recording playing in the room.
- **Privacy.** Singing audio stays on the house (or in the browser for the hosted simulator), is processed in memory and discarded. No cloud humming service by default, no recordings kept, no "you sang off-key" scores.
- **Licensing decides the catalogue.** Folk songs, old public-domain children's songs and songs written for the toy are safe. Most well-known Soviet cartoon songs (Shainsky, Krylatov, Gladkov) and modern English children's songs are still under copyright.

## 1. What the child gets, per age band

The age bands are those of [ADR 0003](../adr/0003-age-adaptation-and-feedback.md).

| Band | Sing with me | Guess my song |
|---|---|---|
| 2 | Echo and tap: the toy sings a short phrase ("ла-ла-ла", "bah-bah") and waits for any sound or a squeeze, then goes on. Animal-sound songs (Old MacDonald, "Как у бабушки козёл") and clapping songs ("Ладушки"). | Not offered; the toy plays a favourite when the child hums anything. |
| 3–4 | Karaoke gaps: the toy leaves the last word of each line ("Twinkle, twinkle, little… *star*"). Any sung or spoken attempt counts; silence for a beat gets the word sung softly. | The child sings a few words; recognition by lyrics only. |
| 5–6 | Whole lines in turn (toy line, child line), then the chorus together once full duplex exists. The toy waits if the child is slow and speeds up a little if the child is quick. | Words or tune. "Is it «Ёлочка»?" and a yes/no. |
| 7–8 | Singing together the whole song; the toy follows the child's key and tempo. Echo songs and simple rounds (Frère Jacques, "Row, row, row your boat"). | Tune only, hummed; the toy guesses and the child says if it was right. |
| 9–10+ | Make up a new verse: the child gives a subject, the toy's LLM writes a verse that fits the melody's syllable counts, and they sing it. Harmony line from the toy. | "Stump the toy": the toy admits when it doesn't know a song and offers to learn the tune (see §6). |

Rules for all bands: praise taking part, never grade accuracy; "хватит"/"stop" or a squeeze ends a song at once (the same stop reflex as speech); a song never starts without the child asking or accepting an offer; volume stays under the speech cap.

## 2. How a song plays

```
song pack (on toy or house)          child
 melody.mid  lyrics+timings            │ sings / hums / talks
 backing.opus guide-vocal.opus         ▼
        │                      mic ─► VAD ─► pitch (f0) ─► "is the child singing, where, in what key, how fast"
        ▼                                   └► speech recogniser ─► words
   song player (core, on the toy) ◄── follow decisions (house brain): wait / go on / shift key / tempo ±
        │
   speaker + face (mouth sings, eyes on the beat, ear servo bobs)
```

- **The toy leads; the house only steers.** The core plays the backing and guide vocal from a local buffer, sample-accurately, so Wi-Fi delay never makes the music stutter. The house sends decisions at phrase boundaries ("wait for the child", "skip the guide vocal for this line", "transpose +2", "tempo 0.9"). People hear an ensemble out of time beyond roughly 30 ms, but a decision that lands 100–300 ms late at a phrase boundary is fine, so the house round trip (50–150 ms on the LAN) fits.
- **Gap mode (half-duplex).** Each line has a marked gap. The toy plays up to the gap, stops playback, opens the mic for the gap length plus a grace period, and decides: child sang (voice activity with pitch) → continue; silence → sing the word softly and continue; "stop" → end. This needs nothing new in the HAL.
- **Together mode (full duplex).** The toy plays and listens at once and subtracts its own sound (acoustic echo cancellation with the played samples as the reference). Then it can follow the child continuously: where they are in the lyrics, their key and tempo.
- **Key and tempo following.** Children sing in their own key, often around D4–A4, and drift. The player transposes the backing and guide vocal by whole semitones at phrase starts (the existing WSOLA + resample code in `toy/brain/voice_effects.hpp` does pitch shifting without changing length) and adjusts tempo by ±15 % with time-stretching. Small drift is ignored; the toy never "corrects" the child mid-line.
- **The face.** The mouth already follows audio level and zero-crossings, so it sings with no extra work. Add a "singing" mood (eyes half closed on long notes, a bounce on each beat from the song's beat list) and an ear bob through `Motor` on beats.

## 3. Models and tools

| Job | When | Recommended | Alternatives | Notes |
|---|---|---|---|---|
| Toy's singing voice | Song preparation, on a PC | [DiffSinger](https://github.com/openvpi/DiffSinger) (Apache-2.0 code) driven from [OpenUtau](https://github.com/stakira/OpenUtau) (MIT), with a voicebank whose terms allow our use | (a) the toy's own TTS voice (Piper/Supertonic, already in the sim) with each syllable pitched onto the melody notes: cheap, robotic but "toy-like"; (b) a hired performer recording every song in the toy's character, the [software research](software.md) already lists this | Voicebanks are separate works with their own terms, many forbid commercial use; a custom voicebank needs about an hour of a singer's recordings. Russian is in OpenUtau's phonemizer scope; quality must be judged by ear. Rendered once per song, so speed does not matter. |
| Backing track | Preparation | MIDI rendered with FluidSynth and a free soundfont (e.g. GeneralUser GS, *to verify licence*) | Hand-made arrangements; for a recording we own, a stem splitter (HT-Demucs, MIT; BS-RoFormer models) to remove vocals | Never split commercial recordings for the catalogue; that is still the recording's copyright. |
| Pitch of the child | Live | [SwiftF0](https://arxiv.org/abs/2508.18440) (MIT, about 96 k parameters, about 42× faster than CREPE on CPU and more robust in noise) | YIN or pYIN (no model, tiny, works on the ESP32 itself), CREPE tiny, RMVPE/FCPE (bigger, built for singing conversion) | Children's voices are high (200–1000 Hz) and breathy; tune the voicing threshold on real recordings. |
| Is the child singing (vs talking, silence) | Live | VAD already in the pipeline + "voiced frames with stable pitch for ≥ 200 ms" | A small classifier trained later | Enough for gap mode. |
| Where the child is in the lyrics | Live | The brain's existing recogniser (sherpa-onnx with Parakeet; browser speech recognition in the hosted sim) over short windows, fuzzy-matched to the next few lines | Online lyrics-to-audio alignment ([reference-performance alignment](https://arxiv.org/abs/2107.14496)) | Sung words are recognised much worse than speech; matching only against the next expected lines keeps it robust. |
| Word timings in the pack | Preparation | Taken from the synthesis input (we know where each syllable was placed); for human recordings, [ctc-forced-aligner](https://github.com/MahmoudAshraf97/ctc-forced-aligner) (BSD-2, Russian and English) | Manual tapping in a small tool | The aligner's code is BSD, but MMS alignment weights are CC-BY-NC (*to verify* for the model we pick); fine for preparing our own packs offline, check before shipping it. |
| Beats and tempo | Preparation | Known from the MIDI; for audio we only have as a recording, [Beat This!](https://pypi.org/project/beat-this/) (MIT code and weights, small model about 8 MB) | madmom | Beat This works on whole files, not live; live tempo comes from the child's note onsets. |
| Song from the child's words | Live | Recogniser text → fuzzy n-gram search over the catalogue's lyrics (both languages, diminutives and common mishearings) | LLM re-ranking of the top 3 when unsure | Strongest signal from age 3 up. |
| Song from the child's tune | Live | Pitch track → notes → interval contour (key-free) → DTW against each song's melody, tempo-free | [hum2song](https://huggingface.co/luigir5/hum2song) melody-contour encoder (CC BY 4.0 weights, 5.2 M parameters, 256-d embeddings); commercial humming APIs such as [ACRCloud](https://acrcloud.com/humming-recognition/) | DTW is enough for a catalogue of hundreds and runs anywhere. hum2song reports 63–67 % top-1 on whistles over just 8 songs, so treat it as a candidate to test, not a given. A cloud API covers its own million-song catalogue, not ours, and means sending a child's voice out. |
| A song playing in the room | Live, optional | [Chromaprint](https://github.com/acoustid/chromaprint) (MIT core) or [audfprint](https://github.com/dpwe/audfprint) (MIT) against our own backing tracks | [Panako](https://github.com/JorenSix/Panako) (AGPL-3.0, Java, robust to speed and pitch change) | Only for "the TV is playing the song, sing along": fingerprints match recordings, not a child's voice. Low priority. |
| New verse for 9–10+ | Live | The existing LLM chain, asked for lines with fixed syllable counts and stresses, then checked by a syllable counter | — | The same safety and age-band filters as any reply. |

Generative music services (text-to-song models) are left out on purpose: their output licensing is unsettled and they would need the child's requests sent to a third party.

## 4. Where each part runs

| Part | ESP32 toy (XIAO) | Linux board in the toy (Pi class) | House | Browser (hosted sim) |
|---|---|---|---|---|
| Song player, gap timing, stop | Yes (core) | Yes (core) | — | Yes (core in WASM) |
| Backing/vocal decode (Opus) | Yes, *to measure* CPU | Yes | — | Yes |
| Transpose / tempo stretch | Probably not live; pre-render ±3 semitones or stream from house | Yes | Yes | Yes |
| VAD, YIN pitch | Yes | Yes | Yes | Yes (Web Audio) |
| SwiftF0, recogniser, lyric/melody matching | No | Yes | Yes | Pitch yes (ONNX Runtime Web, *to try*); words through the browser's recogniser as today |
| Echo cancellation | ESP-SR AFE has AEC with a playback reference, *to measure* on one mic | WebRTC AEC3 / speexdsp | — | The browser's own `echoCancellation` constraint |
| Song preparation | — | — | A script on a PC or the house | — |

This keeps ADR 0001's split: the core plays and reacts (reflexes, offline songs, which the architecture handoff already lists as a core duty), and understanding (where the child is, which song) sits behind P01 on the brain side.

**Latency targets.** Gap mode: decide within 300 ms after the gap ends. Together mode: follow decisions at the next phrase, at most one line late. Guess my song: an answer 1–3 s after the child stops, while the face shows "thinking"; if the child keeps singing, keep listening and answer on the first confident match. Joining in: start at the next line boundary after the matched position, in the child's key.

## 5. Song packs and how to prepare them

**Pack contents** (one folder or one zip per song, versioned like the behaviour packs in [ADR 0004](../adr/0004-hosted-simulator.md)):

```jsonc
// song.json
{
  "id": "twinkle-en", "version": 3, "lang": "en",
  "title": "Twinkle, Twinkle, Little Star",
  "bands": ["2", "3-4", "5-6"],
  "licence": { "melody": "public domain", "words": "public domain (Jane Taylor, 1806)",
               "arrangement": "project-made, CC BY 4.0", "voice": "toy voice v1" },
  "key": "C4", "range": ["C4", "A4"], "bpm": 90,
  "lines": [
    { "t": 0.00, "words": [["Twin", 0.00], ["kle", 0.33], ["twin", 0.67], ["kle", 1.00],
                           ["lit", 1.33], ["tle", 1.67], ["star", 2.00]], "gap": [6] }
  ],
  "beats": "beats.txt",
  "files": { "melody": "melody.mid", "backing": "backing.opus",
             "vocal": "vocal.opus", "vocal_gapped": "vocal-gaps.opus" },
  "index": { "intervals": "contour.bin", "ngrams": ["twinkle twinkle", "little star", "how i wonder"] },
  "sha256": "…"
}
```

Sizes: Opus at 24 kb/s is about 180 KB per minute per track, so a 1.5-minute song with backing and vocal is about 0.5 MB. Ten songs fit next to the models in the XIAO's 8 MB flash only if speech models move off it; an SD card or streaming from the house is the realistic store for more.

**Preparation pipeline** (a `tools/songs` script, Python or TypeScript, run by a grown-up):

1. Pick the song and record its licence status in `song.json` (see below). No pack without that field.
2. Write the melody and lyrics as MIDI with syllables attached (MuseScore or OpenUtau, or import MusicXML/LilyPond from [Mutopia](https://www.mutopiaproject.org/) where available).
3. Render the toy's vocal (DiffSinger in OpenUtau, or the TTS-plus-pitch route), once full and once with gaps.
4. Render the backing from MIDI with FluidSynth; mix levels so the guide vocal sits under where the child is expected to sing.
5. Derive word timings and beats from the MIDI; for human recordings run the forced aligner and correct by hand.
6. Build the recognition index: the melody's interval sequence and the lyric n-grams, both normalised (ё → е, case, punctuation).
7. Pre-render transposed copies (±1…3 semitones) for the ESP32 if live shifting is too slow there.
8. Check: a grown-up listens through the toy speaker and approves; the pack is hashed and versioned. Reviewers on the hosted sim can mark a song like any toy line ("too hard", "scary"), using ADR 0003's scopes.

**What songs we may use.**

- *United States:* works published before 1931 are in the public domain as of 2026 (95-year term). Nursery rhymes such as Twinkle Twinkle, Old MacDonald, Row Row Row Your Boat, Frère Jacques, The Wheels on the Bus (*to verify* its date), Happy Birthday (words and tune ruled public domain in the US in 2016). A modern recording or arrangement of them is still protected; make our own.
- *Russia:* life of the author plus 70 years (Civil Code art. 1281; plus 4 years for authors who fought or worked in the Second World War). Folk songs ("Во поле берёза стояла", "Ладушки", "Каравай", "Андрей-воробей", "Как у бабушки козёл", lullabies) are safe. Traps: "В лесу родилась ёлочка" has music by Leonid Bekman (died 1932, free) but words by Raisa Kudasheva (died 1964), protected until the end of 2034 by that rule, *to verify*; the much-loved cartoon songs ("Улыбка", "Пусть бегут неуклюже", "Голубой вагон", "Песенка мамонтёнка", Bremen musicians) are protected and need a licence from the rights holders or RAO.
- *Safe for any market:* songs written for the toy (the LLM can draft words, a grown-up finishes them, the melody is ours), and family songs a parent records for their own child, which stay on that family's house and are never shared (§6).
- *The hosted simulator* is distribution to reviewers, so it only gets packs that are public domain or ours.

## 6. "Guess my song" in detail

1. **Trigger.** The child says "угадай песню" / "guess my song", or the toy hears sustained sung pitch while idle (only when the parent allows passive listening; otherwise squeeze first, as today).
2. **Listen** for up to 10 s or until a 1 s pause. Run in parallel: VAD → pitch track → note segmentation, and the recogniser → words.
3. **Candidates.**
   - *Words:* fuzzy n-gram match of the recognised words against every song's lyrics in both languages, giving song + line position.
   - *Tune:* the child's interval sequence (semitone steps between notes, so the key does not matter) aligned with subsequence DTW against each melody (tempo does not matter), giving song + note position + the child's key and tempo.
4. **Fuse.** Agreeing song and position from both → confident. One strong signal → confident if the margin over the second song is big. Otherwise ask: "Это «Каравай»?" and use the yes/no (the existing understanding handles it). Two wrong guesses → "Я эту песню не знаю. Споёшь ещё раз?" and give up gracefully.
5. **Join in.** Start the pack at the next line after the matched position, transposed to the child's key and at their tempo, guide vocal at low level so the child stays the lead. Then continue as *Sing with me*.
6. **Unknown songs.** For 9–10+, "teach me": the toy keeps only the *notes* it heard (pitches and durations, no audio) and the words as text, under the family's songbook, and can sing them back with its voice. It is stored like a memory: visible and deletable in the parent view, never sent to a model, never shared. Off unless the parent enables it.

Expected accuracy is unknown until we test with real children; the evaluation set should be 20–30 hummed and sung fragments per song from adult volunteers first (no child recordings collected, as the journal requires), then on-device tests with families who agree.

## 7. Children's audio and privacy

- Singing is processed like speech turns: on the house or in the browser, in memory, then dropped. Store only derived results: song id, position, "child sang along" (for favourites), never the audio and never per-note accuracy.
- No third-party humming or fingerprint service by default. Under the amended COPPA Rule (in force June 2025, compliance by April 22, 2026, [Federal Register](https://www.federalregister.gov/documents/2025/04/22/2025-05904/childrens-online-privacy-protection-rule)) a child's voice is personal information; the audio-file exception only covers audio used to answer a request and then deleted, and sending it to an outside processor needs that processor covered by parental consent. If a cloud service is ever added, it is a parent setting, off by default, listed by name, as the parent-app plan already requires for every provider.
- The hosted simulator does pitch tracking in the browser and keeps recognition where it is today (the browser's own); reviewer comments continue to store no audio.
- No scoring or ranking of the child's voice, and no "you were off-key". Voluntary replays and favourites are the signal of enjoyment, as the software research notes.

## 8. What it needs from the HAL, the protocol and the hardware

- **`Speaker`: play position.** `pending()` gives queued samples, which is enough for gap mode. Together mode needs the position of the sample being heard against the `Clock` (frames played plus a fixed output latency per backend), so lyrics, mouth and listening line up.
- **`Mic`: capture timestamps and full duplex.** A capture timestamp on the same clock, and a capability flag for "can capture while playing". Backends without it (the current half-duplex XIAO setup) only offer gap mode; the core chooses the mode from the flag.
- **Echo reference.** An `EchoCanceller` interface in the core, fed with the exact samples given to `Speaker`; backends can supply a hardware one (ESP-SR AFE) or use a software one (speexdsp/WebRTC AEC3 on Linux, the browser's built-in AEC). One mic and a small speaker in the same plush is the hardest case for AEC; measure before promising together mode on the XIAO.
- **Storage.** Song packs as blobs, read-streamed (not loaded whole) from flash, SD or the house.
- **Audio decode.** Opus decode in the core (libopus is BSD) or the backend; *to measure* on the ESP32-S3 alongside Wi-Fi and the display.
- **`Motor` and `Eyes`:** nothing new; beat times drive them.
- **P01 messages to add:** `songs.list` (packs on the toy and the house, with licence and bands), `song.start` / `song.stop`, `song.cue` (position, key, tempo, gap on/off, from the brain at phrase boundaries), `song.progress` (from the toy: line reached, gap result, child singing yes/no), and `song.match` (the brain's guess with confidence). Pack download goes through the same content path as behaviour packs.
- **Hardware notes for the next board.** A second microphone (or a mic away from the speaker) and an amplifier with a loopback or an I²S reference make AEC much easier; worth weighing in the Pi/Arm board choice. A Pi-class board runs every live part of this design; the XIAO runs gap mode and pitch with YIN.

## 9. Phased plan

| Phase | What | Runs on | Done when |
|---|---|---|---|
| 0 · Song packs and gap mode | Pack format and loader; a song player in the core with gaps and the stop reflex; 3 public-domain songs per language prepared by hand (TTS-plus-pitch voice to start); "давай споём" / "let's sing" in the companion; singing mood. Ages 2–6. | Desktop sim, hosted sim, later the toy as is | A child (or a tester) can play a gap song in both languages end to end in the sim, offline; stop is instant; reviewers can mark a song. |
| 1 · Listening while it sings, in turns | VAD + YIN/SwiftF0 in the brain; gap results ("sang", "spoke", "silent"); waiting for a slow child; tempo from onsets; ear on the beat. | Sim, house | Gap decisions agree with a human listener on ≥ 90 % of 100 test gaps from adult volunteers. |
| 2 · Song preparation tooling and voice choice | `tools/songs` pipeline; render the same 3 songs with DiffSinger, TTS-plus-pitch and (if wanted) a performer; blind listening test as for the speaking voices. | PC | Owner picks the singing voice; 10+ packs per language. |
| 3 · Guess my song | Lyric matching (existing recogniser), then melody matching (contour DTW), fusion and the yes/no confirm; join in at the next line in the child's key. | House, desktop sim; hosted sim with the browser's recogniser | ≥ 80 % top-1 on the volunteer evaluation set over the full catalogue, answer within 3 s. |
| 4 · Singing together | HAL play position, capture timestamps, full-duplex flag, `EchoCanceller`; continuous following of position, key and tempo. | Sim (with the PC's AEC), then a Linux board; XIAO only if AEC measures well | The toy stays with a volunteer who speeds up, slows down and changes key, without stopping. |
| 5 · Extras | New verses for 9–10+, family songbook ("teach me"), rounds and harmony, optional "song on the TV" fingerprinting. | House | Owner asks for each. |

Phases 0 and 1 need no new hardware and no new external models beyond a pitch tracker, so they can be tried by reviewers on the hosted simulator soon after they are built.

## 10. Decisions for the owner

1. **Singing voice route:** TTS-plus-pitch first and DiffSinger later (recommended), or a recorded performer from the start.
2. **Catalogue policy:** public domain and our own songs only (recommended), or license some well-known cartoon songs for family use.
3. **Together mode hardware:** accept gap mode only on the XIAO and do together mode on a Linux board, or spend effort on AEC on the XIAO first.
4. **Family songbook and passive "guess my song" listening:** off by default with a parent switch (recommended), or not at all.

## Sources

- DiffSinger: [openvpi/DiffSinger](https://github.com/openvpi/DiffSinger) (Apache-2.0 licence file checked); OpenUtau: [stakira/OpenUtau](https://github.com/stakira/OpenUtau) (MIT), [DiffSinger renderer fork](https://github.com/fishaudio/OpenUtau), [phonemizer guide](https://github.com/stakira/OpenUtau/wiki/Developing-new-phonemizers).
- Pitch: [SwiftF0 paper](https://arxiv.org/abs/2508.18440) and [code](https://github.com/lars76/swift-f0) (MIT); [CREPE](https://arxiv.org/pdf/1802.06182); [FCPE](https://arxiv.org/html/2509.15140v1).
- Recognition by humming: [hum2song](https://huggingface.co/luigir5/hum2song); [ACRCloud humming recognition](https://acrcloud.com/humming-recognition/).
- Fingerprints: [Chromaprint](https://github.com/acoustid/chromaprint), [audfprint](https://github.com/dpwe/audfprint), [Panako](https://github.com/JorenSix/Panako).
- Alignment and beats: [ctc-forced-aligner](https://github.com/MahmoudAshraf97/ctc-forced-aligner) (BSD-2), [online lyrics alignment](https://arxiv.org/abs/2107.14496), [Beat This!](https://pypi.org/project/beat-this/) (MIT).
- Separation: [Music source separation toolkit 2026](https://huggingface.co/collections/StemSplitio/music-source-separation-toolkit-2026).
- Sheet music: [Mutopia Project licences](https://ibiblio.org/mutopia/legal.html).
- Law: [amended COPPA Rule](https://www.federalregister.gov/documents/2025/04/22/2025-05904/childrens-online-privacy-protection-rule); [Russian Civil Code ch. 70](https://ru.wikisource.org/wiki/%D0%93%D1%80%D0%B0%D0%B6%D0%B4%D0%B0%D0%BD%D1%81%D0%BA%D0%B8%D0%B9_%D0%BA%D0%BE%D0%B4%D0%B5%D0%BA%D1%81_%D0%A0%D0%A4/%D0%93%D0%BB%D0%B0%D0%B2%D0%B0_70); [Kudasheva and «Ёлочка»](https://mel.fm/zhizn/istorii/9083641-r_kudasheva).
