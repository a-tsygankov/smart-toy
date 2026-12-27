# Wrong stress in the Russian voices

December 27, 2026. The toy said «со́жми мне лапку» instead of «сожми́».

**Cause.** The script is right and nothing changes it on the way. Supertonic 3 and macOS Milena read plain text and guess the stress; for «сожми» both guess the first syllable (all ten Supertonic styles). Piper (through eSpeak) and tiny-voca-ru look stress up in a dictionary and say it correctly.

**Fix.** `spokenText()` (`toy/brain/src/voices.cpp`) respells a few words, only in what is sent to a voice that guesses: `VoiceInfo::guessesStress` in `VoiceBox`, and always in the hosted page and `toy-sim-rs`, whose voices are of that kind. Captions, saved text and marks keep the real spelling.

## What was measured

Each line was made 5 to 12 times (Supertonic's sound is different every time) and aligned with a phoneme recognizer (wav2vec2 espeak). Three signs per word: is the first vowel a full [о] (an unstressed «о» is said as a short «а»), how long the last vowel is against the first, and how much higher. «нажми», «возьми», «скажи» (stress last) and «кожи», «лужи» (stress first) were the yardstick. The owner listened to «сожми» before and after and confirmed that it now sounds right; the other words were only measured.

| «… мне лапку, и начнём!», Supertonic F1 | full [о] | length, last/first | pitch, last − first |
|---|---|---|---|
| сожми | 0.99 | 1.18 | −1.7 st |
| сожми́ (U+0301) | 0.93 | 1.25 | −0.1 st |
| **со жми** | 0.02 | 1.71 | +2.8 st |
| зажми, for comparison | 0.01 | 1.42 | +2.5 st |

- **A stress mark is not a general fix.** Supertonic follows it in some sentences and ignores it in others, Milena ignores it, and Piper goes wrong with it: «сожми́» came out as «со́жми».
- «сажми» loses the [о] but the pitch still falls; a Latin «í» works in Supertonic and breaks tiny-voca-ru.

## Other words

377 of the toy's lines, chosen to hold every many-syllable word with an «о», were checked the same way on Supertonic F1. Wrong again and again: «спроси», «сложи», «слоны», and «сочиним» at the start of a sentence.

| Word | Sent | Full [о] before → after |
|---|---|---|
| спроси | спроси́ | 0.98 → 0.01 |
| сложи | слажи́ | 0.96 → 0.01 (Milena was wrong too) |
| сочиним | со чиним | 0.99 → 0.01 |
| слоны | слоны́ | 0.97 → 0.33: better, not always right. «сланы́» is surer in Supertonic but may spoil Milena, which says «слоны» correctly |

Not covered: words without an «о» (nothing as clear to measure), Windows and browser voices other than Milena, and names or words a language model brings in. «отомри», «полна» and «Города» look wrong too, but had too few takes to say.

## Adding a word

Listen to `toy-sim --say "…" --voice supertonic-F1` and `--voice macos-milena` several times with the new spelling. If both are right, add it to `kRespellings` with a test in `voice_tests.cpp`. The first letter must stay the same.
