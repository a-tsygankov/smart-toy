# Singing voice: DiffSinger (CHiAKi) for the singing games

December 21, 2026. Andrey listened to the first singing games (PR 56), which sing by re-pitching the speaking voice syllable by syllable (TD-PSOLA), and asked to "move to DiffSinger or other alternatives". This note compares the options, says what was built and what it costs.

## Summary

- **Chosen: the CHiAKi DiffSinger voicebank v1.8.1**, run offline in `toy-sim` through ONNX Runtime. It is the only free, offline singing voice found that is trained on both Russian and English, and its models are plain ONNX, so the pipeline that OpenUtau runs can be done in C++ without Python.
- **The toy keeps its old singing as the fallback.** When the voicebank is not downloaded, a line can't be rendered, or the line is in a language the voicebank doesn't sing, the speaking voice sings it as before (PSOLA). The web build and the ESP32 keep PSOLA only.
- **Speed.** On the 4-core cloud build machine a 29 s song takes about 16 s the first time (models load and every phrase renders), and 0.5 s from the disk cache. `toy-sim` renders every song phrase in the background after start, so the child normally hears a cached line.
- **Licence.** Free to use and embed with the credit "Vocal: CHiAKi (DiffSinger)". The voicebank may not be redistributed on its own (we download it from the official page; it is not in git) and its weights may not be extracted. If the toy is ever sold or charges its users, voice@chiaki.ch must be notified. The vocoder is Apache-2.0.

## 1. Options compared

| Option | Russian | English | Offline | Runs in C++ | Licence | Verdict |
|---|---|---|---|---|---|---|
| Speaking voice + TD-PSOLA (built in PR 56) | yes | yes | yes | yes | ours | Kept as fallback. Sounds like speech on a tune. |
| **DiffSinger, CHiAKi v1.8.1** ([model card](https://huggingface.co/chiakic/chiaki-diffsinger)) | trained | trained | yes | ONNX | free, embed with credit, no standalone redistribution | **Chosen.** One voice for both languages, 28 languages in all, range C3–G5. |
| Other DiffSinger / OpenUtau voicebanks | a few, mostly UTAU-style or Japanese-first | some | yes | ONNX | each bank its own terms, many non-commercial | No better RU+EN bank found. |
| SoulX-Singer (Apache-2.0, February 2026) | no | yes | GPU, Python | no | Apache-2.0 | English only; no Russian. |
| LUNAI and other OpenUtau forks | depends on the bank | depends on the bank | yes | C# | per bank | An editor, not a voice. |
| Synthesizer V, ACE Studio, cloud singing APIs | some | yes | no or paid | no | commercial | Not offline and not free. |

## 2. The pipeline (`toy/backends/sim/src/sim_sing.cpp`)

A port of OpenUtau's DiffSinger renderer:

1. **Words to phonemes** (`toy/brain/sing_phonemes.hpp`, portable C++): Russian by rules (stress from a word list, then a guess; iotation, soft and hard consonants, vowel reduction to `A`/`E`/`Y`, final devoicing and voicing assimilation); English from a word list for the songs and names, then spelling rules. Each vowel goes on its note with the consonants before it; a word's last consonants go on the note of its last vowel; one-letter words such as «в» join the next word.
2. **Durations.** `dsdur/linguistic` and `dur.onnx` predict phone lengths; the consonants before a vowel keep their length and end on the beat, vowels fill the rest of the note.
3. **Pitch.** `dspitch` predicts a natural pitch curve (with slides and vibrato) around the notes.
4. **Variance.** `dsvariance` predicts breathiness and tension.
5. **Acoustic model** to a 128-band mel spectrogram, with the speaker embedding and a gender input (`--sing-gender`, 0 = as recorded, −0.42 sounds like a boy).
6. **Vocoder** (`chiaki_vocoder`) to 44.1 kHz audio, resampled to the toy's rate.

Diffusion steps: acoustic 20, variance 20 (the bank recommends 40; 20 is half the time with no difference heard), pitch 10.

ONNX Runtime is not built or downloaded separately: `toy-sim` loads the copy that comes with sherpa-onnx (`.toy-sim/stt/lib`, from `get-stt`), using the C API headers vendored in `toy/backends/sim/third_party/onnxruntime`.

## 3. How it fits the toy

- `brain::Singer` is a new interface next to `Voice`: it gets a phrase as `SungNote`s (phonemes, MIDI pitch, length) and returns audio plus a lead (how long before the first beat the audio starts, for onset consonants). `Performer::setSinger` uses it for every sung phrase; spoken parts and humming are unchanged.
- The singer runs on its own thread. A phrase the performer needs now jumps the queue; the rest are songs rendered ahead.
- Rendered phrases are cached on disk in `.toy-sim/sing/cache` (one file per phrase, keyed by voicebank, settings, phonemes, pitches and lengths). A slot filled with a new name renders once, then it is cached too.
- `toy-sim` options: `--singer auto|voice` (`voice` keeps the old singing), `--sing-dir DIR` (default `.toy-sim/sing/Chiaki`), `--sing-gender G` (−1..1).

## 4. Checked

- Sung pitch, Russian «Звёздочка»: median 19 cents off the note, 13 of 14 notes within 50 cents.
- Words, by Parakeet v3: the English birthday song is transcribed word for word; Russian lines partly (Parakeet is weak on Russian singing; by ear they are clear). Samples are in the project files, `singing-games/diffsinger-*.wav`.
- Synthesis time on 4 cores: Russian birthday 13 s for 14 s of audio, lullaby 24 s for 30 s, English «Twinkle» 17 s for 29 s; cached 0.5 s.

## 4a. Russian pronunciation, second pass (December 21, 2026)

Andrey: the Russian songs still need work. Every Russian song line was checked by its phonemes and the sung songs were scored with Whisper large-v3-turbo (word and letter error rate against the lyrics; three renders per setting, since each render differs a little).

- **Fixed in the words.** Words are split where the song splits them («звёз-да», «рож-день-я», «Глаз-ки»): consonants written at the end of a note's syllable now end that note instead of all going to the next one (one consonant is always left to start the next syllable). Short words that lean on a neighbour are sung without stress: на, над, за, под, по, до, про, от, из, без, об, со, во, ко, не, ни, же, ли, бы, но («над рекой» nAt, «вот же ты» zhY). Voicing runs on across such words and across words sung on one note («над домом», «вот же»), but not between words on notes of their own («фонарик | голубой»). Whisper now hears «над домом» where it heard «наступал».
- **The voice itself.** CHiAKi's Russian З and Ж come out unvoiced (measured: almost no energy at the voice's pitch during the consonant, against a clear voice bar for Д), so «зайка» is heard as «сайка» and «звезда» as «сеста». The same happens with the English, French, Polish and Italian z of the same voicebank. Lowering breathiness on those consonants brings the voicing back (Whisper heard «сидит», «звезда»), but over three renders per setting it blurred other sounds just as often (the lullaby got worse), so it is not used. Soft Т tends towards Ч («светишь» heard as «свечишь»). These are the voicebank's accent, not the words we give it.
- **What would fix the rest:** a DiffSinger voicebank recorded by a native Russian singer. None free with Russian and English was found ([hhskt_ru_phonemizer](https://github.com/Megageorgio/hhskt_ru_phonemizer) is a Russian phonemizer for OpenUtau, not a voice). Training our own voicebank needs a few hours of a singer's recorded songs with labels.

## 5. Not done, and next

- Web (WASM) and ESP32 keep PSOLA. On the house or an in-toy Linux board the same code runs as in `toy-sim`.
- Whether to use the boy voice by default (`--sing-gender -0.42`).
- Duets and harmony, and singing in the child's key.
- If the toy is ever sold: notify voice@chiaki.ch and show the credit in the parent app.
