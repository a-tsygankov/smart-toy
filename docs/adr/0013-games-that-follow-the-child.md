# ADR 0013: Games that follow the child

Status: Accepted (asked for by Andrey, December 23, 2026; built with the defaults below)

## Context

A reviewer told the toy "моя очередь, давай я тебе загадаю" and got another riddle from the toy, twice ([report of December 23](../feedback-reports/2026-12-23.md), #4). The model had understood; the keyword rules overruled it. Andrey asked for a game where the child asks the riddle, and added: "I think you must be more flexible in games."

The riddle was one case of a general habit. Each game knew only answers to its own question. "Я расскажу шутку" got a joke from the toy, "другую загадку" counted as a wrong guess, "давай другую игру" was ignored, "не хочу загадки" started a riddle, and a question in the middle of a game got a hint.

## Options

| Option | For | Against |
|---|---|---|
| A. One more game, "the child asks a riddle" | small | the next off-script line fails the same way in every other game |
| B. The LLM runs the games | follows anything | no games offline, free quotas used up, no control over what a wrong answer sounds like |
| **C. One layer of wishes above all games, plus one mode where the child leads** | works in every game, offline too; the model adds to it | the rules know only phrases written down for them; the rest needs a model |

## Decision

Option C.

- **Wishes come first.** Before a game reads the child's words as an answer, `gameWish` looks for a wish about the game itself: lead ("моя очередь", "я загадаю"), hand back ("теперь ты"), another item, a different game, harder, easier, a hint, a rule of the child's own. The model can name the same wishes in a new field, `wish`; the words win when both speak. A right answer always stays an answer.
- **The child leads.** One mode, seven kinds: a riddle, a number to guess, a question of the word game being played, a joke, a story, a song, and telling the toy what to do. "Моя очередь" turns round whatever is being played. "Я загадаю животное" is the twenty questions that already existed.
- **Guessing honestly.** The toy guesses riddles it has in its own list, answers questions of its own word games, does sums and halves the range for a number. With a model it gets up to three guesses and uses hints ("нет, оно зелёное"). With no idea it says "Ой, не знаю! Какой ответ?" and enjoys the answer. It never says the child's riddle is wrong.
- **Words inside a story are not commands.** While the child tells or asks, only a short, plain request changes the game.
- **Harder and easier** move the games one age band up or down until the child's own band changes. They do not change how the toy talks in free talk or the topics to avoid.
- **The child's own rules.** A range for the number game works everywhere. Any other rule needs a model, which plays along in its reactions; without one the toy says it cannot play like that yet and goes on.
- **Not knowing is said aloud.** A question no rule can answer gets "Хороший вопрос! Я не знаю" and then the game's question again, instead of a hint or "Ага!". The toy also says that it cannot move.

## Consequences

- A new game gets role swaps, "another", "something else", harder and easier without its own code. A hint needs a line in `followWish` if the game has no clues.
- New phrases go into `gameWish` with a row in the table of `leads_tests.cpp`, which also lists phrases that must not count.
- The prompt grows by roughly 600 tokens per turn (an estimate from its length).
- A made-up rule changes only what the toy says. It cannot change how a game counts or ends.
- The toy cannot check that a child's answer is true ("нет, это огурец"), and does not try.
