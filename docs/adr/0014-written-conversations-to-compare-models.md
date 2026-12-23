# ADR 0014: Written conversations to compare language models

Status: Accepted (asked for by Andrey, December 23, 2026; built with the defaults below)

## Context

Andrey asked for conversations written from the child's side that both simulators can run, record in full and compare, to choose a language model for the toy and to check corner cases. Until now a model was judged by talking to the toy by hand: no two talks were the same, and the toy's memory from one changed the next.

## Options

| Option | For | Against |
|---|---|---|
| A. Play the lines through the running toy, with voice | tests everything, also the timing | minutes for each talk, changes the family's toy and its memory, one model at a time |
| B. Send single prompts to the models, outside the toy | quick and simple | leaves out what the child would hear: rules, games, safety checks and memory decide with the model |
| **C. Play the lines to a second brain, text only, one model pinned** | the toy's real replies in seconds; the same code on the desktop, in the browser and in CI | no speech recognition, no voice, no interruptions |

## Decision

Option C.

- **A fresh toy for every run.** `runScenario` (`toy/bridge/scenario_run.hpp`) makes a new `IntroductionScenario` with its own memory, a fixed clock and the plain wordings. The toy on the screen is not touched. A scenario can start with a child the toy already knows.
- **One model at a time.** A run uses one provider and one model with no fallback, or "as the toy chooses" (the usual order), or no model. As in real talk the model is asked only when the rules are unsure ([ADR 0006](0006-introduction-understanding.md)); "Ask the model every line" asks it always.
- **Limits are not faults.** A free quota per minute is waited out and the line is asked again. A refused key or a used-up day ends the run and says so. A slow or useless answer does count, because the child would have met it.
- **Expectations, not one right text.** A line can say what should come true: a name, an age, a game, an alarm for a grown-up, words the toy should or should not say. What only a model can get right (how it read the line) is checked only when it was asked, and no answer is then a miss.
- **Everything is recorded** in one JSON record ([format](../protocols/scenario-run-v1.md)): lines, replies, what the model understood, raw requests and answers, prompts, times, tokens, checks and the final profile. The scenario is in the record, with a fingerprint, so a changed scenario is noticed.
- **Records are kept on the server** (Andrey, later on December 23): in the `runs` table of D1, with the conversation they played. Every reviewer sees all runs and deletes only their own. The desktop writes each run to `.toy-sim/runs` first, then a background thread sends it (`sim_cloud_runs.hpp`) and reads the list of the others. It uses the credentials of the marks. Without them, or without a connection, runs wait on the PC.
- **Only the same conversation is compared.** The fingerprint covers the lines, the expectations, the profile and the time. Runs with another fingerprint played another conversation, even under the same name. The overview counts only what every chosen side has played and names what it left out.
- **Problems found are kept in a report** (Andrey, later on December 23): `/report/`, table `findings`. A person or a pull request decides whether a problem is fixed; the runs since then show whether the fix holds.
- **One panel for both** in `sim-ui`, and `toy-sim --scenarios` on the command line.

## Consequences

- The share of expectations met is a first filter, not a verdict: how kind or funny a reply is still has to be read. The comparison puts the replies side by side for that.
- Models answer differently each time. Play a talk three or five times before choosing.
- Free quotas are used up by runs too, and on the hosted page they count towards the reviewer's calls per day.
- Written conversations hold no real child's words. Both pages say so where one is written, since other reviewers can read it.
- "No model" fails several expectations today. They show what the rules cannot do, and stay as they are.
- A new corner case is a few lines in `web/public/scenarios.json`; `scenario_tests` checks that it can be played.
