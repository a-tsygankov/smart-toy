# ADR 0018: Maths practice that remembers

Status: Accepted (Andrey chose "Maths practice that remembers" on December 24, 2026; the defaults below were picked by the building session and can be changed)

## Context

The [Learning Companion proposal](../design/learning-companion.md) describes learning, homework help and a planner. It builds on the toy-to-house protocol and the house server (P01, P02), which do not exist yet. The toy already has a sums game, but it forgot every result, and it read the child's answers with the function that understands an age: "сто двадцать" was 100, "двести" was nothing, "семь... нет, восемь" was 7.

## Options

| Option | For | Against |
|---|---|---|
| **A. Practice in the toy's brain first** | works offline and in both simulators now; the smallest step that delivers the idea | one toy only, one child per toy |
| B. Simple reminders first | useful to parents every day | works only while the toy is on |
| C. The house server first | follows the proposal, needed for several toys | nothing new for a child for the longest time |

## Decision

Option A, for the sums game only.

- **What is noted.** From the 7–8 band up, each finished sum counts as *alone* (right at the first try), *helped* (right after a hint or a second try) or *told* (the toy said the answer). Stopping or skipping notes nothing. Younger children play as before and nothing is noted.
- **Coming back.** A sum that was not done alone returns after 1, 3, 7, 14 and 30 days. Done alone each time, it is learnt and dropped. A slip starts again from tomorrow. 7 × 4 and 4 × 7 are one sum. At most every other sum in a go is an old one, and none after the child asked for easier.
- **Mishearing is not a mistake.** Only a number counts: an unclear answer, a fraction or "семь или восемь" is asked again, and a model's word that it was right is not enough. After a first wrong answer the toy says back what it heard ("82? Чуть меньше!"), and "я же сказал 28" then counts as alone.
- **Hints show the next step**, not "count on your fingers" for 47 + 38: "Сначала прибавь 30, а потом 8", "7 умножить на 3 будет 21. Прибавь ещё 7".
- **Getting harder.** After 20 small sums alone, and four of five right, the 7–8 band also gets sums below 100 and the tables of 2, 3, 5 and 10. The 9–10 band already has both.
- **No pressure.** No streaks, scores or reminders to practise. When a hard sum waits, the greeting names sums among the games it offers, nothing more.
- **Grown-ups** see the counts by month and the waiting sums in the parent app, remove one sum or everything, and can switch the notes off. "Start over" does not switch them back on.
- **Kept 12 months**, then dropped by the toy when it starts.
- **Not sent to models.** Results never leave the profile. As before, a model is sent the sum being asked and the last four exchanges, which can include a line such as "А раньше было трудно".

Lines in `brain.profile`: `sum=7x4|<repeats done>|<comes back>|<last asked>`, `maths=2026-12|x|<alone>|<helped>|<told>`, and `practice=0` when off. An older toy ignores them, and drops them at its next save.

## Consequences

- The toy cannot tell who is answering. A brother or sister's answers count as the child's, and the parent app says so.
- Speech recognition gives no confidence here, so a number heard wrongly twice still counts as told. The cost is one extra repeat.
- The desktop simulator notes and repeats sums but has no parent app, so results are seen and deleted only on the hosted page.
- Nothing shows yet that children learn more. The tests cover the rules, not learning.
- Fixed gaps are the baseline the proposal asks for; an adaptive scheduler such as FSRS would have to beat them.
- Next in the review of the proposal: maths homework help from age 7 (built, [ADR 0021](0021-maths-homework-help.md)), then simple reminders.
