# ADR 0021: Maths homework help that gives hints first

Status: Accepted (Andrey asked on December 24, 2026 to go on without supervision; this is the second step in the review of the proposal, and the defaults below were picked by the building session and can be changed)

## Context

The [Learning Companion proposal](../design/learning-companion.md) describes a tutor with a ladder of hints. "Помоги с домашкой" started the sums game with sums of the toy's own, and "сколько будет семь на четыре?" was answered by whatever model was connected, with nothing to check it.

## Options

| Option | For | Against |
|---|---|---|
| **A. The toy's own code reads the sum, works it out and gives the hints** | right every time, works offline and in both simulators | only sums, only the wordings it knows |
| B. A language model as the tutor | any subject, any wording | models get sums wrong and give the answer away; needs a connection |
| C. Wait for the house server and its curriculum | follows the proposal | nothing for a child for a long time |

## Decision

Option A, from the 7–8 band up. Younger children who ask get the sums game, as before.

- **What it can do.** One step at a time: add, take away, multiply, divide (with a remainder), whole numbers up to 1000 and fractions with parts up to twelfths. Spoken ("семью восемь", "из двенадцати вычесть пять") or as recognition writes it ("7 × 4 = 28", "3/4").
- **What it says it cannot do:** other subjects, decimals, several steps at once. For a problem told in words it asks which sum it makes, because finding that is the exercise.
- **Heard is said back.** "Слышу: 7 умножить на 4." There is no separate "is that right?" turn. Another sum, or "не так", replaces it, and nothing is noted.
- **A try first, then a ladder**: what to do ("Это 4 раза по 7"), a similar sum worked out, everything but the last step ("3 раза по 7 будет 21. Прибавь ещё 7"), and then the answer. After the answer comes a similar sum for the child, and it is checked too. "Скажи ответ" gets one hint, and the answer the second time.
- **Checking.** "Проверь: семь на восемь пятьдесят шесть", and steps on the way ("47 плюс 30 будет 77") are checked. An equal fraction counts, with a word about the simpler one.
- **Just asked.** "Сколько будет семь на восемь?" outside homework is answered at once, by code. A model's own words are kept only if they hold the right number.
- **A grown-up can switch answers off** in the parent app. Then the toy only gives hints, also to a sum asked in passing, and suggests showing the hard one to a grown-up. "Start over" does not switch it back.
- **Results** join the counts of [ADR 0018](0018-maths-practice-that-remembers.md), and a hard sum comes back in the sums game, if it can be done in the head (up to 100, and the tables). Dividing is a new kind there. Sums left without an answer are not noted, or the game would tell it the next day.
- **No hurry.** The toy waits 20 seconds, says so once, and keeps the sum. A break is offered after every six. No praise for speed, no score.
- **Models** are told the question but not the answer, and may only chat in between. Their words are dropped when they hold a number.

Stored: `homework=hints` in `brain.profile` when answers are off, `sum=28:4|…` and `maths=2026-12|:|…` for dividing, and `work=`, `work_own=` in the saved talk. All of it is in the exported toy file ([ADR 0019](0019-the-toy-as-a-file.md)), and its format stays version 1. An older toy drops these lines.

## Consequences

- A sum said in a way the code does not know is asked for again, and a child may have to say it more simply.
- The ladder is the same for every child. Whether children learn from it is not shown; the tests cover the arithmetic and the rules.
- Missing numbers ("5 плюс сколько будет 12"), comparing, units and time are the obvious next kinds.
- Next in the review: simple reminders.
