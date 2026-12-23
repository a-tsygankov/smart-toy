# ADR 0012: Talk that fits the moment, in more than one wording

Status: Accepted (asked for by Andrey, December 22, 2026; built with the defaults below)

## Context

Andrey asked that every scenario (introduction, setup, hello and wake-up, "let's play", confirmations) fits its context, comes in alternative wordings, both written ahead and generated from the context, and takes different forms of answers, including two names at once: «Меня зовут Андрей, а тебя - Киса».

Before this record the toy had one fixed text per situation. It greeted a child the same way at 8 in the morning and 10 at night, asked each name in its own turn, and in an offer understood little beyond yes, no and a game's name.

## Options for the wording

| Option | For | Against |
|---|---|---|
| A. The LLM writes each line when it is needed | most variety | a wait before every line, free quotas gone in an hour, nothing offline, nothing a grown-up can review |
| B. Only lines written by hand | instant, offline, reviewable | never about this child's own day |
| **C. Hand-written wordings, plus a small stock of lines the LLM writes ahead** | instant and offline like B, personal like A | the stock has to be checked, stored and used up |

## Decision

Option C.

- **A book of wordings.** `Wording` (`toy/brain/wording.hpp`) holds each scripted line under an id with several wordings, written separately in Russian and English. A wording does not come back until the others were used. The youngest bands get the short ones. A wording a grown-up marked is not used while another is left. Lines that say "squeeze my paw" are only for squeeze-to-talk; without a squeeze they have their own wordings.
- **The moment.** The host gives the local time. The profile keeps when the child last spoke (`last_talk`, to within five minutes). Greeting: morning asks about the night, evening about the day, late evening offers a lullaby, a birthday its song; back within half an hour gets a short "you're back"; after three days, "it has been a while". The LLM gets the same moment as `now`.
- **Small talk.** A greeting may ask one question. The answer gets a reaction (the model's, or one of three offline: good, bad, other), then the offer to play. Silence goes straight to the offer.
- **Lines written ahead.** While the child listens to a reply, a background request asks the first ready online provider for a few lines for this child: greetings, a question about something remembered, praise. At most one request in eight turns, never during a game, never from a local model. Each line passes the filter for model replies and the checks for age band, topics to avoid, grown-ups' marks and gendered Russian words. Lines are kept in the profile (24 at most), said once, dropped after 14 days or when the name changes.
- **Things said at any time.** `talkAct` recognises "что?", "подожди", "привет", "пока", "спокойной ночи", "спасибо", "как дела?", "я тебя люблю", "как тебя зовут?" and "как меня зовут?" when they are the whole utterance. In the introduction they do not count as a miss. "Что?" repeats the last question; the introduction asks it in other words.
- **Both names in one question.** When both were said, one question confirms both. A corrected name is put into the same question; a plain "no" asks for them one at a time. An age said along with the name is kept and not asked again.
- **Looser choices.** "Сам выбери", "не знаю", "может быть" let the toy pick; "потом" is a kind no. After a second miss a question explains what kind of answer it needs.
- **Repeatable tests.** Without a seed each line keeps its plain wording and nothing is written ahead. The simulator has `--seed` and `--now` for headless runs.

## Consequences

- New lines go into the book, not into the scenario. A test checks that every line has at least two wordings per language, no unknown slots, and no gendered Russian words.
- A saved profile gains `last_talk` and `fresh` lines. The parent app keeps lines it does not know.
- The provider that writes lines sees what a normal turn already sends (names, age, favourites, memories without worries), not the child's latest words.
- The Russian and English wordings were written by Claude and need a native read by Andrey. A mark on a line takes that wording out.
- The rules of the games themselves (riddles, clues, "higher", "lower") keep their single wording for now.
