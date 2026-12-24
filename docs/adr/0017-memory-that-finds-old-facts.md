# ADR 0017: Memory that finds old facts, and tells real from pretend

Status: Accepted (approved by Andrey, December 23, 2026; built with the defaults below)

## Context

The toy kept at most 60 facts and sent a model the newest 20, without dates. The 61st fact deleted the oldest for good, so a dinosaur introduced in summer was gone by autumn. What was said in pretend play could be saved as true. A fact that changed ("Rex lives at grandma's now") stayed next to the old one. A restart, which the hosted page also does when the model is changed, lost the last exchanges and the running game.

The [Memory Engine 2.0 proposal](proposed-memory-engine-v2.md) answers this with an SQLite store in the house and a memory service. There is no house server yet. Andrey asked for the smaller version in the toy's own brain, a bigger profile that fills up in talk and games, and facts separated by world.

## Options

| Option | For | Against |
|---|---|---|
| A. All of Memory Engine 2.0 | one authority for several devices, history, provenance | needs the house server (P01, P02), which does not exist |
| B. A library (Mem0, Graphiti, LangMem) | ready extraction and search | Python or TypeScript services; the brain is C++ and WebAssembly and must work offline |
| **C. Its rules and test list in the C++ brain now, the server parts later** | works offline and in both simulators today | search by words and a small list of concepts, not by meaning |

## Decision

Option C.

- **300 facts, searched every turn** (`memory.hpp`). A model gets at most 20: those that fit the child's words, the last exchanges and the game, and at least a quarter of the places for the newest. Word forms, Russian and English, names written in the other alphabet and about fifty everyday things (пёс, собака, dog) meet. Each fact comes with its day.
- **Worlds.** A fact is `real`, `pretend`, `story`, `dream` or `unsure`. In a made-up game nothing is saved as real, whatever the model says. Only real, still true facts are mentioned by the toy on its own.
- **No longer true.** The model names the facts it was shown that the child's words make untrue. They stay, marked so, and are used only when the talk is about them.
- **A profile that fills up in talk and games.** Sixteen fields (favourite food, toy, book, hero, song, game, activity and place, dream job, bedtime toy, family, friends, pets, learning, dislikes, fears) and how often each game was played. On every fourth turn of free talk the toy may ask about an open field, if it fits. Plain sentences ("моя любимая еда — пицца") are understood without a model.
- **A grown-up's word wins.** A name, age, field or fact set in the parent app is not changed by talk. A deleted fact leaves a number made from its words, not the words, and is not learned again from the same words.
- **When the memory is full**, what is no longer true goes first, then the imaginary, then the oldest real fact. Kept facts and concerns go last. Concerns still never reach a model.
- **The talk of the moment** (`brain.talk`, apart from the profile): the last four exchanges, used for up to 12 hours, and the running game, for up to 3. Songs and movement games start anew. A saved game that does not check out in every field is refused whole. Exchanges with a concern are not written.
- **Same storage.** New line kinds in `brain.profile`. An older toy still reads the real facts and ignores the rest.

## Measured

`toy_memory_bench`, 40 questions about facts spread over a made-up year. It measures only whether the right fact is among those a model would read, not what a model then says. The questions were written by the author of the search; the first run found 90% at 300 facts, and two word-ending mistakes it showed were then corrected. Real children will ask in ways this list does not have.

40 questions about facts spread over a year. Share whose fact a model gets to read:

| facts told | before (newest 20 of 60) | all 60 kept before | now (20 of 300) | now, in the first 5 | search, typical / slowest ms | characters sent, before / now |
|---:|---:|---:|---:|---:|---:|---:|
| 60 | 32% | 100% | 100% | 95% | 0.32 / 0.53 | 682 / 901 |
| 150 | 12% | 40% | 98% | 92% | 0.54 / 0.59 | 714 / 935 |
| 300 | 5% | 20% | 92% | 88% | 1.23 / 1.37 | 900 / 1112 |
| 600 | 2% | 10% | 42% | 38% | 1.46 / 1.62 | 990 / 1205 |

With 300 facts:

| question | found |
|---|---:|
| same words, Russian | 12 of 12 |
| same words, English | 10 of 10 |
| told in one language, asked in the other | 8 of 10 |
| asked with another word | 7 of 8 |

Not found with 300 facts:
- бабушка приехала -> Granny Rosa lives by the sea.
- мой воздушный змей улетел -> Got a kite for the holiday.
- купи мне пломбир -> Любит мороженое с клубникой.

With 600 facts told, half have been dropped, which is the limit of 300 and not the search. Times are from the cloud container; the toy's board will be slower and is not measured. CI fails when fewer than 90% are found with 300 facts, or any of the same-word questions is missed.

## Consequences

- The instructions to the model grew from about 13,200 to 16,100 characters. Online models should hardly notice; a small local model reads them more slowly. Not measured.
- Two conversations compare models on this: "Remembers an old toy, and what has changed" and "Is it real or pretend?". Gemini Flash-Lite met 31 of 33 expectations, Gemma 3 4B 21 of 33 ([results](../research/llm-comparison.md#the-new-memory-with-real-models)). A model of Gemma's size does not follow a change such as "Rex lives at grandma's now".
- **Memories go to online models by default** (Andrey, December 23, 2026: "should go for now. We may revisit it later"). A parent is not asked for permission first. Concerns still never go.
- Anything a word list cannot link ("пломбир" and "мороженое") is missed. Search by meaning is the next step if this shows up in real talk. Tried on December 24, 2026 with a small multilingual model: it found "пломбир", but fewer facts overall, and no more together with words ([method](../../bench/memory/README.md)).
- The last exchanges are now written to storage, also on the hosted page. They were only in memory before. The parent app says so.
- **No invented memories, and dates that hold** (December 24, 2026). The instructions held example names, and Gemma remembered one of them as the child's dinosaur. They are out, and `claimsUnknownMemory` replaces an "I remember" that no known fact backs. `withDates` saves "tomorrow" in a real fact as a date, in Russian and English; `now` in the request has the date; the hello says "today" on the day and drops plans that are over.
- **A grown-up's word holds everywhere, and Forget reaches further** (December 24, 2026). `locked` also takes `toy_name`, `colour` and `animal`. A mark or a comment takes a copy of the memory along; Forget now clears the fact there too, only in those stored since that day ([ADR 0008](0008-parent-app.md)).
- Left for the house: one authority for several toys, history of each change and its source, expiry dates, search by meaning. The line format maps onto the proposal's tables.
