# ADR 0020: Stories that fast-forward days and months

Status: Accepted (Andrey asked for it on December 24, 2026; the defaults below were picked by the building session and can be changed)

## Context

The written conversations ([ADR 0014](0014-written-conversations-to-compare-models.md)) take one sitting. What a toy remembers matters days later: a riddle left over supper, a museum trip that is tomorrow and then was yesterday, a cat's name on Sunday. Waiting a week to test that is no way to work, and the rules of time had no test with a real model.

## Options

| Option | For | Against |
|---|---|---|
| **A. The scenario runner with a clock of its own** | the real memory code, in both simulators, with the page and records there are | the clock moves in jumps, nothing happens in between |
| B. Speed up the whole simulator | idle moods and naps also run | a model's 2 seconds become hours; months take long |
| C. A separate tool with a copy of the memory rules | simple | tests the copy, not the toy |

## Decision

Option A.

- **A story** is a scenario whose lines carry dates (`"at": "2026-12-16T17:30"`). At a date the clock jumps and the toy is switched on anew from what it had saved: profile and last talk, nothing else. `"awake": true` jumps with the toy left on. Each other line is a minute later. The clock stands still while a model thinks, and a story always waits up to a minute for an answer.
- **No second set of time rules.** The run changes only the time it tells the toy. What fades is decided by the toy's memory code. Building this showed three rules it lacked, now in the toy: a feeling is over after 7 days; a plan the day after its date, or 30 days after it was told (a year for "летом" or "on my birthday"); a toy left switched on also drops its game after 3 hours and the last talk after 12. Something that is over is kept, is not brought up unasked, and the model hears that it is over.
- **Off the story.** A line can name what the story cannot do without (`must`) and an answer that would do (`right`). If the toy misses it, the run marks the place, and then one of three things happens: it goes on (*mark*, the default), the written answer takes the reply's place (*written*), or it waits for a person (*ask*), who can go on, take the written answer, type one or ask the model again. A person can also pause after any line.
- **A replaced reply never happened.** The talk is replayed up to that line with the same understandings, then the right one goes through the same parser and safety checks as a model's. The model still loses the point: checks are made on its own reply.
- **Comparable runs.** Mended and unmended runs are separate columns.
- **Two stories to start with**, both made up: a week with Андрюша, 7, and his toy Киса (43 lines), and a winter from December to March (9 lines).

## Consequences

- A week takes as long as its model answers: minutes, not days.
- Nothing happens between talks, so idle moods, sleep and battery are not tested by a story.
- One child talks in every story. Another person at the toy is a story to write.
- A story's record is long. Requests of lines that went well are dropped, oldest first, when it would pass the server's limit; the head says how many (`thinned`).
- What the child says is fixed. A toy that takes the talk elsewhere gets an answer that does not fit; the marks show where.
- Anyone can write a story: the format is described in [story-v1](../protocols/story-v1.md), and the page opens and saves such files.
- Judging the tone still takes a reader. Checks see facts, games and words.
