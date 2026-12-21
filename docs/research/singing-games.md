# Singing games: what the toy can play with a child, by age

December 20, 2026. Research and design only; nothing here is built. This document widens [Singing with the child](sing-along.md) (PR 24), which designed two modes in depth (*Sing with me* and *Guess my song*), the song pack format, the models, privacy and the HAL changes. Here: the full set of singing and music games worth offering, which age band each suits, what each needs that the toy does not have yet, and a revised build order. Facts were checked on the linked pages on this date; anything marked *to verify* was not.

## Summary

- **Fifteen game formats, in three tiers by what they need.** Tier A runs on today's half-duplex toy with only song packs and two small new core parts (a note synth and a clap detector). Tier B adds listening to the child's pitch. Tier C needs the toy to listen while it sings (echo cancellation), so it waits for a Linux board or a proven AEC on the ESP32.
- **Most of the value is in tier A.** Lullabies, finish-the-line, echo songs, songs with the child's name, "sing it like a mouse", freeze-the-music and "guess the toy's tune" need no pitch tracking at all. Early-childhood guidance names the same activities for ages 1 to 4: lullabies in routines, call-and-response songs for turn-taking, fill-in-the-missing-word for older toddlers, movement and counting songs ([Zero to Three](https://www.zerotothree.org/resource/how-music-supports-early-childhood-development/)).
- **New building block: sung slots.** A song with a gap for a word chosen at play time ("Happy birthday, dear *Маша*", "Old MacDonald had a *dragon*") is rendered on the house from the toy's own TTS voice, pitched and stretched onto the slot's notes. The pitch shifter in `toy/brain/voice_effects.hpp` already does half of it.
- **"Guess the toy's tune" before "guess my song".** The toy hums a melody ("ла-ла-ла" or a plain tone) and the child names the song. It needs only the existing recogniser matched against song titles, so it ships years before recognising a child's singing.
- **Recommended first build (phase 0 of the sing-along plan, widened):** lullaby, finish-the-line, echo song, birthday/name song and guess the toy's tune, in both languages, 3 to 5 songs each, offline-capable in the core. That covers bands 2 to 8.
- **Singing voice: one new candidate, nothing changes the recommendation.** SoulX-Singer (Apache-2.0, released February 2026) is a zero-shot singing synthesiser with MIDI or reference-pitch control, but it is trained on Mandarin, English and Cantonese only, so it is an option for English packs, not Russian ([paper](https://arxiv.org/html/2602.07803), [code](https://github.com/Soul-AILab/SoulX-Singer)). DiffSinger stays the route for Russian; the TTS-plus-pitch voice remains the starting point.

## 1. The games

Tier A works on the current half-duplex hardware (the toy plays, stops, then listens). Tier B listens to the child's pitch, still in turns. Tier C needs the toy to hear the child while it sings.

| # | Game | How it goes | Bands | Tier | Needs beyond song packs |
|---|---|---|---|---|---|
| 1 | **Lullaby** ("Колыбельная" / "Sleepy song") | The toy offers or is asked for a sleepy song; sings softly, dims the eye, closes the lids slowly, and "falls asleep" at the end. A squeeze wakes it. Same song at the same time builds a ritual. | 2 to 6 | A | Sleepy mood with slow blinks (face has `sleepy` already); volume ramp down |
| 2 | **Finish the line** (karaoke gaps) | The toy sings and leaves the last word of a line; any sound counts; after a pause it sings the word softly itself. | 3 to 6 | A | Gap pack (sing-along §2) |
| 3 | **Echo song** (call and response) | The toy sings a short phrase, the child sings it back; "Boom chicka boom", "Эхо" games, "Где ты, зайка?". The toy cheers any answer. | 2 to 6 | A | Echo pack: phrases with a listening window after each |
| 4 | **Name song and birthday song** | The child's name, a pet's or a sibling's, sung in a song: a greeting song, a birthday song on the child's birthday (profile has the age; a birthday date would be new), "Каравай" for a Russian birthday. | 2 to 8 | A | Sung slots (§3) |
| 5 | **Silly swap** | The child picks the word that changes each verse: "Old MacDonald had a… *dinosaur*", "Жил-был у бабушки… *крокодил*", and the toy sings it with that animal's sound. | 3 to 8 | A | Sung slots; a list of allowed words per slot (or the LLM picks, filtered) |
| 6 | **Sing it like a…** | The toy sings a line as a mouse (high, fast), a bear (low, slow), a robot (flat pitch) or a ghost (whisper); the child picks the next voice, or sings like one. | 3 to 8 | A | Voice effects on the guide vocal (pitch shift exists; tempo and flat pitch new) |
| 7 | **Freeze the music** | The toy plays a dance tune and stops at random; the child freezes and squeezes (or shouts "стоп!") in the silence. Fast squeeze, toy laughs; the toy never catches anyone out. | 3 to 8 | A | Backing only; squeeze timing |
| 8 | **Clap back** (rhythm echo) | The toy taps a rhythm (a drum sound plus an ear wiggle); the child claps or squeezes it back. Two beats at 3 to 4, up to six with rests at 7 to 8. | 3 to 8 | A | Note/drum synth and a clap detector in the core (§3) |
| 9 | **Guess the toy's tune** | The toy hums a known melody with no words; the child names it ("это «Ёлочка»!"). Wrong guesses get a hint (the first word sung). | 4 to 10+ | A | Melody from the pack played with the note synth; title matching with the recogniser |
| 10 | **Action song** | A song with moves: "Head, shoulders, knees and toes", "Ладушки", "Мы ногами топ-топ-топ" (folk *to verify*); the toy slows down or speeds up each round; a squeeze or clap at marked beats. | 2 to 6 | A | Pack with action cues; clap detector optional |
| 11 | **Guess my song** | The child sings or hums; the toy names it and joins in. Fully designed in sing-along §6. | 3 to 10+ | B | Pitch tracker, lyric and melody matching |
| 12 | **Copy my tune** (melody memory) | The toy plays 2 to 5 notes, the child hums them back; the toy only checks the up/down shape and accepts anything close. The toy also "forgets" and asks the child to teach it. | 6 to 10+ | B | Pitch tracker, contour match |
| 13 | **Make up a song** | The child gives a subject; the LLM writes a verse with the melody's syllable counts; the toy sings it with sung slots for the whole line. | 7 to 10+ | A for words, B for a sung result of good quality | LLM verse writer (sing-along §3), sung slots for full lines |
| 14 | **Sing together** | Whole song at once, the toy following the child's key and tempo. Sing-along §2 "together mode". | 5 to 10+ | C | AEC, play position, full-duplex `Mic` |
| 15 | **Rounds and harmony** | "Frère Jacques" as a round, the toy entering a bar later; a second voice for 9 to 10+. | 7 to 10+ | C | As 14 |

Left out on purpose: scored karaoke ("you got 80 %"), singing contests between siblings, and any game that records the child for playback later. They clash with the rule in sing-along §1 and §7 that the toy praises taking part, never grades the voice, and keeps no audio. Copy my tune (12) is the one game with a right answer; it accepts the shape of the tune only, and the toy fails as often as it needs to keep it fun.

## 2. What each age band gets

The bands are those of [ADR 0003](../adr/0003-age-adaptation-and-feedback.md). Session length is how long the toy keeps a music game going before it offers a break or something else.

| Band | Games offered (first ones first) | Length | Rules |
|---|---|---|---|
| 2 | Lullaby, echo song with "ла-ла" and animal sounds, name song, action song (clapping) | 1 to 2 min, one song | Every sound, squeeze or silence counts as taking part. Songs under 1 minute, range about a sixth. No choosing from lists: the toy offers one song and a yes/no. |
| 3–4 | Finish the line, echo song, silly swap (animals), freeze the music, clap back (2 to 3 beats), lullaby, sing it like a mouse/bear | 3 to 5 min | Choose between two songs. The gap is the last word of a line, the word everyone knows. The toy fills in after 2 s of silence. |
| 5–6 | Finish the line (whole lines), guess the toy's tune, silly swap with the child's own words, freeze, clap back (4 beats), sing it like a…, guess my song by words | 5 to 8 min | The child picks from three. Wrong title guesses get the first word as a hint. The child can request a song by name. |
| 7–8 | Guess the toy's tune (harder songs, fewer hints), copy my tune, clap back (up to 6 with rests), guess my song by humming, make up a verse together, rounds once tier C exists | 8 to 10 min | The toy keeps a friendly tally ("you guessed three!") of guesses, never of singing. |
| 9–10+ | Make up a song, guess the toy's tune as a quiz with song facts, copy my tune (longer), stump the toy with guess my song, harmony once tier C exists | up to 15 min | The LLM may write verses and quiz facts, under the same band filter. The child can teach the toy a tune (family songbook, off by default). |

Bands also change the songs themselves: shorter and slower for younger children (the pack's `bands` field already lists who a song suits), and a key in the child's comfortable range (children's song ranges sit around C4 to A4; sing-along §2).

## 3. New building blocks

These are the pieces the games need beyond what [sing-along](sing-along.md) §8 already lists.

1. **Note synth in the core.** A few hundred lines of C++ that play a melody from the pack's note list with a soft tone (sine plus a few harmonics, with an attack/decay envelope) and a drum click. It makes "guess the toy's tune", "clap back" and "copy my tune" work with no rendered audio at all, offline and on the ESP32. Licence-free and tiny. Humming with the toy's voice ("ммм" or "ла" on every note) can come from the sung slot renderer below instead.
2. **Clap and squeeze timing.** A clap is a sharp onset: energy jumps more than about 15 dB within 10 ms. A simple onset detector on the mic frames, running in the core between the toy's own notes (half-duplex, so the toy's sound is not in the mic), gives clap times; the squeeze already gives times through `Inputs`. Rhythm matching compares the intervals with a wide tolerance (±30 % for 3 to 6, ±20 % from 7). *To measure:* claps through the plush and from a child's distance.
3. **Sung slots.** On the house (or in the browser), text for a slot (a name, an animal, a whole LLM line) becomes singing: split into syllables (Russian: one vowel per syllable; English: a dictionary or the CMU-style rules the TTS already uses), have the toy's TTS voice say them, find each vowel's span, then stretch each syllable to its note length and shift it to the note's pitch. `shiftPitch` (WSOLA plus resample) does the pitch; a WSOLA stretch alone does the length. Shifting moves formants, which sounds cartoonish, and that suits the toy. A cleaner route is the WORLD vocoder (modified BSD, *to verify*), which changes pitch and length without moving formants, used offline in a prep script or on the house. The slot is rendered once per word and cached (the child's name once per profile), then spliced into the guide vocal at the slot's time. Slots are text, so they go through the same safety filter as any reply.
4. **Voice character effects.** "Sing it like a…" needs tempo change (WSOLA stretch), pitch shift (exists), a flat-pitch robot (replace the pitch contour with one note: needs WORLD, or a vocoder-style effect on the house) and a whisper (noise-excited: also WORLD, or a filtered-noise mix). Mouse and bear can ship with what exists; robot and whisper later.
5. **Title and request matching.** "Спой «Каравай»", "the twinkle one", "песенку про ёлочку": fuzzy match of the recognised words against each pack's title, aliases and first line, in both languages, including diminutives. The same index answers "guess the toy's tune". The LLM, when online, can resolve vague requests ("the sleepy one about a bunny") to a pack id from the list; it never sings lyrics from memory.
6. **Companion integration.** Add `Activity::Sing` (and the words: "давай споём", "спой", "песенка", "let's sing", "sing me"), the game kinds `song`, `echo`, `rhythm`, `tune` and `freeze` to `GameState`, the song offer to the greeting invitation, and `song.<lang>.<n>` source ids so grown-ups can mark a song as they mark jokes (ADR 0003 scopes). Band rules gain `songMaxSeconds`, `gapKind` (word or line), `fillAfterMs` and `rhythmBeats`. "хватит" / "stop" and a squeeze stop any song at once, as today.

## 4. Where each game runs

| Game | ESP32 toy alone (house down) | With the house or a Linux board | Hosted simulator (browser) |
|---|---|---|---|
| Lullaby, echo, finish the line, action song, freeze | Yes, from packs in flash or SD | Yes | Yes |
| Clap back, guess the toy's tune (playing the tune) | Yes (note synth, onset detector) | Yes | Yes (onset detection in Web Audio *to try*) |
| Guess the toy's tune (understanding the answer) | Only by squeeze for yes/no; Russian speech recognition does not fit the ESP32-S3 | Yes | Yes, the browser's recogniser |
| Name song, silly swap, make up a song | Cached slots only (the child's name rendered earlier) | Yes, rendered live | Yes, TTS in the brain |
| Sing it like a mouse or bear | Yes if the pack carries pre-rendered variants; live shift *to measure* | Yes | Yes |
| Guess my song, copy my tune | Pitch with YIN possible; matching better on the house | Yes | Pitch in the browser *to try* |
| Sing together, rounds | Only if AEC on one mic measures well | Yes with software AEC | The browser's `echoCancellation` |

This keeps the split of [ADR 0001](../adr/0001-hardware-abstraction-layer.md): playing, timing and stopping in the core; understanding, rendering slots and matching in the brain.

## 5. Revised build order

The phases of sing-along §9 stay; phase 0 is widened and the new games slot in.

| Phase | Games | New parts | Done when |
|---|---|---|---|
| 0 · Songs in turns | Lullaby, finish the line, echo song, action song, freeze the music; 3 to 5 public-domain or own songs per language; `Activity::Sing` and song requests by title | Pack loader, song player with gaps and listening windows, sleepy ending, band rules for songs, song marks | A tester plays each game in both languages in the desktop and hosted simulators, offline; stop is instant. |
| 0.5 · Toy-made music | Clap back, guess the toy's tune, sing it like a mouse/bear | Note synth, onset detector, tempo stretch | Claps through the toy body are counted right on 9 of 10 simple rhythms by an adult tester. |
| 1 · Words in songs | Name and birthday song, silly swap | Sung slot renderer on the house and in the browser, slot cache, birthday date in the profile (parent sets it) | Five names in each language sound acceptable to the owner in a blind listen. |
| 2 · Voice choice and tooling | Better guide vocals for every game | Song preparation pipeline (sing-along §5), DiffSinger for Russian; for English, compare DiffSinger, SoulX-Singer and TTS-plus-pitch by ear | Owner picks the singing voice; 10+ packs per language. |
| 3 · Listening to the child's tune | Guess my song, copy my tune, make up a song (sung) | Pitch tracker, contour DTW, fusion (sing-along §6) | As sing-along phase 3. |
| 4 · Together | Sing together, rounds, harmony | AEC, play position, full-duplex `Mic` | As sing-along phase 4. |

Phases 0 and 0.5 need no new external model. All of phases 0 to 1 can be tried by reviewers on the hosted simulator, who mark songs like any line.

## 6. What to watch once children play

Signals of enjoyment the brain may keep as counts, never as audio: songs asked for again, songs stopped early, which game the child picks when offered a choice, and how often a song is marked by a grown-up. The daily feedback analysis ([feedback analysis](../feedback-reports/)) can report these per band. No per-note accuracy, no recordings, no ranking between children.

## 6a. What is built (December 20, 2026)

Andrey asked to go ahead without supervision, so the recommended defaults below were taken. Built: lullaby, finish the line, echo song, birthday and name songs, and guess the toy's tune, in Russian and English, with sung slots (the child's name, or "маме", "Dad"). Two changes from the plan in §3: the note synth (`toneMelody`) is in the brain, not the core, because the brain already renders every reply (it is plain C++ and can move to the core when the ESP32 plays songs alone); and the toy's voice is cut into syllables from whole spoken lines rather than asked for syllable by syllable, which is about four times quicker with a neural voice. Not built yet: clap detection, freeze the music, silly swap, sing it like a mouse, copy my tune, and a birthday date. How it works is in the [architecture handoff](../handoffs/architecture.md), revision 35.

**Defaults taken:** (1) the recommended first set; (2) clapping: yes in the plan, not built in this step, so squeezes and speech only for now; (3) copy my tune: kept for 6 and up in the plan, not built yet; (4) birthday date: none stored; the birthday song plays when asked.

**Singing voice, December 21, 2026.** Andrey asked to move to DiffSinger or another real singing voice. The songs are now sung by the CHiAKi DiffSinger voicebank in `toy-sim` (Russian and English, offline), with the old singing as the fallback; see [singing voice](singing-voice.md).

## 7. Decisions for the owner

The four open decisions of [sing-along §10](sing-along.md#10-decisions-for-the-owner) still stand (singing voice route, catalogue policy, together mode hardware, family songbook). New ones:

1. **First set of games.** Recommended: lullaby, finish the line, echo song, birthday/name song and guess the toy's tune (phases 0 to 1 above). Alternative: start with "guess my song" because it is the most impressive, at the cost of a pitch tracker and matching first.
2. **Clapping as input.** Recommended: yes, with the onset detector, because squeezing to a rhythm is hard for a 3-year-old holding a plush. Alternative: squeeze only, which needs no mic work.
3. **Copy my tune.** It is the one game with a right answer. Recommended: keep it for 6 and up with shape-only matching and the toy failing on purpose. Alternative: drop it to keep the "never judge the singing" rule absolute.
4. **Birthday date in the profile.** Needed for the birthday song on the day. Recommended: the parent sets it in the parent app; the toy never asks the child for a date.

## Sources

- Early-childhood music guidance: [Zero to Three, How music supports early childhood development](https://www.zerotothree.org/resource/how-music-supports-early-childhood-development/); [Music and the Child, chapter 8](https://milnepublishing.geneseo.edu/music-and-the-child/chapter/chapter-8/); [Head Start, Magic music for infants and toddlers](https://headstart.gov/publication/magic-music-infants-toddlers).
- SoulX-Singer: [paper (arXiv 2602.07803)](https://arxiv.org/html/2602.07803), [code, Apache-2.0](https://github.com/Soul-AILab/SoulX-Singer).
- WORLD vocoder: [Python-WORLD](https://github.com/tuanad121/Python-WORLD) (port; licence of the original C++ WORLD *to verify*).
- DiffSinger and OpenUtau, pitch trackers, alignment, licensing of songs and children's privacy: see the sources of [sing-along](sing-along.md#sources).
