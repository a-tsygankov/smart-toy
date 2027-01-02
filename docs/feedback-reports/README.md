# Feedback reports from the hosted simulator

Reviewers of the [hosted simulator](../../web/README.md) leave two kinds of feedback, and both are analysed here once a day:

- **Marks** on any of the toy's recent lines (ADR 0003): too hard, too easy, scary, rude, not funny, wrong for the age, wrong fact, other, with an optional note and a better line.
- **Comments** on one of the toy's lines ("Comment" next to it), or **general comments** about no line ("General comment or problem"): free text about what the toy said or did, something that broke, hearing or voice, the page, or an idea.

Every mark and comment is saved in the `comments` table of the `smart-toy-sim` D1 database with the context needed to judge it: the toy's state (profile, band, mode, language, voice, browser), the git commit that was deployed, the toy's face when it said the line and when the comment was written, the simulator's settings, the health of the LLM, hearing, voice and storage, the last 24 turns with the time spent in each part, the conversation and diagnostic lines around the line it is about, and the latest LLM requests and responses with model, time, sizes and tokens (keys are never included). The desktop simulator's marks carry the same.

A scheduled Claude session runs every day, reads every comment newer than [cursor.json](cursor.json), checks the count and cross-checks marks against the reviewers' toy memory so a mark whose context failed to save is not lost, analyses each one by [PROCEDURE.md](PROCEDURE.md) and opens a pull request with a report named `YYYY-MM-DD.md` in this folder. Each finding says whether the problem is confirmed or rejected, describes it, gives the likely cause in the code or the prompt, and lists ways to fix it (code changes, extra guards on LLM replies, more or different context, prompt changes, content changes) with one recommended. Reports propose fixes; they do not make them.

This repository is public, so reports name reviewers as R1, R2… and leave out children's names and other personal details from the logs.

## Reports

| Day | Comments | Highlights |
|---|---|---|
| [2026-12-21](2026-12-21.md) | 3 (#1–#3) | 3 desktop marks without log: riddle reveal ignores the guess, "I'm listening" fallback ignores free talk (both Medium), note box too small (Low). |
| [2026-12-23](2026-12-23.md) | 2 (#4–#5) | First comments from the hosted simulator: the child cannot ask the toy a riddle, the rules overrule the model (Medium); the Mark form forgets its text and hides the chat (Low). |
| [2026-12-24](2026-12-24.md) | 1 (#6) | The toy starts a tale and cannot go on: the model's next sentences are dropped as too long for age 3-4, and the script offers jokes instead (Medium). |
| [2026-12-26](2026-12-26.md) | 1 (#7) | On a phone the character is at most 164 px wide on a 402 px screen and cannot be enlarged (Low). First answer times from the hosted log: 2.6 s usual. |
| [2026-12-27](2026-12-27.md) | 2 (#8–#9) | Desktop marks: the voice is 15% faster than normal at every age (Medium), the model's jokes have no twist (Low). Seen on the way: 5 to 11 s of silence before each reply, nearly all of it making the voice. |
| [2027-01-02](2027-01-02.md) | 1 (#10) | "Funnier jokes, songs that tremble less": the sentence limit cut the punchline off a joke (Medium), a fixed vibrato on every held note (Low). Also: no song fits age 9-10. First day with 47 measured answers: 1.2 s usual, 2.8 s when a model is needed. |
