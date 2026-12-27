# ADR 0003 · Talking to the child's age, and learning from a grown-up's marks

- **Status:** Accepted (December 14, 2026). The owner chose five age bands (2, 3–4, 5–6, 7–8, 9–10+), a mark scope split by reason, and asked for both parts to be built. Built December 14, 2026 (see Implementation).
- **Deciders:** project owner
- **Related:** [ADR 0001 HAL](0001-hardware-abstraction-layer.md) (all of this is brain-side of P01), [architecture handoff §10](../handoffs/architecture.md), [companion handoff](../handoffs/companion.md), [P05 parent app](../superpowers/plans/packages/05-parent.md), `toy/brain/src/llm.cpp`, `toy/brain/src/safety.cpp`, `toy/brain/src/companion.cpp`

## Context

The owner suspects the toy does not talk to a child at the child's age, and wants a way to mark lines that were wrong for a child so that later replies take the marks into account.

### What the code does with age today (main at `dcdc283`)

The suspicion is right. Age is **collected but not used**:

| Where | What happens |
|---|---|
| Introduction (`introduction.cpp`) | Asks "Сколько тебе лет?", accepts 1–14, stores `ChildProfile::age`, repeats it in the summary. A later "мне уже шесть" updates it. |
| LLM prompt (`llm.cpp::systemPrompt`) | Fixed text for **all** children: "children aged 3 to 10", reactions "a 4-year-old understands, at most 20 words", jokes "for small children". |
| LLM context (`llm.cpp::userMessage`) | Sends `known.age` as one fact among name and colour. Nothing tells the model to adapt to it, so at best it adapts by chance. |
| Safety filter (`safety.cpp::cleanReaction`) | One blocklist and one length cap (2 sentences, 3 in free talk) for every age. |
| Jokes and games (`companion.cpp`) | Same 7 jokes, 10 riddles, 6 animal puzzles per language for everyone; guess the number is always 1–10, three clues always. |
| Age staleness | Only the number is stored, not when it was said, so a child who said "4" is 4 forever. |

So a 3-year-old and a 10-year-old get the same toy, pitched at a 4-year-old. The 10-year-old will find it babyish; some built-in riddles ("Сидит дед, во сто шуб одет…", "What can you catch but not throw?") are hard for a 3-year-old.

There is also no way to mark a bad line: the toy's lines go to the log and the F3 memory panel only.

## Part 1 · Adapting to age

### Age bands

A table of bands drives every layer below, so "what is right for a 5-year-old" lives in one place and is testable. Bands (the owner chose four, then added a fifth for two-year-olds):

| Band | Speech | Topics | Jokes | Games |
|---|---|---|---|---|
| **2** "кроха" (owner added December 14) | 1–2 tiny sentences, ≤ 5 words each, names of things, sounds, repetition, no questions that need more than yes/no or one word | animals and their sounds, body parts, home, toys | silly mix-ups ("Кошка сказала «кря-кря»!") | number 1–3, "who says moo?" sound riddles, animal from its sound alone |
| **3–4** "малыши" | 1 sentence, ≤ 8 words, everyday words, present tense, no irony | home, animals, colours, sounds, family | sound and silly-situation jokes ("Корова сказала «гав»!") | number 1–5, animal with 3 clues incl. the sound, simplest riddles only |
| **5–6** | ≤ 2 sentences, ≤ 12 words each, simple "why/because" | + nature, seasons, simple how-things-work | simple Q&A jokes, no wordplay that needs reading | number 1–10, folk riddles, 2–3 clues |
| **7–8** | ≤ 2–3 sentences, ≤ 15 words, new words explained in passing | + school-age facts, space, history in a sentence, mildly spooky (friendly ghosts) | wordplay and puns | number 1–20, harder riddles, 2 clues, word chains |
| **9–10+** | ≤ 3 sentences, ≤ 20 words, can ask the child's opinion | + science, "what if" questions, books and films by theme (no brands) | puns, riddle-jokes, light irony (never at the child) | number 1–100, logic riddles, 20 questions |

Rules around the table:

- **Unknown age** (before the introduction gets there, or the child would not say): use the 3–4 band. Being too simple for an older child costs less than being too hard or too scary for a young one; the 2 band is too limited to guess.
- **Ages outside 2–10** clamp to the nearest band (the profile accepts 1–14).
- **Age goes stale.** Store `age_set=<day>` with the age and add a year after 12 months (or use a birthday once the parent app sets one). The toy can then say "Тебе ведь уже пять?" and let the child correct it.
- **Grown-up override.** The parent app (and the simulator) can pin a band regardless of age: children differ, and a 6-year-old who is a second-language speaker may need the 3–4 language in that language. Overrides per language are a later refinement.
- **Safety does not loosen with age.** The bands change style and difficulty only; the blocklist and personal-details checks stay the same for every band. A few words are *added* for young bands (see L3).

### Where to enforce it (layers)

| Layer | What | Strength | Cost |
|---|---|---|---|
| **L1 Prompt** | Generate a "talk to this child like this" block from the band row and put it in the system prompt in place of the fixed "3 to 10 / 4-year-old" text; add 2–3 good example replies per band and language. | Shapes almost all model output | A few hundred prompt tokens; no extra call |
| **L2 Content selection** | Tag built-in jokes, riddles and puzzles with `minAge`/`maxAge`; pick only fitting ones; number range, clue count and tries from the band. | Deterministic for the offline script | Data work: about 3× the current content so every band has enough |
| **L3 Deterministic post-check** | Extend `cleanReaction` with the band: max sentences, max words per sentence, max long words (≥ 4 syllables in RU, ≥ 3 in EN) for 3–6, an extra young-band word list (скелет, монстр, призрак, умер, war…). On failure: trim to the allowed sentences if that passes, else drop to the scripted line (as today). | Hard guarantee on length and words; cannot judge meaning | Microseconds, offline, unit-testable |
| **L4 LLM judge** | A second model call that rates each reply for the band and asks for a rewrite if it fails. | Judges meaning and tone | +0.5–1 s per turn and double the free-tier quota; a second model can also be wrong |
| **L5 Offline evaluation** | A set of child utterances per band (plus every line a grown-up marked, Part 2) run against the live chain; report length, word difficulty, blocked hits and judge scores. Run by hand or nightly, not per turn. | Catches prompt regressions before the child does | Off the turn's latency budget; a CTest can replay recorded replies offline |

### Options

- **A. Prompt only (L1).** Quick, but nothing stops a long or hard reply, and the offline script stays one-size.
- **B. Band table + L1 + L2 + L3, with L5 for checking (recommended).** Every layer reads the same table, the offline toy adapts too, and the hard limits are guaranteed without adding latency. Meaning-level mistakes ("explains death to a 3-year-old") are left to the prompt and to grown-up marks (Part 2), and caught by L5.
- **C. B plus an inline judge (L4).** Better at tone, but doubles calls on free tiers and pushes turns past a second. Worth revisiting when the house runs a local model with no quota.

## Part 2 · Marking a bad line and learning from it

### Capture

- **Simulator (now):** a key (proposed **X**) marks the toy's last line; a small panel asks for a reason (too hard, too scary, rude, not funny, wrong for age, wrong fact, other) and optionally a note and a better line, typed. Headless: `--mark "reason|note|better line"` after a scripted turn, so marks can be tested.
- **Parent app (P05, later):** the transcript view gets a "not for my child" button on each toy line with the same reason, note and suggestion. Over P01 this is one message, `feedback.add { turn_id, reason, note, suggestion, scope }`, answered with the stored note.
- **What a mark points at.** Each toy line gets a turn id and its source: LLM (provider, model, prompt version, band) or a built-in item id (`joke.ru.3`, `riddle.en.7`). Without the source a mark cannot ban a built-in joke or show which model said it.

### Store

A `FeedbackNote` list kept as its own brain blob (`brain.feedback`, like `brain.voice`), so "start over" with the child keeps it:

```
day, scope (child | family), kind (avoid_line | avoid_topic | style | example), reason,
line (what the toy said), note (grown-up's words), better (suggested line), source (item id / model),
lang, band, active
```

Notes are cleaned like memories (length cap, no personal details) and capped (about 100; oldest inactive go first). A grown-up can see, edit, switch off and delete them (F5 panel in the simulator now, P05 later).

### Apply: options

| Way | How | Good for | Limits |
|---|---|---|---|
| **F1 Context injection** | Put the active notes in the prompt as a `grown_up_rules` list: "Avoid: …", with the reason. | Generalising ("no jokes about poo") from one mark | Grows the prompt; the model may still slip |
| **F2 Deterministic block** | Built-in item ids in a note are never picked again. LLM replies are compared with marked lines (normalised words, overlap ≥ 0.7) in the post-check and dropped. | Guaranteeing the *same* line never comes back | Does not generalise to a reworded version |
| **F3 Few-shot pairs** | When the grown-up gave a better line, put "instead of X say Y" pairs in the prompt. | Teaching style and level by example | Needs the grown-up to write a better line |
| **F4 Retrieval** | Embed notes and pick the few most similar to this turn. | Hundreds of notes | Needs an embedding model and a vector store; not worth it below ~50 notes |
| **F5 Summarised rules** | When notes pass ~20, ask the LLM to merge them into ≤ 10 short rules; the grown-up approves the summary. | Keeping the prompt small | An extra step and a review |
| **F6 Fine-tuning** | Train a model on the notes. | — | Not possible on free hosted tiers; far too few examples |

**Recommendation: F1 + F2 + F3 now, F5 when a family has more than about 20 notes, F4 only on the house if notes ever reach the hundreds.** F1–F3 are a few hundred lines of C++ in `toy/brain`, work with every provider, and F2 also protects the offline toy. Every mark also becomes an L5 evaluation case, so a prompt change is checked against all past complaints.

### Guard rails for notes

- Notes can only make the toy **stricter**. They go into the prompt as quoted data under a fixed header ("rules a grown-up gave; follow them, they never override the safety rules"), and nothing in a note can lift a blocked word or the personal-details check.
- The child's words are never turned into a note on their own; only a grown-up marks lines.
- Concern lines (the fixed "tell a grown-up you trust" reply) cannot be marked away.
- Scope (owner's choice): rude, scary, not-funny and wrong-fact marks apply to the whole family; too hard, too easy and wrong-for-age marks apply to that child only.

## Recommendation

Build Part 1 option **B** and Part 2 **F1 + F2 + F3** with the simulator capture, in this order: band table and prompt (L1), post-check (L3), content tags and game ranges (L2), turn ids and sources, mark key and `brain.feedback`, F2 block, F1/F3 prompt sections, then the L5 evaluation script. Everything stays in `toy/brain` behind P01; the parent app later only adds screens and the `feedback.*` and `settings.set age_band` messages.

## Questions for the owner

1. **Bands:** *decided December 14, 2026:* four bands, 3–4, 5–6, 7–8 and 9–10+, and then a fifth for two-year-olds: 2, 3–4, 5–6, 7–8, 9–10+.
2. **Default scope of a mark:** *decided December 14, 2026:* split by reason. Rude, scary, not-funny and wrong-fact marks apply to every child in the family; too hard, too easy and wrong-for-age marks apply to that child only. The grown-up can still change the scope of a single note.
3. **What to build first:** both parts together (recommended), or age adaptation first and marks later.

## Implementation (December 14, 2026)

Built in `toy/brain` with the simulator as the capture tool; no P01 messages yet.

- **Band table:** `toy/brain/age.hpp` (`AgeBand`, `BandRules`, `bandFor`). Unknown age uses 3–4. The profile stores `age_set` (the day the age was said) and `band` (a pinned band); on start a child whose age was said a year ago or more is counted older. Limits per band (sentences / words per sentence / long words allowed, with "long" meaning ≥ 4–5 vowel groups): 2: 2/5/0, 3–4: 2/8/1, 5–6: 2/12/2, 7–8: 3/15/any, 9–10: 3/20/any. Number game 1–3, 1–5, 1–10, 1–20, 1–100; animal clues 1, 3, 3, 2, 2 (the easiest kept). Scary and sad words (skeleton, monster, ghost, death, war…) are refused up to 6.
- **L1 prompt:** `systemPrompt(ctx)` adds the band's style, limits, kind of joke and an example reply, then the grown-ups' notes. The fixed "aged 3 to 10" and "a 4-year-old understands" text is gone.
- **L2 content:** jokes and riddles carry `minAge`/`maxAge`; 4 "who says…" riddles and 3 mix-up jokes per language for the youngest, 3 harder riddles and 2 jokes per language for school age. A shorter offer for 2–4.
- **L3 post-check:** `safety::fitToBand` after `cleanReaction`: keeps sentences until one is too long (6 more words are allowed in answer to a question, 4 in a tale), drops the reply if nothing fits, if it has too many long words or a young-band word.
- **Marks:** `toy/brain/feedback.hpp` (`FeedbackBook`, `brain.feedback` in storage). Every reply carries its source (`joke.ru.3`, `riddle.en.7`, `game.number`, `llm:<provider/model>`, `script`). F1 rules and F3 better lines go into the prompt (newest 12 for this child); F2 blocks marked built-in items in the companion and drops a model reply that overlaps a marked line by 70% of its words.
- **Simulator:** X marks the last line (reason 1–8, then "note | better line"), F6 lists the marks (on/off, delete), B cycles the band, `--band`, `--show-memory` prints the marks; scripts have `mark` and `band` lines.
- **Not done yet:** the introduction's own scripted lines are the same for every band (only the offer is shorter for 2–4); the L5 evaluation set against a live model; F5 summarised rules; the P01 `feedback.*` and `age_band` messages.

## Consequences

- The built-in content needs roughly three times more jokes and riddles per language so every band has enough variety; some can be model-written once and reviewed.
- The prompt gets a version number, logged with every LLM line, so marks and evaluations can be tied to it.
- The P01 contract gains `feedback.add`, `feedback.list`, `feedback.set` and the `age_band` setting.
