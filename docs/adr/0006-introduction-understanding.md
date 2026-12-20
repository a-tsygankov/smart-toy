# ADR 0006 · Making the introduction understand loose wording

- **Status:** Accepted (December 20, 2026): the owner chose option A, rules first with the LLM only when they are unsure. Built the same day (see Outcome).
- **Deciders:** project owner
- **Related:** [ADR 0003 age bands](0003-age-adaptation-and-feedback.md), [architecture handoff §10 revisions 6 and 27](../handoffs/architecture.md), `toy/brain/src/nlu.cpp`, `toy/brain/src/introduction.cpp`, `toy/brain/include/toy/brain/llm.hpp`, `toy/brain/include/toy/brain/understanding.hpp`

## Context

The owner finds the introduction (name, toy's name, age, colour, animal) too strict and easily thrown by unusual sentences, and asks to use an external large LLM (Gemini for now, later possibly a smaller local model) when the child's reply is not clear.

What exists today:

- **Rules** (`nlu.cpp`): word lists and lead-in phrases ("меня зовут", "I'm", "назову тебя", "мне", colour stems, number words). Revision 27 added name owners.
- **An LLM already**, but always-on: when keys are present, `LocalBrainLink` asks `LlmChain` (Groq → Cloudflare → OpenRouter → Gemini, OpenAI-compatible APIs, 6 s budget) about **every** turn before the scenario answers; its facts win and the rules fill gaps. With no keys, no network, a timeout, or on the board without the laptop, every turn goes through the rules alone.
- **`Understander`** (`understanding.hpp`) is already the seam for swapping the model: anything that turns `(DialogueContext, words)` into an `Understanding` can stand in for `LlmChain`.

So "use the LLM when it is not clear" is half there: the LLM exists, but there is no notion of *clear*. The rules never say "I am not sure"; they either find something or nothing.

## Findings: 110 loose answers through the offline rules

A probe fed 110 answers a child might plausibly give (Russian and English, every step) to the scenario with no LLM. About **30 were wrong and stored or offered as fact**, and about **20 good answers were refused** with a re-ask. The first kind is the worse one: a confident wrong answer would also slip past any "only ask the LLM when unclear" gate.

### Wrong answers taken as fact

| Step | Child says | Toy did |
|---|---|---|
| name | не скажу | "Тебя зовут Скажу?" |
| name | я девочка Маша | "Тебя зовут Девочка?" |
| name | Ну зовут меня короче Маша | "Тебя зовут Короче?" |
| name | Меня Машей зовут | "Тебя зовут Машей?" (case form kept) |
| name | I'm five / I'm not telling | "Your name is Five?" / "…Telling?" |
| name | Sam's my name | "Your name is Sam'S?" |
| confirm | нет, я сказала Даша | "Тебя зовут Сказала?" |
| confirm | почти, Маруся / kind of, Sammy / nuh uh, Pam | "Тебя зовут Почти?" / "Kind?" / "Nuh?" |
| confirm | молодец / правильно-правильно | taken as a new name |
| confirm | ты угадал | child confirmed, and the toy offered to be called "Угадал" |
| toy name | будешь Пушистиком | "Меня зовут Пушистиком" |
| toy name | your name should be Max | "So my name is Should Be Max" |
| toy confirm | ага, пусть так | "Меня зовут Пусть?" |
| age | у меня два брата и мне пять | age 2 |
| age | I'll be six in May | 6 (should be 5) |
| colour | не красный, а синий | red |
| animal | не знаю / I don't know | favourite animal "не знаю" |
| animal | у меня дома есть собака Шарик | "у меня дома есть" |
| animal | ну наверное лиса, а может волк | "лиса а может волк" |
| animal | а у тебя какое? / what's yours? | stored the question as the animal |
| animal | я хочу в туалет | stored as the animal, toy says "Здорово!" |

### Good answers refused

| Step | Child says | Toy did |
|---|---|---|
| name | I am called Sam | "Sorry?" |
| name | а тебя как зовут? / Кто ты? | "Как-как?" instead of answering, then asking again |
| toy name | хм, может быть Барсик / hmm maybe Fluffy / you can be Bunny | "Придумай мне любое имя!" |
| toy name | как мою кошку, Мурка | re-asked |
| toy name | не знаю, придумай сам | re-asked; the toy cannot suggest a name |
| age | я во втором классе / I'm in first grade / в среднюю группу хожу | "Скажи цифру" |
| age | а тебе сколько? | "Скажи цифру" |
| colour | как небо / the colour of grass / радужный / rainbow / малиновый / magenta / серебряный / все цвета | "Такой цвет я пока не знаю" |

Handled well already: "Я Маша", "Маша я", "Меня Маша зовут", "Зовут меня Маша", "А я Маша, а ты кто?", "uh my name's um Sam", "People call me Sammy", "ну да", "угу", "you got it", "не, Даша", "no it's Pam", "я тебя назову Мурзик", "давай Зайка", "Пусть ты будешь Лунтик", "пять с половиной", "у меня день рождения был, теперь семь", "I just turned seven", "розовенький", "sparkly pink", "um, I like, um, horses".

### Why

1. **No certainty.** Each parser returns a value or nothing. A bare leftover word ("скажу", "почти") looks the same as "меня зовут Маша", so the scenario cannot tell when to doubt it.
2. **"Anything left over is the answer."** Names and the animal take whatever words remain after fillers; there is no check that the leftover looks like a name or an animal, and no list of non-answers ("не знаю", questions back, needs like the toilet).
3. **No negation or choice.** "не красный, а синий", "лиса, а может волк", "два брата и мне пять": the first match wins.
4. **Russian word forms.** Names after "будешь", "зовут меня …ей" come in the instrumental case and are kept as said.
5. **Questions back to the toy** are treated as failed answers, so the child is told "Как-как?" when they asked something reasonable.
6. **The LLM never sees doubt either.** When online, the model already decides; it does well on all of the above (see the journal for "это я короче маша", "такой как небо"), but it is asked about every turn, which costs 0.5 to 0.8 s and a free-tier request even for "да", and the toy is a different, much weaker toy the moment the network or quota is gone.

## Options

### A. Rules first with a certainty, the LLM only when the rules are unsure (recommended)

Every intro parser returns a value **and** a certainty:

- **Sure**: a lead-in phrase plus a plausible word ("меня зовут Маша", "мне пять", "синий"), a yes/no word alone, a digit age. The scenario acts on it at once, no model call.
- **Guess**: a bare leftover word, two candidates, a negation, a case ending, a number not next to "лет / мне / years / I'm", a word not in the name or animal checks. The LLM is asked.
- **None**: nothing found, a question back to the toy, a non-answer ("не знаю"). The LLM is asked.

When the LLM answers, its facts are validated as today and used. When it cannot answer (offline, timeout, quota), a Guess is never stored silently: names already have a confirm step, which stays the safety net; for age, colour and animal the toy asks one short clarifying question ("Лиса или волк?", "Тебе пять?") or moves on, as the three-miss rule does now. After the introduction (free talk, games) the LLM keeps being asked every turn as now, because there it writes the reply.

Interface: no new seam is needed. `Understander` stays the contract; the scenario gains a `needsHelp(text)` check (or the parsers' certainty is exposed through `IntroductionScenario`), and `LocalBrainLink::heard` calls the understander only when the step is `done` or the rules say Guess/None. A smaller local model later is one more `ProviderConfig` in `LlmChain` (llama.cpp's `llama-server` and Ollama both speak the same OpenAI-compatible chat API), or a separate `Understander` if it needs a different prompt; the gate does not change.

- **+** What the owner asked for: the big model is used where it helps, the rules handle the easy 70 to 80 % of intro turns.
- **+** Faster and cheaper: a clear "да" or "пять" answers instantly; Gemini's free daily quota lasts longer, and a small local model only gets the hard turns.
- **+** Offline gets safer, not just stricter: a doubt becomes a question, not a stored "не знаю".
- **+** The certainty rules are testable without a network, and the 110-answer probe becomes a regression table.
- **−** Clear intro turns lose the model's warm one-line reaction ("Пять! Ты уже большая!"); the script's own lines are used there. Can be softened with a few more script variants per step.
- **−** One more thing to tune: a phrase wrongly marked Sure skips the model. The probe table guards it.

### B. Keep the LLM on every turn, just fix the rules

Leave the flow as it is and fix the parsers for the cases above (stop-word lists, negation, "не знаю", case endings, school grade to age, more colour words).

- **+** Smallest change; online behaviour unchanged.
- **+** Fixing the rules is needed under every option anyway.
- **−** Not what was asked: every turn still waits for the model, and the rules still never ask for help when unsure.
- **−** A small local model later would be asked about every turn, which is where it is weakest and slowest.

### C. LLM only for the introduction, rules as a last resort

Drop most of the rule parsing and let the model handle every intro answer.

- **+** Simplest code.
- **−** The board without the laptop, or no quota, gives a toy that understands almost nothing.
- **−** Every turn pays the latency and quota cost.

## Recommendation

Option A, together with the rule fixes from B, in three small steps:

1. **Rule fixes** (offline only, no flow change): non-answers and question-backs per step; stop words that can never be a name ("скажу", "короче", "почти", "сказала", "девочка", "молодец", "угадал", "telling", number words, "kind", "nuh"); "'s" stripped; Russian instrumental to nominative for names after "будешь" / "зовут"; negation and "или / а может" for colour and animal; age only next to "лет / мне / years / I'm / turned", "will be / скоро" one less, school grade or kindergarten group as a Guess; more colour words ("как небо", "трава", "малиновый", "magenta", "rainbow" kept as a known special answer); toy-name phrases "может быть", "maybe", "you can be", "как …, X"; a toy that can suggest its own name when asked "придумай сам".
2. **Certainty and the gate**: parsers return Sure/Guess/None, the bridge asks the LLM only for Guess/None in the intro, and offline Guesses become one clarifying question.
3. **Prompt**: ask the model for names in their base form ("Машей" → "Маша") and to say `unclear` with a short clarifying question rather than guess, so the gate's hardest turns get a good answer.

Then measure with the probe table: wrong-and-stored should drop to zero offline, refused-but-good should go down, and the share of intro turns that call the model should be about one in four.

## Open questions for the owner

- Is losing the LLM's reaction on clear intro turns acceptable (option A's main cost)?
- Should a child's refusal ("не скажу") be respected (skip the name, call them "друг") or gently asked again later?
- When the toy offers its own name ("придумай сам"), should it pick from a list or let the LLM invent one?

## Outcome

The owner chose option A on December 20, 2026. Built:

- **Certainty.** `toy::brain::Certainty` (None, Guess, Sure) and `IntroductionScenario::certainty(text)`. Sure needs a value found by the rules *and* every word explained by it, its lead-in phrase, fillers or yes/no (`explainedBy`), at most seven words, no question back, non-answer or need, and a name kept as said. `ageCertainty`, `colourCertainty` and `animalCertainty` do the same for the other steps.
- **The gate.** `IntroductionScenario::wantsUnderstanding(text)` is true after the introduction, and during it only when the certainty is not Sure. `LocalBrainLink::heard` asks the `Understander` only then, and logs `llm: (not asked: the rules are sure)` otherwise. The desktop simulator, the web build and the device mode all go through it.
- **Rule fixes.** The words around a name are never names ("скажу", "короче", "сказала", "почти", "девочка", "мама", "молодец", "угадал", "пусть", "telling", "kind of", number words, "правильно-правильно"), and leading ones are dropped ("я девочка Маша" → Маша, "your name should be Max" → Max). "'s" is stripped. `nominative()` returns instrumental names to the base form ("Машей", "Пушистиком", "Сергеем", "Таней", "Зайкой"). There are more toy-name phrases ("you can be", "может быть", "maybe"), "угадал" and "молодец" count as yes, and "nuh uh" as no. For age, a number next to "мне / лет / years / I'm" wins, and "буду / will be" counts one less. For colour, a colour after "не / not" is skipped, things stand in for colours ("небо", "трава", "grass", "sun"), and there are more colour words ("малиновый", "серебряный", "magenta"). `parseAnimal` refuses non-answers, questions back and needs, takes the animal of a pet ("собака Шарик" → собака, "a cat named Tom" → cat) and the first of a choice ("лиса, а может волк" → лиса).
- **Offline answers for asides.** A question back gets a short answer and the question again. "Не скажу" gets "Это секрет? Ничего!…" and is asked again, so the three-miss rule still applies (open question 2: asked again, not skipped). A need ("хочу в туалет") gets "Конечно, беги!". "Придумай сам" makes the toy offer a name from a built-in list (Бублик, Пушок, Тоша, Кнопка, Плюша / Buddy, Fluffy, Button, Pip, Bubble) for the child to confirm (open question 3: a list, so it works offline). A rainbow is asked to pick one colour.
- **Prompt.** Names in their base form, no surnames or "девочка", and a refusal, "не знаю", a question back or a need is not a fact.
- **Open question 1** (the model's reaction on clear turns) is settled by the choice: clear intro turns use the script's lines.

Tested: the new `loose wording (ADR 0006)` group in `brain_tests` (48 cases from the probe, each checking what the toy kept and the certainty, plus the rule pieces and the gate), and the link tests in `llm_tests` (the model asked for a guess, not for a plain "yes", and the rules carry on when it is down). All 25 ctest suites pass on Linux. Not yet measured: the share of real intro turns that call the model, on the hosted simulator or the PC.
