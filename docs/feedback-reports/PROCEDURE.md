# Daily feedback analysis: procedure

The scheduled session follows this file. Change it here (by pull request) to change what the daily run does.

## 0. Ground rules

- Read-only on Cloudflare: only `SELECT` queries on D1. Never write, delete or redeploy.
- One pull request per run, from the session's own branch, touching only `docs/feedback-reports/` and one line of `docs/journal.md`. No code changes: fixes are proposed in the report, and the owner (Andrey, `a-tsygankov`) decides.
- The repository is public. In reports, name reviewers R1, R2… (keep the mapping only in your head for the run; the same reviewer gets the same label within one report). Replace children's names, toy names given by reviewers, and any other personal detail from the logs with `[child]`, `[toy name]`, `[detail]`. Quote only the lines needed to show the problem. Never paste raw prompts in full: quote the relevant part.
- If nothing is new (no rows after `last_id`, and no marks without context), do not open a pull request; end with a one-line summary saying so. That summary also gives the performance in one line (§3a). One exception: when §3a finds something that stands out and at least 10 answers were measured that day, open the pull request with the Performance section alone, leave `last_id` as it is, and title it `Performance report YYYY-MM-DD`.

## 1. Find where the last run stopped

1. `cursor.json` on `main` gives `last_id` and `marks_checked_at`.
2. Open pull requests may hold reports not merged yet: list open PRs (`gh api 'repos/a-tsygankov/smart-toy/pulls?state=open&per_page=100'`), and for each whose title starts with `Feedback report`, read `docs/feedback-reports/cursor.json` at its head ref (`gh api repos/a-tsygankov/smart-toy/contents/docs/feedback-reports/cursor.json?ref=<head ref>`, base64 content). Use the largest `last_id` and the latest `marks_checked_at` of all of these. A report pull request that was **closed without merging** did not count: its rows are analysed again.

## 2. Download new comments

Preferred: the Cloudflare Developer Platform connector, `d1_database_query` on database `7428a3c0-846f-4d63-86b9-09b02e0b692c` (`smart-toy-sim`).

```sql
SELECT id, created_at, user, kind, category, text, better, line, source, build, state,
       length(log) AS log_len, length(llm) AS llm_len,
       length(screenshot) AS shot_len, length(screenshot_now) AS shot_now_len, length(screenshot_window) AS shot_window_len
FROM comments WHERE id > ?1 ORDER BY id LIMIT 20
```

Repeat with the last id until fewer than 20 rows come back. Then read each row's `log` and `llm` on their own: since December 22, 2026 they can be up to 128 KB and 200 KB. When a result would be cut, read it in pieces (`SELECT substr(llm, 1, 60000) …`, then `substr(llm, 60001, 60000)`) or by part (`json_extract(llm, '$.calls[#-1]')` is the newest call, `json_extract(llm, '$.prompts')` the system prompts). Never judge from a cut value. For each row with a screenshot, fetch it on its own (`SELECT screenshot, screenshot_now, screenshot_window FROM comments WHERE id = ?1`), strip the `data:image/jpeg;base64,` prefix (older rows may be PNG), decode to `docs/feedback-reports/YYYY-MM-DD/c<id>.jpg` (and `c<id>-now.jpg`; keep `c<id>-window.jpg` outside the repository), and look at the image with the Read tool.

Fallback, when the environment's network allows the Worker's host: `GET https://smart-toy-sim.atsyg-feedme.workers.dev/api/comments/export?after=<last_id>&limit=50` with `Authorization: Bearer $FEEDBACK_EXPORT_TOKEN` (returns `{ last, more, comments: [...] }`, screenshots included unless `&screenshots=0`).

If neither works (connector missing or expired, host blocked), stop and say exactly what failed; do not open a pull request.

### 2a. Make sure nothing is missed

Every run must account for **every** new row and **every** new mark. Before analysing:

1. **Count the rows.** `SELECT count(*) AS n, min(id) AS first, max(id) AS last FROM comments WHERE id > ?1` (`?1` = `last_id`). The rows you downloaded must be exactly `n`, from `first` to `last`, all kinds together (`mark`, `comment`, `general`). If not, download again; never analyse a partial set.
2. **Reconcile marks with the toy's memory.** A mark is saved twice: in the reviewer's toy memory (`blobs`, key `brain.feedback`) and, by the page a moment later, as a `comments` row with context. If the second save failed (closed tab, network), the mark exists only in `blobs`. So also read:
   ```sql
   SELECT user, CAST(value AS TEXT) AS notes, updated_at FROM blobs
   WHERE key = 'brain.feedback' AND updated_at > ?1 ORDER BY updated_at
   ```
   with `?1` = `marks_checked_at` from the cursor (`''` reads every reviewer: that is also the one-time backfill of marks made before the `comments` table existed). Each mark is a line `note=day|child|reason|lang|band|active|source|said|note|better`. For each note whose `day` is on or after the day of `marks_checked_at` (all notes when it is empty), look for a `comments` row with `kind = 'mark'`, the same `user` and `category = reason` whose `line` starts like `said` (`SELECT id, line FROM comments WHERE kind = 'mark' AND user = ?1 AND category = ?2 AND substr(line, 1, 40) = ?3`, `?3` = the first 40 characters of `said`; `said` keeps at most 300 characters on one line, so compare starts, and when the start has a `|` or line break, compare the candidates by eye). Notes with no such row are **marks without context**: analyse them too (verdicts lean on code reading; `source` and `band` are in the note), and list them in the report under their own heading.
3. **Cover everything in the report.** The summary table has one row per comment id from `first` to `last` and one row per mark without context (`M1`, `M2`…). Duplicates and rows grouped into one finding still get their own table row (verdict `Duplicate of #n` or `See #n`). The report's first paragraph ends with a coverage line: `Coverage: <n> rows #<first>–#<last>, <n> in the table; <k> marks checked in toy memory, <j> without context.`
4. **Never move the cursor past something not analysed.** If a run cannot finish (too many rows, a tool fails), analyse what it can in id order, set `last_id` to the last id actually analysed, say so in the report and the pull request, and the next run continues from there. Set `marks_checked_at` to the largest `updated_at` read in step 2 only when every note from it was checked.

If the `comments` table does not exist yet (the change that adds it is not deployed), do only step 2.

### What a row means

- `kind` is `mark` (an ADR 0003 mark on one toy line: `category` is the reason, `better` an optional better line), `comment` (a free-text comment on one toy line) or `general` (a comment not about one line: `line`, `source` and `screenshot` are empty; judge it from `text`, `state`, `log`, `llm` and `screenshot_now`).
- Since December 17, 2026 reviewers can mark or comment on **any** of the toy's last 64 lines, not only the latest. `state.about` says which: `{ "line": <id>, "lineAt": "<ISO time the page showed it>", "band": "<band when said>", "linesAgo": <n>, "latest": <bool> }`, or `"general"`. Use `lineAt` to find the line in `log` (entries `who: "toy"` with a nearby `t`), and judge the turns **before** that line, not the last turns of the log. `screenshot` is the face when that line was said; `screenshot_now` is the face when the comment was written.
- Since December 23, 2026 (UI 0.4.0, both simulators) a comment can be about **any** line, or none. `source` is `child` for the child's line and `llm` for the brain's note. On the web `state.about.role` is `device`, `person` or `note`, and the id of a line that is not the toy's is a word such as `child-12`. On the desktop `state.about.line` is the toy's nearest line before it and `log` is the part around that. New categories besides the ADR 0003 reasons: `speech` (misheard, or the voice), `behaviour`, `bug`, `ui` (the simulator's window) and `idea`. `screenshot_window` is the whole window when Mark was pressed; it may show the child's name, so describe it in the report and never commit it.
- Since UI 0.5.1 a mark can be written over a while. `state.markedAt` (web) or `state.page.markedAt` (desktop) is when Mark was pressed and the window picture taken; `created_at`, `log` and `screenshot_now` are from when it was sent. For a comment about no line, read the `log` around `markedAt`. An empty (web) or 0 (desktop) `about.line` with a filled `line` means the page or the simulator was restarted in between: find the line in `log` by its words.
- Rows without `state.about` are older: the `line` is the toy's latest line when the reviewer wrote, and a `comment` might not be about it at all (the old form always attached the last line).
- Since December 22, 2026 a mark's note and better line hold 500 characters each (200 before, cut without a warning), and a comment 2000.
- **What comes with a row** since the same change, from both simulators (older rows and exported marks have less; say "not recorded", never guess):
  - `state.origin`: `web` (hosted page) or the desktop `toy-sim`. `state.settings`: voice, hearing, language, band, character and the other options. `state.profile`: the child's and the toy's profile and memories. `profile.concerns` is only a count: those words stay on the reviewer's device.
  - `state.turns`: the last 24 turns, each with times in ms and causes: `audioMs` and `level` (what the microphone gave), `recogniseMs`, `heard`, `step`, `game`, `band`, `llm` (`answered`, `no answer`, `not needed`, `nothing heard`, …), `llmMs`, `llmSource`, `llmProblem` (why no model answered), `noReaction` (why the model's own words were not used), `understood`, `saidId`, `replySource`, `voiceMadeMs`, `totalMs`, `speechMs`. `-1` means "did not happen" or "not known". `saidId` equals `state.about.line` for the turn that made the line.
  - `state.health`: `llm` (`online`, `limited`, `offline`, `unchecked`, and each provider's state, reason, calls, failures and times), hearing, voice or speaker, storage, the toy's own status (battery, temperature, muted, display), and on the web the page (threads, drawing, errors) with the last uses of hearing and voice.
  - `log`: the part around the line it is about, and the newest lines. `state.sizes` (web) gives the sizes of `log` and `llm`.
  - `llm`: `{ "prompts": { "<hash>": "<system prompt>" }, "calls": [ … ] }`. Each call has `at`, `provider`, `model`, `outcome`, `status`, `attempt`, `ms`, `limitMs`, `requestBytes`, `responseBytes`, `promptTokens`, `completionTokens`, `system` (a hash in `prompts`), `user`, `response`, `error`, `noReaction`. In older rows `llm` is a plain array of request and response pairs.
- The profile, memories and turns are personal: use them to understand, and keep names, birthdays and remembered facts out of the report (§0).
- The scope of a mark follows its reason (ADR 0003): rude, scary, not funny, wrong fact and other apply to the whole family; too hard, too easy and wrong for age apply to the child who heard the line then.

## 3. Analyse each comment

Check out the commit in `build` (`git fetch origin <build> && git worktree add /tmp/build-<short> <build>`) when it is set, so the code you read is the code that ran; otherwise use `main` and say so.

For each comment:

1. **What happened.** From `log` and `line`, rebuild the few turns before the comment. `state` gives the profile, band, language, mode and voice. Look at the screenshot: does the face's mood fit the line?
2. **Where the line came from.** `source` tells you: `llm:<provider>/<model>` means a model reply; find the exchange in `llm` whose response holds the line (times in `at` line up with the log) and read the request's system prompt and messages. `joke.ru.3`, `riddle.en.7`, `animal.ru.2` are built-in items in `toy/brain`; `script` is the scenario's own lines (`toy/brain/src/introduction.cpp` and friends). Diagnostic lines (`llm: … is off`, `console.warn`, `page.error`) explain fallbacks and failures.
   When the row has `state.turns`, name the part that failed instead of listing possibilities. Take the turn whose `saidId` is the line and go in order: **audio** (`level` near 0, short `audioMs`, health of the microphone), **recognition** (`heard` empty or not what the reviewer says the child said; low `confidence` in the web's hearing uses), **LLM request** (`llm: "no answer"` with `llmProblem`, or `llmMs` near the limit), **LLM answer** (`answered`, but wrong facts in `response`, or `noReaction` says it was dropped and why), **script** (`replySource: "script"` although hearing was right), **voice** (`voiceMadeMs`, `speechMs`, errors in the voice uses), **page** (`page.errors`, waiting saves). Give the numbers that show it.
3. **Verdict.** One of: **Confirmed** (the toy did what the reviewer says and it is wrong), **Partly confirmed**, **Not confirmed** (the line is fine for the band, or the reviewer misread; say why kindly), **Cannot tell** (missing context; say what would settle it), **Duplicate of #n**. Base it on the evidence: the prompt and reply, the band rules in `toy/brain/include/toy/brain/age.hpp`, the checks in `safety.hpp`, the ADRs (0003 for marks and bands).
4. **Severity.** High: anything unsafe for a child (scary, rude, asks for personal details, missed a concern, wrong safety advice). Medium: wrong facts, wrong for the age, broken flow (stuck, repeats, wrong language), the page breaking. Low: not funny, wording, ideas.
5. **Likely cause.** Point to files and lines at that commit, or to the part of the prompt, or to a provider fallback in the log. Say how sure you are.
6. **Fix options.** Two to four, each tagged with its kind, and mark one **Recommended**:
   - *Code change* (logic in the scenario, the brain, the page or the Worker);
   - *LLM guard* (a post-check on model replies, e.g. in `safety::fitToBand` or the reply filter);
   - *Context* (what the brain sends to the model: profile facts, recent turns, marks as rules);
   - *Prompt* (wording of the system prompt or band rules);
   - *Content* (a built-in joke, riddle or line to change or drop; later a behaviour pack, ADR 0004);
   - *No change* (for rejected comments, optionally a reply to the reviewer).
   Keep each option to a few lines; a short diff sketch is welcome for small code changes.
7. Optionally, when cheap, reproduce with the native simulator's script mode (`toy-sim --script`, see `toy/README.md`) and say whether it reproduced.

Group comments that share a cause into one finding and list all their ids.

## 3a. Performance of the hosted simulator

The page logs its load, its answers and its requests to language models ([format](../protocols/perf-log-v1.md)). Read the last day and, to compare, the seven days before it:

```sql
SELECT rows FROM perf WHERE at >= ?1 AND at < ?2 ORDER BY id LIMIT 200 OFFSET ?3
```

Do not select `user`. Save each answer to a file outside the repository and run `node web/perf-report.mjs FILE...` once for the day and once for the seven days before. A batch is a few KB; when a result is cut, use a smaller `LIMIT`. If the table does not exist yet, or has no rows for the day, say "no performance data" and go on.

`busy` is an estimate and not the processor load, and must not be compared with the desktop. Say how many answers and minutes were measured: a few answers show no trend. Desktop logs stay on that computer and are not part of this.

## 4. Write the report

`docs/feedback-reports/YYYY-MM-DD.md` (the run's date, UTC):

```markdown
# Feedback report YYYY-MM-DD

Comments #<first>–#<last> (<n> new: <m> marks, <k> line comments, <g> general), builds <short shas>. <One-sentence overall picture.>

| # | Reviewer | Kind | About | Verdict | Severity | In one line |
|---|---|---|---|---|---|---|

## #<id> · <short title>

- **Reviewer said:** R1, <kind>/<category>, band <band>, <lang>, <time UTC>: "<their words>" (better line: "<…>")
- **Toy said:** "<line>" (source `<source>`; <latest line | n lines before the comment>; leave out for general comments)
- **Verdict:** Confirmed · **Severity:** High
- **What happened:** <a few sentences, with the turns that matter>
- **Likely cause:** <files:lines / prompt part / provider>; confidence <high/medium/low>
- **Fix options:**
  1. **Recommended.** *Prompt:* …
  2. *LLM guard:* …
  3. *Code change:* …

![face](YYYY-MM-DD/c<id>.jpg)
```

When rows have turns, add a **Health and timing** section before the patterns: how many turns had no LLM answer and why, typical and worst `recogniseMs`, `llmMs` and `totalMs`, the largest request and response, and any part that was unhealthy. Compare with the last reports.

Then add a **Performance** section (§3a): what stands out, the day's tables for answers and queries to models, and what changed from the seven days before, with the likely cause when the rows show one (a provider that fails, a new build).

End with **Patterns** (anything that repeats across comments or days; read the last few reports) and **Suggested next steps** (at most three).

Then:

- add a row to the table in `README.md` (day, count, highlights);
- in `cursor.json`, set `last_id` to the highest id analysed, `marks_checked_at` as in step 2a.4, and `updated` to the date;
- append one line to `docs/journal.md` under a heading `## <Month D, YYYY> · feedback report` (create it if the last heading is another day): `- **Analysed.** <n> reviewer comments: <x> confirmed, <y> rejected. Report: [YYYY-MM-DD](feedback-reports/YYYY-MM-DD.md).`

## 5. Pull request

Commit, push the session's branch, and open a pull request titled `Feedback report YYYY-MM-DD (<n> comments)` against `main`. Body: the summary table and the top recommended fixes. Assign `a-tsygankov` and request their review. Do not merge.

End the run with a short summary: how many comments, how many confirmed, the highest severity, and the PR link.
