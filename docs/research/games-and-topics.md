# Games and conversation topics for each age band

December 20, 2026. Research and plan only; nothing here is built. The age bands are those of [ADR 0003](../adr/0003-age-adaptation-and-feedback.md) and `toy/brain/age.hpp`: **2, 3–4, 5–6, 7–8, 9–10+**. Singing has its own design in [sing-along research](sing-along.md) and is only referenced here.

## Summary

- **Today the toy has three games and jokes** (`toy/brain/companion.cpp`): riddles, guess my number, guess the animal. The band already changes the number range, the clue count and which jokes and riddles are picked. Everything else is free talk through the LLM.
- **Proposed: about 25 games built on 8 reusable game engines**, so a new game is mostly a content list per language, not new C++. Each engine works offline with built-in content and uses the LLM only to judge loose answers or to write a fresh turn.
- **Pick by band, not by age alone.** Two-year-olds get games where any sound or a squeeze counts; 3–4 get yes/no and one-word games; 5–6 get word play and short shared stories; 7–8 get word chains, quizzes and rules; 9–10+ get strategy, "what if" talk and games where the toy can lose.
- **Russian and English get their own content, not translations.** Folk riddles, «Доскажи словечко», «Назови ласково», «Города» and the Russian first-sound games depend on the language; English gets rhyme games, "I'm going on a picnic" and spelling.
- **Conversation topics per band** go into the prompt (ADR 0003 L1) as topics to offer, question starters and topics to steer away from; the safety rules stay the same for every band.
- **First build step (when Andrey asks):** the engine refactor plus the cheapest high-value games: «Съедобное — несъедобное» style yes/no games, «Доскажи словечко», word transforms (opposites, animal babies, «один — много»), sound riddles for the youngest, and a dialogic story for 3–6.

## 1. What the research says about young children and voice toys

| Finding | Source | What it means for the toy |
|---|---|---|
| At 2, a child typically says two words together, points to body parts and pictures when asked. | [CDC milestones, 2 years](https://www.cdc.gov/act-early/milestones/2-years.html) | 2-year-old games must accept a single word, a sound or a squeeze; the toy names things and the child points or repeats. |
| Preschoolers repair a failed voice turn mostly by repeating (79%) and getting louder (63%), rarely by rewording; they are persistent and seldom ask a parent. Systems should signal clearly when they did not understand, reframe the part they did understand, and never imply the child is at fault. | [Cheng et al., IDC 2018](https://faculty.washington.edu/alexisr/quack.pdf) | A game never says "wrong" because the recogniser failed. After one unclear answer the toy offers a choice ("Это кошка или собака?"); after two it plays on ("Давай я подскажу!"). |
| A voice agent asking dialogic questions during a story gave 3–6-year-olds the same story comprehension as a human reader, by raising on-topic talk. | [Xu et al., Child Development 2022](https://academic.oup.com/chidev/article/93/2/e149/8255019) | Story time with questions ("Как думаешь, что сделает ёжик?") is a strong activity for 3–6, not just games with right answers. |
| 3–4-year-olds liked a tangible agent more than a tablet; gentle suggestions and praise worked, bossy lines ("I want food now") felt "not nice"; out-of-context speech was called "weird". | [Explorations of VUIs for 3–4-year-olds, Univ. of Iowa](https://storycarnival.cs.uiowa.edu/public/research/Explorations%20of%20Voice%20User%20Interfaces%20for%203%20to%204%20Year%20Old%20Children.pdf) | Pretend play where the toy asks for help ("Покорми меня?") fits the plush form; the toy suggests, never orders, and stays on the game's topic. |
| Russian kindergarten practice uses short "словесные игры" without objects, graded by group: yes/no sorting, finish the word, diminutives, opposites, "what is extra", chains. | Kindergarten collections, e.g. [Словесные игры (детский сад №70, Белгород)](https://ds70-belgorod-r31.gosweb.gosuslugi.ru/netcat_files/19/8/slovesnye_igry.pdf), [для старшей группы (Ставрополь)](https://ds61-stavropol-r07.gosweb.gosuslugi.ru/netcat_files/19/8/kartoteka_slovesnyh_igr_dlya_vospitannikov_starshey_gruppy.pdf) | These games are familiar to Russian parents, need no screen and have one-word answers that the rule-based NLU can check. |
| Family word games like "theme words", "I'm taking on the hike…" (guess the hidden rule) work across ages with small rule changes. | [Мел: 7 словесных игр](https://mel.fm/zhizn/razvlecheniya/1076982-words_games) | Good 7–10+ games for one child and the toy, and for the whole family later. |

Child speech recognition is still weak, worse the younger the child ([Child speech recognition in HRI, 2024](https://arxiv.org/html/2404.17394v1)). The game design has to carry that: short closed answers for the young bands, a yes/no fallback, and the LLM judging loosely only where the band can say longer things.

## 2. Rules that hold for every game

- **The child can always stop.** "Хватит", "stop" or a squeeze ends any game at once (already true for today's games).
- **No losing for the young.** Up to 6 the toy never scores, never says "неправильно" twice in a row, and gives the answer gently after two misses. From 7 a score is fine if the child asks for one; from 9 the toy can win sometimes, and says so kindly.
- **Never blame the recogniser's failure on the child** (Cheng 2018). "Я не расслышал" is the toy's fault; then a choice of two, then play on.
- **Short games.** A game ends itself and offers "ещё?" after a fixed number of rounds per band (2: 3 rounds, 3–4: 5, 5–6: 6, 7–8: 8, 9–10+: 10), so the toy does not drone on. A grown-up can change it later in the parent app.
- **Same safety rules for all bands** (ADR 0003): the blocklist, personal-details checks and concern line apply inside games. Games never ask for the child's address, school, full name or photos; "I spy" with the camera waits for P03's shutter rules.
- **Content we may use.** Folk riddles, folk nursery rhymes and our own texts. Chukovsky, Marshak, Barto and Mikhalkov are still under copyright in Russia (all died after 1954), so the toy does not recite their poems; it may name a book ("Ты знаешь «Муху-Цокотуху»?").
- **Marks still work.** Every game item has an id (`gap.ru.12`, `yesno.en.4`) so a grown-up's mark blocks it (ADR 0003 F2), and an age range so the band picks it.

## 3. The game engines

Today each game is hand-written in `Companion`. Most new games are one of eight shapes; building the shape once makes the rest content.

| Engine | How a round goes | Offline check | LLM's part |
|---|---|---|---|
| **E1 Guess** (exists: riddle, animal, number) | Toy gives clues, child names the thing; hint after a miss. | Answer stems | Judges loose answers |
| **E2 Yes/No sort** | Toy says a word or a claim, child says yes or no ("Летает?" "Бывает так?"). | yes/no parser (already in NLU) | Writes fresh claims for 7+ |
| **E3 Gap** | Toy says a line and stops before the last word; child fills it. | Answer stems; any word counts for 2–4 | Judges rhyme for "any rhyme counts" |
| **E4 Transform** | Toy gives a word, child changes it (opposite, baby animal, many, small). | Curated answer list per item | Judges forms not in the list |
| **E5 Chain** | Turns alternate under a rule (last letter, category, cumulative list). | Word list per language | Checks a word exists and fits |
| **E6 Story** | Toy tells or builds a story; asks a question or for the next sentence at set points. | Scripted stories with branch points | Writes the continuation in band style |
| **E7 Action** | Toy asks for a movement or sound; the child does it (honour system: the toy cannot see). | Squeeze or any sound counts | none |
| **E8 Open question** | A question with no right answer ("Что бы ты выбрал…?"); toy reacts and gives its own choice. | Scripted reaction | Reacts to the child's reason |

Each item in content lists: `id`, `lang`, `minAge`, `maxAge`, the prompt, accepted answers, a hint, and for E6 the story steps. Lists live with the brain as data (later a content pack per language that the house can update), following P03's `content/{en,ru}/`.

## 4. Game catalogue

Bands: ● main fit, ○ works with simpler or harder items. "Screen" means the round display can show a picture, number or letter; every game still works without it.

| # | Game (RU / EN) | Engine | 2 | 3–4 | 5–6 | 7–8 | 9–10+ | Notes |
|---|---|---|---|---|---|---|---|---|
| 1 | «Кто как говорит?» / Who says moo? | E1 | ● | ● | | | | Toy makes the sound, child names the animal; or toy names, child makes the sound (any sound counts). Exists partly as riddles. |
| 2 | «Покажи носик» / Show me your nose | E7 | ● | ○ | | | | Body parts; the toy says "молодец!" after a pause. Toy can show the part on the face screen. |
| 3 | Echo and tap | E7 | ● | ○ | | | | From sing-along doc: toy says "ла-ла", child answers any sound. |
| 4 | «Какого цвета?» / What colour? | E1 | ● | ● | | | | Screen fills with a colour; child names it. The colour names and endings are already in the NLU. |
| 5 | «Съедобное — несъедобное» / Can you eat it? | E2 | ○ | ● | ● | | | Classic ball game without the ball. Variants: «Летает — не летает», "Is it hot or cold?". |
| 6 | «Бывает — не бывает» / Silly or true? | E2 | | ● | ● | ○ | | "Кошка лает?" Then the child may fix it ("Кошка мяукает!"). |
| 7 | «Доскажи словечко» / Finish the rhyme | E3 | | ● | ● | | | Own and folk couplets with the rhyme word left out. Also karaoke gap (sing-along). |
| 8 | «Чей детёныш?» / Baby animals | E4 | | ● | ● | | | корова → телёнок; cow → calf. |
| 9 | «Скажи наоборот» / Opposites | E4 | | ○ | ● | ● | | большой → маленький. |
| 10 | «Назови ласково» (RU) | E4 | | ● | ● | | | кот → котик; Russian-only, no English game. |
| 11 | «Один — много» (RU) / One, many | E4 | | | ● | ○ | | стул → стулья; mouse → mice. Teaches plural forms. |
| 12 | Story with questions (dialogic) | E6 | | ● | ● | ○ | | Toy tells a short story and asks "Что дальше?" at 2–3 points (Xu 2022). Folk tales (Колобок, Репка, Теремок) retold in own words. |
| 13 | «Что лишнее?» / Odd one out | E1 | | | ● | ● | | "Яблоко, груша, мяч" → мяч, and why. |
| 14 | «Я беру с собой в поход…» / I'm going on a picnic | E5 | | | ● | ● | ○ | Cumulative memory list; 3 items for 5–6, longer later. |
| 15 | Pretend play: shop, doctor for the toy, space trip | E6 | | ● | ● | | | Toy asks for help ("У меня лапка болит, полечишь?"). Gentle suggestions, no orders. |
| 16 | «Повторяй за мной» / Copy me (Simon says) | E7 | | ● | ● | ○ | | Hop, clap, touch your nose. The "Simon says" trick only from 5. |
| 17 | «Замри» / Freeze | E7 | ○ | ● | ● | | | Needs music: sing-along song pack plays, toy stops it, "Замри!". |
| 18 | First sound / «На какой звук?» | E1 | | | ● | ● | | "Слово «мяч» начинается на…?" Pre-reading; letter on the screen. |
| 19 | «Слова по цепочке» / Word chain | E5 | | | ○ | ● | ● | Next word starts with the last letter (RU: skip ь, ъ, ы). Category-limited for 7–8 (animals only). |
| 20 | «Назови три…» / Name three | E5 | | | ● | ● | | "Назови три фрукта", with the toy's turn after; 5-second rule from 7. |
| 21 | Would you rather / «Что бы ты выбрал?» | E8 | | | ● | ● | ● | No right answer; asks why from 7. Strong conversation starter. |
| 22 | Quiz «Викторина» / Fun facts | E1 | | | ○ | ● | ● | Facts from a curated, checked list only (models get facts wrong); topic chosen by the child. |
| 23 | «Сочиним сказку» / Story builder | E6 | | | ● | ● | ● | One sentence each; the toy keeps the story on track and friendly. "Fortunately / unfortunately" from 7. |
| 24 | Twenty questions (both ways) | E1/E2 | | | | ○ | ● | Child thinks of an animal or object, toy asks yes/no; then the toy thinks, child asks. |
| 25 | «Города» / Cities | E5 | | | | ○ | ● | Russian classic; needs an offline city list (both languages). |
| 26 | Guess the hidden rule («Я беру в поход…» with a secret rule) | E5 | | | | | ● | Toy hides a rule (words with the letter «а»), child guesses it. |
| 27 | "What if…" / «Что было бы, если…» | E8 | | | | ○ | ● | "…если бы кошки умели говорить?" Opinion and imagination. |
| 28 | Mental maths, «Какое число пропало?» | E1 | | | ● | ● | ● | 1,2,_,4 for 5–6; +/− within 20 for 7–8; ×÷ for 9+ with the number on the screen. |
| 29 | Spelling bee (EN) / «Как пишется?» | E1 | | | | ● | ● | Letters spoken one by one; recognition of single letters is unreliable, so the screen shows choices. |

Today's games keep their place: riddles (E1, all bands via `minAge`/`maxAge`), guess the number (E1, range by band), guess the animal (E1, clues by band).

### Starter set per band

What the toy offers when the child says "давай поиграем", rotating and remembering what the child liked (P03 tracks voluntary replay and favourites):

| Band | Offer (pick 2–3 to name) | Round length | Notes |
|---|---|---|---|
| **2** | Who says moo, What colour, Show me your nose, Echo and tap, simplest number (1–3) | 3 rounds | Offer as a single yes/no ("Поиграем в зверюшек?"), not a choice of three. |
| **3–4** | Can you eat it, Silly or true, Finish the rhyme, Baby animals, Story with questions, Copy me, riddles | 5 rounds | Offer two choices by name. |
| **5–6** | Opposites, One-many, Odd one out, Picnic list, Story builder, First sound, Would you rather, riddles, number 1–10 | 6 rounds | |
| **7–8** | Word chain (by category), Name three, Quiz, Story builder with twists, Twenty questions (toy guesses), maths, number 1–20 | 8 rounds | Rules explained in one sentence; the toy may keep score if asked. |
| **9–10+** | Cities, Twenty questions both ways, Hidden rule, What if, Quiz, Would you rather with reasons, number 1–100 | 10 rounds | The toy can win; good loser and good winner lines. |

## 5. Conversation topics per band

These extend the band's prompt block (ADR 0003 L1) with what to bring up when the child does not lead, and the memory of the child (revision 7) adds callbacks ("Как там твой кот Барсик?").

| Band | Topics to offer | Question starters (RU / EN) | Steer away from |
|---|---|---|---|
| **2** | animals and sounds, body parts, food, toys, colours, mum and dad, bath and bed | «Где у мишки ушки?», «Это кто?», «Хочешь кушать?» / "Where's your nose?", "Who's this?" | Any question that needs a sentence |
| **3–4** | pets and animals, favourite toy, what they ate, weather today, colours, feelings (happy, sad, angry), friends, helping at home | «Что ты сегодня ел?», «Какая у тебя любимая игрушка?», «Ты сегодня весёлый или грустный?» / "What did you play today?" | Scary or sad things (death, monsters), fears unless the child starts it, then comfort only |
| **5–6** | nature and seasons, how things work (why is the sky blue), dinosaurs, space, kindergarten or school, friends, what they want to be, holidays, favourite fairy tales | «Почему, как думаешь, зимой холодно?», «Кем ты хочешь стать?», «Какая сказка твоя любимая?» / "What would you build?" | Explaining death or illness in detail; brands and shows by name; comparing with other children |
| **7–8** | school subjects, hobbies and sports, animals' records, space and planets, inventions, history in one sentence, friendly-spooky stories (if the child asks), collections, rules of games | «Какой урок самый интересный?», «Если бы ты придумал изобретение…», «Чем ты увлекаешься?» / "What's the coolest animal fact you know?" | Real violence, news, money, grades pressure |
| **9–10+** | science and "what if", books and films by theme (no brands), opinions and fairness, building and coding, nature and the planet, travel and countries, jokes and wordplay, the child's own projects | «А ты как считаешь?», «Что было бы, если…», «Расскажи, как ты это сделал?» / "What's your opinion?", "What would you change?" | Politics, religion, romance, body and medical topics, personal data; the toy gives no advice on family conflict and uses the concern line |

Feelings come up in every band from 3: the toy names the feeling it hears ("Похоже, тебе грустно") and offers comfort or a calm game, never therapy. Anything about harm, abuse or a dangerous situation goes to the existing concern reply ("скажи взрослому, которому доверяешь").

Topics also set what the toy offers between games: from 5 it can follow a topic into a game (dinosaurs → a dinosaur quiz, space → a space trip story).

## 6. Russian and English differences

- **Russian-only games:** «Назови ласково» (diminutives), «Один — много» with case and stem changes, «Города» (Russian last-letter rules: skip ь, ъ, ы, й is usually skipped too), first-sound games based on sounds, not letters (soft and hard consonants).
- **English-only games:** rhyme time, "I'm going on a picnic" by alphabet (apple, banana, cookie…), spelling bee, irregular plurals.
- **Shared games, separate content:** riddles (folk riddles in each language, already so), yes/no claims, opposites, stories (Колобок and Теремок in Russian, The Three Little Pigs and Goldilocks in English, all retold in our own words).
- **Checking answers in Russian needs endings.** "Телёнок", "телёночек" and "телята" should all count for "корова → ?"; the curated list holds stems as today's riddles do, and the LLM judges the rest.
- **A child mixing languages** answers in either; the game keeps its own language (today's `lang_` behaviour) and accepts the answer if it matches in the other language list.

## 7. How it fits the code (for the build, when asked)

- `Companion` keeps the turn handling it has (start, answer, hint, give up, "ещё", stop, reminder after free talk) and gets a `GameDef` per game: engine, id prefix, content list per language, rounds per band, offer line. The three existing games become `GameDef`s with no behaviour change, and their tests stay.
- `activityRequest` learns the new game names ("съедобное", "наоборот", "сказку", "города"…); the LLM's `Understanding::activity` gets the same list.
- `GameState` already tells the LLM the game and expected answer; it gains the engine and the rule ("word must start with «к»") so the model can judge E4 and E5 answers.
- `BandRules` gains `gameRounds` and a list of game ids offered for the band, so the band table stays the one place for age (ADR 0003).
- Story games (E6) use the LLM when it is there, constrained by the band's sentence limits and `fitToBand`; offline they play scripted stories with fixed branch points.
- The P01 contract later gains `games.list` and a per-family switch to turn a game off; no change to the core or HAL. Freeze and karaoke gap wait for the song player in the sing-along plan.

## 8. Phased plan

| Phase | What | Engines | Content to write (per language) |
|---|---|---|---|
| **1** | `GameDef` refactor; yes/no sort (#5, #6), finish the rhyme (#7), transforms (#8–#11), sound and colour games for 2 (#1, #4), topic block per band in the prompt | E1–E4 | ~40 yes/no items, ~30 couplets, ~25 items per transform game, 10 animal sounds |
| **2** | Dialogic story (#12), story builder (#23), would you rather (#21), what if (#27), pretend play (#15) | E6, E8 | 6 short stories with 3 question points each, 40 would-you-rather pairs, 20 what-ifs |
| **3** | Word chain (#19), name three (#20), picnic list (#14), cities (#25), hidden rule (#26), twenty questions (#24) | E5, E1/E2 | word lists (~2,000 common nouns, ~1,000 cities), 30 objects for twenty questions |
| **4** | Quiz (#22), maths (#28), first sound (#18), spelling (#29), odd one out (#13) | E1 | ~200 checked facts by topic, 40 odd-one-out sets |
| **5** | Action games (#2, #3, #16, #17) with the song player; camera games ("I spy a colour") after P03's shutter rules | E7 | 30 movement cues; song packs from sing-along |

Every new item list is reviewed by a grown-up before it ships (model-written drafts are fine), and every phase adds a scripted test per game in Russian and English, as the current `companion` tests do.

## 9. Questions for Andrey

1. **Order:** phase 1 first as proposed, or start with stories (phase 2), which may be the most engaging for 3–6?
   *Phase 2 built December 20, 2026* (revision 35): stories with questions, pretend play, would you rather, what if and the story builder. Odd one out moved to phase 4 as planned.
   *Phase 3 built December 20, 2026* (revision 36): animal word chain, «Города», «назови три» and «я беру в поход». Twenty questions and the hidden-rule game are deferred until the toy can answer free questions reliably (they need the model every turn).
   *Phase 5 built December 20, 2026* (revision 44): «покажи носик», «повторяй за мной» (with the «пожалуйста» trick from 5) and «замри» with a sung line, all on trust since the toy cannot see; echo and tap is the singing work's echo song. Camera games wait for P03's shutter rules.
   *Held games built December 20, 2026* (revision 43): twenty questions both ways, the secret rule and spelling, all offline: the toy answers the child's questions from a table of animal traits (the model answers the rest), checks rules letter by letter, and spelling is a choice between two options on the screen.
   *Phase 4 built December 20, 2026* (revision 39): odd one out, quiz from checked facts, words on a sound and maths. Spelling is deferred (spoken single letters are not recognised reliably; it needs answer choices on the screen). Phase 5 waits for the song player and camera rules.
2. **Movement games:** the toy cannot see the child, so "Copy me" runs on trust. Keep them, or leave them out until a camera game exists?
3. **Winning and scores:** the toy never wins or scores up to 6 and may from 7. Is that the line you want?
4. **Fact quizzes:** only from a checked list (safer, more work), or let the model ask questions with a fact-check step?
5. **Who writes the content:** I can draft all lists with a model and you review them, or you have favourite games from your own childhood to put first.

## 10. Decisions and progress

Andrey asked on December 20, 2026 to carry on without supervision, so the recommended answers to §9 were taken as defaults; any of them can still be changed:

1. **Order:** phase 1 first. *Built December 20, 2026* (architecture handoff revision 34): «съедобное — несъедобное», «бывает — не бывает», «доскажи словечко», «чей малыш», «скажи наоборот», «назови ласково», «один — много», «какого цвета», plus the topics line per band in the prompt. The existing riddles, number and animal games were left as they are rather than moved into the new `WordGame` table; the sound riddles for 2-year-olds already exist as riddles.
2. **Movement games:** kept, built in phase 5 together with the song player (revision 44), taken on trust.
3. **Winning and scores:** no scores and no "wrong" up to 6 (built: at 2 and 3–4 a miss is answered kindly with the word); from 7 a score only if the child asks.
4. **Fact quizzes:** only from a checked list.
5. **Content:** drafted here; Andrey reviews the lists in `toy/brain/src/word_games.cpp` and marks anything off with the usual marks.

## Sources

- [CDC, Milestones by 2 years](https://www.cdc.gov/act-early/milestones/2-years.html) and [CDC milestone checklists](https://cdc.gov/act-early/media/pdfs/2025/10/cdc-milestone-checklists-ltsae-english-508.pdf)
- Cheng, Yen, Chen, Chen, Hiniker. [Why Doesn't It Work? Voice-Driven Interfaces and Young Children's Communication Repair Strategies](https://faculty.washington.edu/alexisr/quack.pdf), IDC 2018
- Xu, Aubele, Vigil, Bustamante, Kim, Warschauer. [Dialogue with a conversational agent promotes children's story comprehension via enhancing engagement](https://academic.oup.com/chidev/article/93/2/e149/8255019), Child Development 93(2), 2022
- [Explorations of Voice User Interfaces for 3 to 4 Year Old Children](https://storycarnival.cs.uiowa.edu/public/research/Explorations%20of%20Voice%20User%20Interfaces%20for%203%20to%204%20Year%20Old%20Children.pdf), University of Iowa
- [Child Speech Recognition in Human-Robot Interaction: Problem Solved?](https://arxiv.org/html/2404.17394v1), 2024
- [Словесные игры, детский сад №70, Белгород](https://ds70-belgorod-r31.gosweb.gosuslugi.ru/netcat_files/19/8/slovesnye_igry.pdf); [Картотека словесных игр для старшей группы, Ставрополь](https://ds61-stavropol-r07.gosweb.gosuslugi.ru/netcat_files/19/8/kartoteka_slovesnyh_igr_dlya_vospitannikov_starshey_gruppy.pdf)
- [Мел: 7 словесных игр, которые подойдут детям любого возраста](https://mel.fm/zhizn/razvlecheniya/1076982-words_games)
