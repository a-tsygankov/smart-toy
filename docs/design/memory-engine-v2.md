# Memory Engine 2.0: architecture and status

Updated December 24, 2026. First written December 23 as a proposal.

**In short.** The toy has its own memory, and it works in both simulators. It finds a fact from months ago, keeps real life apart from pretend, takes corrections from a grown-up, and carries on after a restart ([ADR 0017](../adr/0017-memory-that-finds-old-facts.md), [ADR 0018](../adr/0018-maths-practice-that-remembers.md)). What doesn't exist yet is the second half: one store in a house server for several toys and children. That's [proposed](../adr/proposed-memory-engine-v2.md), with no code behind it.

Short of time? Read [section 2](#2-what-the-model-is-told). It shows real messages and real answers.

| Mark | Meaning |
|---|---|
| ✅ Built | in the code, with tests |
| 🟡 Partly | some of it is built; the text says what is missing |
| 💡 Suggested | designed here, not built |
| ⛔ Not now | looked at and set aside, with the reason |

Contents: [1 Now](#1-the-memory-now) · [2 What the model is told](#2-what-the-model-is-told) · [3 Where it is used](#3-where-it-is-used) · [4 Status](#4-what-is-built-and-what-is-not) · [5 Results](#5-results) · [6 Analysis](#6-analysis) · [7 Next steps](#7-next-steps) · [8 The house](#8-the-house-suggested)

## 1. The memory now

All of this is ✅ built. It's portable C++ in `toy/brain`, so the desktop simulator and the browser share it, and a board can later.

```mermaid
flowchart TD
  Child([Child speaks]) --> Rules[Rules: names, yes and no, games, alarms]
  Rules --> Search[Search: at most 20 facts that fit]
  Profile[(brain.profile)] --> Search
  Talk[(brain.talk)] --> Search
  Search --> Model[Language model, if one is connected]
  Model --> Checks[Checks: world, private details, parent's locks]
  Checks --> Answer([Toy answers])
  Checks --> Profile
  Checks --> Talk
  Rules -->|no model| Answer
  Parent([Grown-up in the parent app]) <--> Profile
```

### What is kept

| Kept | Limit | Where in the code |
|---|---|---|
| Name, age, birthday, language, favourite colour and animal | one each | `ChildProfile` |
| Fields that fill up in talk: favourite food, toy, book, hero, song, game, activity and place, dream job, bedtime toy, family, friends, pets, learning, dislikes, fears | 16 fields; lists hold 6 | `about`, `aboutFields()` |
| Facts, one sentence each, with day, topic and world | 300 | `memories` |
| Games played, with counts | 64 | `games` |
| Sums, by month and due for repeating (from the 7–8 band) | 12 months | `practice` |
| Topics to avoid, set by a grown-up | 20 | `avoidTopics` |
| What a grown-up locked, and numbers left by deleted facts | 200 deleted | `locked`, `forgotten` |
| The last four exchanges | used for 12 hours | `brain.talk` |
| The running game | used for 3 hours | `brain.talk`, `Companion::checkpoint` |

The desktop keeps these in `.toy-sim`, the hosted simulator in its D1 database under the reviewer's name.

### A fact's life

```mermaid
stateDiagram-v2
  state "Real" as Real
  state "Pretend, story, dream or unsure" as Imagined
  state "No longer true" as Past
  state "Kept by a grown-up" as Kept
  state "Forgotten" as Gone
  [*] --> Real: child tells it
  [*] --> Imagined: said in a game, or a dream
  Imagined --> Real: child says it is real
  Real --> Past: child says it changed
  Past --> Real: child says it again
  Real --> Kept: Keep
  Imagined --> Kept: Keep
  Past --> Kept: Keep
  Real --> Gone: Forget
  Imagined --> Gone: Forget
  Past --> Gone: Forget
  Kept --> Gone: Forget
```

- Nothing said in a made-up game is saved as real, whatever the model says.
- An imaginary fact that the child takes back is dropped.
- A forgotten fact leaves a number made from its words. The same words are not learnt again; other words for the same thing can be.
- **Some facts are over by themselves**, worked out from the day they were told, with nothing written: a feeling after 7 days, a plan the day after its date, a plan without a date after 30 days, or a year if it names a season, a birthday or holidays. The toy keeps them, doesn't bring them up, and tells the model they are over, so it can ask how the museum was. They are still found when the child asks.
- A toy that stays switched on follows the same clock: its game is gone after 3 hours, the last talk after 12.
- [Stories](../adr/0020-stories-that-fast-forward.md) play days and months in minutes to check all this with a real model.
- When the 300 places are full, the first to go is what is no longer true, then the imaginary, then the oldest real fact. Kept facts and worries go last.

### How a fact is found

```mermaid
flowchart LR
  Q[Child's words, weight 3] --> M
  A[Last exchanges and game, weight 1] --> M
  M[Match: word forms, Russian and English, 48 everyday things] --> W[Rare words count more]
  W --> T[15 places: what fits]
  N[Newest facts] --> F[At least 5 places]
  T --> P[20 facts with their days, sent to the model]
  F --> P
```

Worries the child told ("concerns") are left out before the search even starts.

## 2. What the model is told

A language model remembers nothing between two sentences. Every time the child speaks, the toy packs what the model needs into one message, sends it, and starts from zero the next time. So "the toy remembers" really means "the toy put the right line into the message".

This section opens that message. The Russian examples are recordings of Gemini Flash-Lite from December 24, with made-up children. The English ones come from the toy's own code, with a made-up girl called Mia.

### One question, piece by piece

```mermaid
flowchart LR
  subgraph Fixed[Instructions, about 16,000 characters]
    I1[Rules and safety]
    I2[How to talk at this age]
    I3[Topics to avoid, lines a grown-up marked]
  end
  subgraph Message[Message, new for every sentence]
    M1[now: weekday, date and time]
    M2[known: name, age, favourites, 20 facts]
    M3[recent: last 4 exchanges]
    M4[game: which one, question, answer]
    M5[could_ask: one thing to find out]
    M6[child_said]
  end
  Parent([Parent app]) --> I3
  Clock([Clock]) --> M1
  Profile[(brain.profile)] --> I2
  Profile --> M2
  Profile --> M5
  Talk[(brain.talk)] --> M3
  Talk --> M4
  Mic([Speech recogniser]) --> M6
  Fixed --> LLM[Model]
  Message --> LLM
```

Here's a real one. Masha is five, and in August told the toy about a dinosaur. Twenty-three other facts have come in since. Now it's December (the original is in Russian, shortened here):

```jsonc
{
  "toy_language": "ru",
  "now": "Wednesday daytime, 16:30",              // clock; the date is there too now
  "step": "done",                                 // the introduction is over
  "known": {                                      // brain.profile
    "child_name": "Маша", "toy_name": "Бобо", "age": "5", "colour": "blue", "animal": "коты",
    "about": { "fav_food": "суп" },
    "memories": [                                 // 20 of 24 facts
      "24) 2026-11-16 feelings: Скучает по лету.",         // misses summer
      "23) 2026-11-13 activities: Смотрела на салют.",     // watched fireworks
      // ... 17 more of the newest ...
      "1) 2026-08-02 pets: Есть игрушечный динозавр Боб."  // has a toy dinosaur, Bob: found by the search
    ] },
  "recent": [],                                   // brain.talk: nothing said yet today
  "game": { "kind": "choosing", "question": "", "answer": "" },  // the toy has just offered games
  "child_said": "а ты помнишь моего динозавра?"   // do you remember my dinosaur?
}
```

> **Toy:** Конечно помню! Твоего игрушечного динозавра Боба.<br>
> *(Of course I do! Your toy dinosaur, Bob.)* 0.77 s

Look at fact 1. It's the oldest of all, and without the search it would have missed the cut. The other nineteen are simply the newest, there because the places were free.

The model sends back more than a sentence. It fills in a small form, and the toy reads each field on its own:

| Field | What the toy does with it |
|---|---|
| `reaction` | says it, once the safety and age checks agree |
| `remember` | up to 3 new facts, each with its world: real, pretend, story, dream, unsure |
| `about` | up to 3 profile fields, such as favourite food |
| `outdated` | numbers of facts that are no longer true |
| `activity`, `wish`, `correct` | starts, changes or judges a game |
| `mood`, `concern` | the face, and an alarm for a grown-up |

### Where each piece comes from

| Piece | Source | Lives for | What it does to the answer |
|---|---|---|---|
| Name, age, favourites | introduction, talk, parent app | until changed | the name in a sentence, length and words for the age |
| Facts | talk, parent app | until pushed out by newer ones or forgotten | "Your toy dinosaur, Bob" |
| Last 4 exchanges | this talk | 12 hours | "he", "it" and "there" make sense |
| Running game | game rules | 3 hours | the model judges the answer instead of chatting |
| Weekday, date and time | clock | – | "Good night" at the right moment, and which plans are for today |
| Something to ask | the first empty profile fields | one turn in four | now and then a question of its own |
| Topics to avoid, marked lines | parent app, reviewers' marks | until removed | stays away from them |
| **A schedule or calendar** | 💡 **doesn't exist** | – | nothing: the toy can't know about dance class at five |

Some things never go into the message from memory: worries the child told, results of sums, the birthday (only the age), and facts a grown-up deleted.

### The morning hello asks no model

This one surprises people. "Good morning, Mia!" comes from rules, so it's instant and works offline.

```mermaid
flowchart TD
  Wake([Toy wakes up]) --> G{Game still running?}
  G -->|yes| G1[Back to the game]
  G -->|no| B{Birthday?}
  B -->|yes| B1[Birthday song]
  B -->|no| N{Night?}
  N -->|yes| N1[Quiet hello, lullaby]
  N -->|no| A{How long away?}
  A -->|under 30 min| A1[You're back!]
  A -->|3 days or more| A2[We haven't played for ages!]
  A -->|else| T{Time of day}
  T -->|morning, 4 h or more away| T1[How did you sleep? Or a question about a memory]
  T -->|evening, 4 h or more away| T2[How was your day?]
  T -->|otherwise| T3[Something it knows, and an offer to play]
```

The same Mia, at different moments:

| When | The toy says |
|---|---|
| 8:05, after a night | Good morning, Mia! How did you sleep? |
| 8:05, with a line written ahead | Good morning, Mia! How is Rex the dinosaur doing today? |
| 13:00 | Yay, Mia! Hi! You are 5, I know that for sure! Want to hear a joke? … |
| 18:30 | Good evening, Mia! How was your day? |
| 22:30 | Shh, Mia, hello. It's night outside. Shall I sing you a lullaby? |
| Ten minutes later | Oh, Mia, you're back! What shall we play? … |
| Her birthday | Happy birthday, Mia! Hooray! Shall I sing you a birthday song? |

So where does "How is Rex?" come from? During an earlier talk, while nobody is waiting, the toy asks an online model for a handful of spare lines. It sends what it knows about the child and a list of what it wants: a morning hello, two questions about a memory, some praise. The lines pass the usual checks, wait up to 14 days, and are said once. (The Rex line in the table was written by hand, to show the mechanism.)

The model comes in with the child's reply. It then sees what the toy asked:

```jsonc
{ "now": "Thursday morning, 2026-12-24, 08:05",
  "toy_asked": "How was your sleep?",
  "known": { "child_name": "Mia", /* ... */ "memories": [
      "5) 2026-12-23 plans: Going to Granny's on December 24.",
      "4) 2026-12-22 dream, other: Flew over the sea on a whale.", /* 3 more */ ] },
  "recent": [],
  "child_said": "good, we are going today!" }
```

Read it as the model does. Going where? Fact 5 knows, since the toy saved "tomorrow" as a date and `now` says it's that day. Until December 24 neither was true: the fact still said "tomorrow" a day later, and `now` had a weekday without a date.

Does a model use it? Gemma, a small local one, still answers "That's wonderful, Mia! Going somewhere is so much fun!" and Granny doesn't come up. The toy's own hello does better, because code writes it: "I also remember this: Going to Granny's today." Once the day is over, the hello leaves the plan out.

### When something changes

Three sentences of the same recorded talk with Masha:

```mermaid
sequenceDiagram
  participant C as Masha
  participant T as Toy
  participant M as Gemini
  C->>T: Rex lives at grandma's now, not with us
  T->>M: fact 2, "Rex the dog lives at home"
  M-->>T: outdated: 2, remember: nothing
  Note over T: fact 2 is now "no longer true"
  C->>T: I like pizza most of all now
  T->>M: about: favourite food is soup
  M-->>T: about: favourite food is pizza
  Note over T: soup is replaced by pizza
  C->>T: Where does Rex live now?
  T->>M: fact 2 "no longer true", recent: "Rex lives at grandma's now"
  M-->>T: Rex lives at your grandma's now!
```

The last answer is right, yet the memory has a hole. Gemini crossed out the old home and never saved the new one, so the answer came from `recent`. Ask again tomorrow, when those four exchanges are gone, and the toy knows only where Rex *doesn't* live. That happened in one of five tries on December 23. Played again on December 24 with today's instructions, Gemini saved the new home five times out of five.

### In a game

Artyom, six, says "let's pretend, I'm the doctor and you're ill". The toy starts a game, and the message gets one more piece:

```jsonc
"game": { "kind": "pretend", "question": "Доктор, посмотри мою лапку. Что там?" },  // Doctor, look at my paw
"child_said": "я живу в больнице и у меня сто пациентов"   // I live in a hospital and have a hundred patients
```

> **Toy:** Ого, целая больница! Доктор Артём, у тебя наверняка очень много дел. …<br>
> *(Wow, a whole hospital! Doctor Artyom, you must be very busy.)*

Nothing was saved, and that's the point: Artyom doesn't live in a hospital. After the game came "by the way, I really do have a hamster, Kuzya". Kuzya was saved as real. A dream about a dragon, told at the start, is marked `dream`.

In a riddle, `game` also holds the right answer, so the model can accept "kitty" for "cat". It's told never to give the answer away.

### With memory and without

Same question, same model (Gemma 3 4B). Only the facts differ:

| Mia asks: do you remember my dinosaur? | The toy says |
|---|---|
| Fact in the message: "Has a toy dinosaur called Spike." | "Yes, I remember your dinosaur, Spike! He's a very brave dinosaur." |
| No facts, before December 24 | "Yes, Mia, I do remember **Rex** the dinosaur!" |
| No facts, now | "Oh, I don't remember that. Will you tell me?" |

Rex? Nobody told the toy about a Rex. The name stood in our own instructions, as an example: "How is Rex the dinosaur?" Gemma took it for a memory, four times out of four.

Removing the example wasn't enough. Gemma dropped the name and went on saying "Yes, I remember!", even with a rule against it in the instructions and a reminder right beside the question. So now the code checks. If the child asks about their own life, no known fact fits, and the reply says "I remember" without a single known fact in it, the toy says honestly that it doesn't. The check works for every model.

It isn't watertight. In Russian Gemma sometimes dodges the question without saying "I remember", and one reply in three was nonsense: "I have a very big dinosaur!"

### What could be better

| | Improvement | What a child would notice |
|---|---|---|
| 1 | If a fact is crossed out with nothing in its place, ask once | it still knows where Rex lives next week |
| 2 | A small calendar in the parent app: dance on Thursdays, Granny on Saturday | "How was dance class?" on a Thursday evening |
| 3 | One line about the last talk, kept for longer than 12 hours | "Yesterday you were a doctor. How is my paw?" |
| 4 | Send fewer facts that don't fit | clearer for small models; saves little, see below |

With a calendar, one line would be enough:

```mermaid
flowchart LR
  Cal[(Calendar in the parent app)] -.->|today: Granny's, dance at 5| Pick[What matters today]
  Plans[(Plans the child told, with dates)] -.-> Pick
  Pick -.->|today: ...| Msg[Message to the model]
  Pick -.-> Hello[Morning hello]
```

Would sending less make it cheaper? Hardly. Masha's message with 20 facts came to 4,430 tokens; Artyom's, with none, to 3,933. The memory costs around 500 tokens, and the instructions nearly all the rest. If anything gets cut, it should be those.

## 3. Where it is used

| Part of the toy | What it takes from the memory | With a model | Without |
|---|---|---|---|
| Free talk | up to 20 fitting facts, all filled fields, the three games played most | ✅ | "Do you remember …?" is looked up and answered |
| Greeting (no model asked, see [section 2](#the-morning-hello-asks-no-model)) | a real, current fact; the running game after a restart | ✅ | ✅ |
| Asking a friend's question | now and then, a field that is still empty | ✅ | – |
| Lines written ahead (greetings, questions about something it knows) | newest facts | ✅ | the built-in lines |
| Games | the running game goes on after a restart; songs, dancing and freezing start anew | ✅ | ✅ |
| Sums | hard ones come back after 1, 3, 7, 14 and 30 days | ✅ | ✅ |
| How it talks | age or birthday chooses the age band | ✅ | ✅ |
| Parent app | shows and edits facts, fields and sums | – | – |
| Simulators | Memory view, F3, `--show-memory` | – | – |
| Comments and marks | a copy of the profile without worries goes along, for the reviewer; Forget clears it there too, in those made since December 24, 2026 | – | – |
| [Conversations for comparing models](../protocols/scenario-run-v1.md) | start with a given memory and check what was learnt | ✅ | ✅ |

**Similar systems elsewhere.** [Mem0](https://github.com/mem0ai/mem0), [Graphiti](https://github.com/getzep/graphiti), [LangMem](https://github.com/langchain-ai/langmem) and [Letta](https://github.com/letta-ai/letta) give assistants a long-term memory. They are Python or TypeScript services, so none of them runs inside the toy. The closest toy project, [xiaozhi-esp32-server](https://github.com/xinnan-tech/xiaozhi-esp32-server), keeps memory on a server and lets you choose between a local summary and Mem0. That is close to section 8.

## 4. What is built, and what is not

```mermaid
flowchart TD
  subgraph Built[Built, in the toy]
    B1[Search by words, RU and EN]
    B2[Worlds]
    B3[Changed facts]
    B4[Fields filled in talk]
    B5[Parent's locks and Forget]
    B6[Restart: talk and game]
    B7[Benchmark and test conversations]
  end
  subgraph Partly[Partly]
    P1[Deleting every copy]
    P2[Size limits per activity]
    P3[History and source of a fact]
  end
  subgraph House[Suggested, needs the house]
    H1[One store for several toys]
    H2[Several children and guests]
    H3[Backups that respect deletion]
    H4[Tidying up in the background]
  end
  Built --> Partly --> House
```

| Work package of the [plan](../handoffs/memory-v2.md) | Status | What there is |
|---|---|---|
| MEM-01 Contracts | 💡 | the storage lines are a stable format, but there is no service to talk to |
| MEM-02 Store in the house | 💡 | nothing |
| MEM-03 Safety | 🟡 | locks, worlds, Forget (marks and comments too), no worries to models. Missing: several children, guests, backups |
| MEM-04 Benchmark | ✅ | `toy_memory_bench` with 60 to 600 facts, in every CI run; two conversations for models |
| MEM-05 Search | ✅ by words | in the toy instead of SQLite's FTS5, which misses Russian word forms ("собака", "собаку") |
| MEM-06 Library trials | ⛔ | nothing for a library to do until there is a house |
| MEM-07 Context | 🟡 | at most 20 facts. Missing: limits per activity, counted in tokens |
| MEM-08 Restart | ✅ | songs and movement games excepted |
| MEM-09 Parent app | 🟡 | keep, forget, correct, real or not. Missing: where a fact came from, how long it is kept, a second sign-in |
| MEM-10 Tidying up | 💡 | only near copies are merged, when they are saved |
| MEM-11 Relationship graph | ⛔ | no test failed for lack of one |

### The proposal's required tests

| Test | Status |
|---|---|
| Dinosaur Bob, a hundred facts later | ✅ in six wordings, Russian and English |
| Favourite blue, then purple | 🟡 purple is used; that it was blue is not remembered |
| A parent's correction survives the model | ✅ names, age, favourite colour and animal, fields and kept facts; tested |
| A story about the moon is never real | ✅ |
| A brother or guest gives other facts | 💡 the toy cannot tell who is speaking |
| A deleted memory does not return | 🟡 not from the same words. There are no backups or index it could return from |
| Power cut in the middle | 🟡 saved after every turn; the turn being spoken is lost |
| Interrupted game | ✅ for 3 hours; damaged saves are refused whole |
| Worries never reach a model from memory | ✅ (a model does read the sentence while the child says it) |
| No model available | ✅ rules answer; a chosen local model never falls back to an online one |
| Unknown favourite | ✅ an "I remember" without a known fact is replaced; tested |
| A model tries to change the rules | ✅ its answer has no field for them |

## 5. Results

**Does the right fact reach the model?** 40 questions about 300 made-up facts from a made-up year (`toy_memory_bench`, repeated on December 24):

| Facts told | Before: newest 20 of 60 | Now: 20 of 300 |
|---:|---:|---:|
| 60 | 32% | 100% |
| 150 | 12% | 98% |
| 300 | 5% | 92% |
| 600 | 2% | 42% |

The last row looks bad for a simple reason: the toy keeps 300 facts, so half of the 600 are gone before anyone asks. A search takes about 1.1 ms in the cloud container. We haven't measured it on the toy's board.

**Do models use it well?** The two memory conversations with real models, on Andrey's PC ([details](../research/llm-comparison.md#the-new-memory-with-real-models)):

| Model | Checks met | Typical answer |
|---|---:|---:|
| Gemini Flash-Lite, December 24, with dates and the "I remember" check | 60 of 60 | 0.70 s |
| Gemini Flash-Lite, December 23, after two fixes in the toy | 57 of 60 | not noted |
| Gemini Flash-Lite, before them | 31 of 33 | 0.72 s |
| Gemma 3 4B, before them | 21 of 33 | 4.6 s |

[Neutrino-2](../research/llm-comparison.md#neutrino-2-on-the-laptop) played all 19 conversations, these two among them, and met 95% overall, at 5.2 s an answer. We didn't write down its result for these two alone. Qwen hasn't played them.

**Would search by meaning help?** Not with the small multilingual model we tried ([method](../../bench/memory/README.md)):

| Right fact among 20, of 40 questions | Found |
|---|---:|
| By words, as built | 36 |
| By meaning (multilingual-e5-small) | 28 |
| Both together | 36 |

It did find "пломбир" (ice cream), which words miss. Then it lost a different question, and it did poorly between Russian and English. One caution: the questions and the word list have the same author, which favours words.

**What does it cost?** About 4,200 tokens a question with Gemini. The plan was 3,300 for a chat. Nearly all of it is fixed instructions, which the memory work made 22% longer; twenty facts add around 500 tokens ([section 2](#what-could-be-better)). Storage is no worry: a full profile of 300 facts takes about 22 KB, and the hosted simulator allows 512.

## 6. Analysis

**What works**

- No network and no server needed. Both simulators behave the same.
- Finding facts is no longer the weak spot; the model is. Gemma had the right fact in front of it and still argued with the child.
- The rules that protect a child don't depend on a model. Pretend play, a parent's locks and worries are handled in code.

**What doesn't, yet**

1. **Forget still has edges.** It clears the profile, and the marks and comments made since December 24, 2026. Older ones stay as they were. So does the same thing said in quite other words, anything the grown-up typed, a toy saved to a file, and whatever an online provider was sent. `brain.talk` can hold the sentence for up to 12 hours.
2. **A small model can still dodge.** It no longer gets away with an invented "I remember", but Gemma may answer beside the question.
3. **A change can be half saved.** Once in five tries on December 23, Gemini crossed out where Rex lived and didn't save where he lives now. In five more on December 24 it didn't happen. Five is too few to call it gone, and nothing in the toy catches it.
4. One toy, one child. If a brother talks, his words count as the child's.
5. A fact has a day, but not who said it or what it replaced.
6. The instructions are long, and a small local model pays for that in seconds.
7. The evidence is thin. All of it is made up, by the same author as the search, and no child has talked to this memory.

**Decided by Andrey on December 23:** memories go to online models by default for now. That may be revisited.

## 7. Next steps

Four steps are done since the first version: no invented memories, real dates for plans, locks for everything a grown-up types, and a Forget that reaches marks and comments. The rest is not started. This is the order I'd take them in; only the last needs a server.

| | Step | Why | Size |
|---|---|---|---|
| 1 | If a fact is crossed out and nothing replaces it, ask the child once | closes the half-saved change | small |
| 2 | Shorten the instructions, by activity | faster local models, cheaper online ones | medium |
| 3 | Collect real questions the search missed, from reviewers | the only fair test of the search | small, needs people |
| 4 | A small calendar in the parent app, and a line about the last talk | a hello that fits the day | medium |
| 5 | The house: one store for several toys | needed for a second toy, a second child or backups | large |
| ⛔ | Search by meaning | no gain measured, 118 to 470 MB more. Look again after step 3 | – |
| ⛔ | Mem0, Graphiti, LangMem, Letta | they need a server, so they wait for the house | – |

## 8. The house (suggested)

💡 All of this section is design. It is the part of the December 23 proposal that needs the house server ([P01](../superpowers/plans/packages/01-contracts.md), [P02](../superpowers/plans/packages/02-house.md)), shortened for whoever builds it; the first version is in Git at `9172565`. The toy's memory of section 1 becomes a client and the offline reserve, not a second place that can be written to.

```mermaid
flowchart TD
  Toy1[Toy: brain and offline copy] --> API
  Toy2[Second toy] --> API
  Parent[Parent app] --> API
  subgraph House[House server]
    API[Context, proposals, corrections] --> Rules[Who may read or write what]
    Rules --> DB[(SQLite, the only authority)]
    DB --> Jobs[Background: extract, tidy, expire]
    Jobs --> DB
    DB -.-> Index[(Search by meaning, if it earns its place)]
  end
  Rules --> Model[Permitted language models]
```

### Data, and what the toy has already

| Entity | Main fields | In the toy today |
|---|---|---|
| profiles | household, child, revision, language, birthday, pinned age band | 🟡 one child, no revision |
| facts | subject, kind, value, world, state, source, valid from and to, locked, replaces | 🟡 text, day, topic, world, past, kept |
| worlds | child, kind, which story | 🟡 the kind only |
| sources | turn, time, kind, confidence, consent, expiry | 💡 |
| episodes | topic, summary, source, world, time, importance | 💡 |
| activity checkpoints | child, activity, version, state, revision | 🟡 one game, in `brain.talk` |
| memory candidates | proposal, reason, status, expiry | 💡 |
| deletions | target, time, scope; never the content | 🟡 `forgotten` |
| index jobs | entity, revision, attempts | 💡 |
| feedback and play rules | marks, protected rules; care notes kept apart | ✅ marks in `brain.feedback` |

Composite household and child keys prevent mixing two profiles. Transactions, write-ahead log, UTC times plus the local time zone for schedules. An unknown date stays unknown. Confidence alone never makes a source an authority.

### Writing

```mermaid
sequenceDiagram
  participant T as Toy
  participant H as House
  participant W as Background worker
  participant M as Model
  T->>H: turn with its number and digest
  H->>H: save receipt and job
  H-->>T: receipt
  W->>H: take the job
  W->>M: only what is permitted
  M-->>W: suggested facts
  W->>H: suggestions with the revision they were made for
  H->>H: check, save, or send to the parent for review
```

- Proposed operations: `context.retrieve`, `memory.propose`, `memory.review`, `memory.correct`, `memory.forget`, `activity.checkpoint`, `activity.restore`, inside P01 rather than beside it.
- The answers are accepted, review, rejected or conflict. An old revision gives a conflict, never a silent overwrite. The hosted simulator already works this way for whole profiles: a save based on an old version is refused with 409.
- A repeated receipt returns the first one. A job runs only while its source and revision still hold.
- A parent's word outranks the child's, and the child's outranks a model's. A doubtful name or age goes to review.

### Reading

- First filter by household, child, guest, world, validity, deletion and permission, then search, then read each hit again from the database. An index is never the source.
- Combine word search, exact names and, if step 5 supports it, meaning by reciprocal rank fusion, as in the trial above.
- If the house does not answer in time, the toy uses its own copy. If there is none, it says it does not remember.
- Starting limits for the whole request, in tokens: greeting 1,500, chat 3,300, game 2,450, story 3,450. The toy is above them today (section 5). Safety rules are never cut.

### Deleting and moving in

- Forget first writes the deletion into a separate record, blocks reading at once, then removes the source, index and pending jobs. A restored backup applies the newest deletions before anyone can read it.
- The toy's `brain.profile` is imported once, marked as an old source. Nothing gets invented evidence. Worlds, locks and `forgotten` come along; worries are never indexed.
- Guests get a separate, short-lived memory. A child is chosen explicitly, not guessed from the voice.

### Goals to test against

Proposed, not measured: no unauthorized write, mixing of children, or return of a deleted fact in the tests; at least 90% of episodes found; at least 99% of changed favourites right; under 1% of pretend things told as real; 95% of searches within 100 ms on the house's hardware. For the toy, only the first kind and the share of facts found are tested today.

### Open decisions for Andrey

- How long each kind of memory is kept.
- Whether a family joke is kept word for word.
- How several children and guests are told apart.
- Whether the house runs this C++ brain or a new one behind the same contract.
- Which online providers may see memories in the long run.
