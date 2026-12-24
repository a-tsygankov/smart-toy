# Memory Engine 2.0: architecture and status

Updated December 24, 2026, from the code at 535570e. First written December 23 as a proposal.

**In short.** The toy's own half is built and in use in both simulators: it finds old facts, keeps real and pretend apart, lets a grown-up correct it, and continues after a restart ([ADR 0017](../adr/0017-memory-that-finds-old-facts.md), [ADR 0018](../adr/0018-maths-practice-that-remembers.md)). The other half, one store in a house server for several toys and children, is still only [proposed](../adr/proposed-memory-engine-v2.md). No server code exists.

| Mark | Meaning |
|---|---|
| ✅ Built | in the code, with tests |
| 🟡 Partly | some of it is built; the text says what is missing |
| 💡 Suggested | designed here, not built |
| ⛔ Not now | looked at and set aside, with the reason |

Contents: [1 Now](#1-the-memory-now) · [2 Where it is used](#2-where-it-is-used) · [3 Status](#3-what-is-built-and-what-is-not) · [4 Results](#4-results) · [5 Analysis](#5-analysis) · [6 Next steps](#6-next-steps) · [7 The house](#7-the-house-suggested)

## 1. The memory now

Everything in this section is ✅ built. It is portable C++ in `toy/brain`, so the desktop simulator, the browser and a later board share it.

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

Worries ("concerns") are left out before the search starts.

## 2. Where it is used

| Part of the toy | What it takes from the memory | With a model | Without |
|---|---|---|---|
| Free talk | up to 20 fitting facts, all filled fields, the three games played most | ✅ | "Do you remember …?" is looked up and answered |
| Greeting | a real, current fact; the running game after a restart | ✅ | ✅ |
| Asking a friend's question | now and then, a field that is still empty | ✅ | – |
| Lines written ahead (greetings, questions about something it knows) | newest facts | ✅ | the built-in lines |
| Games | the running game goes on after a restart; songs, dancing and freezing start anew | ✅ | ✅ |
| Sums | hard ones come back after 1, 3, 7, 14 and 30 days | ✅ | ✅ |
| How it talks | age or birthday chooses the age band | ✅ | ✅ |
| Parent app | shows and edits facts, fields and sums | – | – |
| Simulators | Memory view, F3, `--show-memory` | – | – |
| Comments and marks | a copy of the profile without worries goes along, for the reviewer | – | – |
| [Conversations for comparing models](../protocols/scenario-run-v1.md) | start with a given memory and check what was learnt | ✅ | ✅ |

**Similar systems elsewhere.** [Mem0](https://github.com/mem0ai/mem0), [Graphiti](https://github.com/getzep/graphiti), [LangMem](https://github.com/langchain-ai/langmem) and [Letta](https://github.com/letta-ai/letta) give assistants a long-term memory. They are Python or TypeScript services, so none of them runs inside the toy. The closest toy project, [xiaozhi-esp32-server](https://github.com/xinnan-tech/xiaozhi-esp32-server), keeps memory on a server and lets you choose between a local summary and Mem0. That is close to section 7.

## 3. What is built, and what is not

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
| MEM-03 Safety | 🟡 | locks, worlds, Forget, no worries to models. Missing: several children, guests, backups |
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
| A parent's correction survives the model | 🟡 name, age, fields and kept facts do; **the toy's nickname and the favourite colour and animal are not locked** |
| A story about the moon is never real | ✅ |
| A brother or guest gives other facts | 💡 the toy cannot tell who is speaking |
| A deleted memory does not return | 🟡 not from the same words. There are no backups or index it could return from |
| Power cut in the middle | 🟡 saved after every turn; the turn being spoken is lost |
| Interrupted game | ✅ for 3 hours; damaged saves are refused whole |
| Worries never reach a model from memory | ✅ (a model does read the sentence while the child says it) |
| No model available | ✅ rules answer; a chosen local model never falls back to an online one |
| Unknown favourite | 🟡 the model is told to say it does not know; no conversation checks it |
| A model tries to change the rules | ✅ its answer has no field for them |

## 4. Results

**Does the right fact reach the model?** 40 questions about 300 made-up facts from a made-up year (`toy_memory_bench`, repeated on December 24):

| Facts told | Before: newest 20 of 60 | Now: 20 of 300 |
|---:|---:|---:|
| 60 | 32% | 100% |
| 150 | 12% | 98% |
| 300 | 5% | 92% |
| 600 | 2% | 42% |

With 600 facts half have been dropped, so the last row shows the limit of 300, not the search. A search takes about 1.1 ms in the cloud container; the toy's board is not measured.

**Do models use it well?** The two memory conversations with real models, on Andrey's PC ([details](../research/llm-comparison.md#the-new-memory-with-real-models)):

| Model | Checks met | Typical answer |
|---|---:|---:|
| Gemini Flash-Lite, after two fixes in the toy | 57 of 60 | not noted |
| Gemini Flash-Lite, before them | 31 of 33 | 0.72 s |
| Gemma 3 4B, before them | 21 of 33 | 4.6 s |

[Neutrino-2](../research/llm-comparison.md#neutrino-2-on-the-laptop) played all 19 conversations, these two among them, and met 95% overall in 5.2 s. Its result for these two alone was not written down. Qwen has not played them.

**Would search by meaning help?** Tried for this update with a small multilingual model ([method](../../bench/memory/README.md)):

| Right fact among 20, of 40 questions | Found |
|---|---:|
| By words, as built | 36 |
| By meaning (multilingual-e5-small) | 28 |
| Both together | 36 |

It found "пломбир" (ice cream), which words miss, but lost another question, and did poorly between Russian and English. The questions favour the word search, because both have the same author.

**What it costs.** In the first runs a question to Gemini came to about 4,200 tokens, most of it fixed instructions. This proposal had planned 3,300 for a chat. The memory work made the instructions 22% longer. A full profile of 300 facts is about 22 KB; the hosted simulator allows 512 KB.

## 5. Analysis

**Strengths**

- It works without a network and without a server, the same way in both simulators.
- Search is no longer the weak point. The model matters more: Gemma got the right facts and still argued with the child.
- The rules that protect a child do not depend on the model: worlds in games, locks, worries.

**Weaknesses**

1. **Forgetting is not complete.** Forget clears the profile. Copies stay in earlier marks and comments, which carry the memory along, and with an online provider that was asked before. `brain.talk` can still hold the sentence for a while.
2. **A changed fact can be half saved.** In one try of five Gemini marked "Rex lives at home" as over and did not save where he lives now.
3. **One toy, one child.** What a brother says counts as the child's.
4. **No history.** A fact has a day, but not who said it or what it replaced.
5. **The instructions are long**, which a small local model pays for in seconds.
6. **The evidence is thin.** All data is made up, by the same author as the search. No child has talked to this memory.

**Decided by Andrey on December 23:** memories go to online models by default for now, and this may be revisited.

## 6. Next steps

In the order suggested. None is started, and the first four need no server.

| | Step | Why | Size |
|---|---|---|---|
| 1 | Lock the toy's nickname, and the favourite colour and animal, once a grown-up sets them | a gap in the proposal's own test list | small |
| 2 | If a fact is marked as over and nothing replaces it, ask the child once | closes the half-saved change | small |
| 3 | Leave the memory out of marks and comments, or remove it from them on Forget | makes Forget mean it | small to medium |
| 4 | Shorten the instructions, by activity | faster local models, cheaper online ones | medium |
| 5 | Collect real questions the search missed, from reviewers | the only fair test of the search | small, needs people |
| 6 | The house: one store for several toys | needed for a second toy, a second child or backups | large |
| ⛔ | Search by meaning | no gain measured, 118 to 470 MB more. Look again after step 5 | – |
| ⛔ | Mem0, Graphiti, LangMem, Letta | need a server; look again with the house | – |

```mermaid
flowchart LR
  S1[1 to 3: close the gaps] --> S4[4: shorter instructions]
  S1 --> S5[5: real questions]
  S5 --> Q{Does the search miss much?}
  Q -->|yes| V[Search by meaning]
  Q -->|no| Keep[Keep words]
  S4 --> D{A second toy or child?}
  D -->|yes| H[6: the house]
  D -->|no| Stay[Stay in the toy]
```

## 7. The house (suggested)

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
- Starting limits for the whole request, in tokens: greeting 1,500, chat 3,300, game 2,450, story 3,450. The toy is above them today (section 4). Safety rules are never cut.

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
