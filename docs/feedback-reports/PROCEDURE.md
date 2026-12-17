# Daily feedback analysis: procedure

The scheduled session follows this file. Change it here (by pull request) to change what the daily run does.

## 0. Ground rules

- Read-only on Cloudflare: only `SELECT` queries on D1. Never write, delete or redeploy.
- One pull request per run, from the session's own branch, touching only `docs/feedback-reports/` and one line of `docs/journal.md`. No code changes: fixes are proposed in the report, and the owner (Andrey, `a-tsygankov`) decides.
- The repository is public. In reports, name reviewers R1, R2… (keep the mapping only in your head for the run; the same reviewer gets the same label within one report). Replace children's names, toy names given by reviewers, and any other personal detail from the logs with `[child]`, `[toy name]`, `[detail]`. Quote only the lines needed to show the problem. Never paste raw prompts in full: quote the relevant part.
- If nothing is new, do not open a pull request; end with a one-line summary saying so.

## 1. Find where the last run stopped

1. `cursor.json` on `main` gives `last_id`.
2. Open pull requests may hold reports not merged yet: list open PRs (`gh api 'repos/a-tsygankov/smart-toy/pulls?state=open&per_page=100'`), and for each whose title starts with `Feedback report`, read `docs/feedback-reports/cursor.json` at its head ref (`gh api repos/a-tsygankov/smart-toy/contents/docs/feedback-reports/cursor.json?ref=<head ref>`, base64 content). Use the largest `last_id` of all of these.

## 2. Download new comments

Preferred: the Cloudflare Developer Platform connector, `d1_database_query` on database `7428a3c0-846f-4d63-86b9-09b02e0b692c` (`smart-toy-sim`).

```sql
SELECT id, created_at, user, kind, category, text, better, line, source, build, state, log, llm,
       length(screenshot) AS shot_len, length(screenshot_now) AS shot_now_len
FROM comments WHERE id > ?1 ORDER BY id LIMIT 20
```

Repeat with the last id until fewer than 20 rows come back. For each row with a screenshot, fetch it on its own (`SELECT screenshot, screenshot_now FROM comments WHERE id = ?1`), strip the `data:image/jpeg;base64,` prefix (older rows may be PNG), decode to `docs/feedback-reports/YYYY-MM-DD/c<id>.jpg` (and `c<id>-now.jpg`), and look at the image with the Read tool.

Fallback, when the environment's network allows the Worker's host: `GET https://smart-toy-sim.atsyg-feedme.workers.dev/api/comments/export?after=<last_id>&limit=50` with `Authorization: Bearer $FEEDBACK_EXPORT_TOKEN` (returns `{ last, more, comments: [...] }`, screenshots included unless `&screenshots=0`).

If neither works (connector missing or expired, host blocked), stop and say exactly what failed; do not open a pull request.

**Once only:** while `backfilled_marks` is `false`, also read marks made before the comments table existed: `SELECT user, value, updated_at FROM blobs WHERE key = 'brain.feedback'`. `value` is a BLOB of text; each mark is a line `note=day|child|reason|lang|band|active|source|said|note|better`. Analyse them like comments without context (verdicts will lean on code reading), then set `backfilled_marks` to `true`.

If the `comments` table does not exist yet (the change that adds it is not deployed), do only the backfill.

### What a row means

- `kind` is `mark` (an ADR 0003 mark on one toy line: `category` is the reason, `better` an optional better line), `comment` (a free-text comment on one toy line) or `general` (a comment not about one line: `line`, `source` and `screenshot` are empty; judge it from `text`, `state`, `log`, `llm` and `screenshot_now`).
- Since December 17, 2026 reviewers can mark or comment on **any** of the toy's last 64 lines, not only the latest. `state.about` says which: `{ "line": <id>, "lineAt": "<ISO time the page showed it>", "band": "<band when said>", "linesAgo": <n>, "latest": <bool> }`, or `"general"`. Use `lineAt` to find the line in `log` (entries `who: "toy"` with a nearby `t`), and judge the turns **before** that line, not the last turns of the log. `screenshot` is the face when that line was said; `screenshot_now` is the face when the comment was written.
- Rows without `state.about` are older: the `line` is the toy's latest line when the reviewer wrote, and a `comment` might not be about it at all (the old form always attached the last line).
- The scope of a mark follows its reason (ADR 0003): rude, scary, not funny, wrong fact and other apply to the whole family; too hard, too easy and wrong for age apply to the child who heard the line then.

## 3. Analyse each comment

Check out the commit in `build` (`git fetch origin <build> && git worktree add /tmp/build-<short> <build>`) when it is set, so the code you read is the code that ran; otherwise use `main` and say so.

For each comment:

1. **What happened.** From `log` and `line`, rebuild the few turns before the comment. `state` gives the profile, band, language, mode and voice. Look at the screenshot: does the face's mood fit the line?
2. **Where the line came from.** `source` tells you: `llm:<provider>/<model>` means a model reply; find the exchange in `llm` whose response holds the line (times in `at` line up with the log) and read the request's system prompt and messages. `joke.ru.3`, `riddle.en.7`, `animal.ru.2` are built-in items in `toy/brain`; `script` is the scenario's own lines (`toy/brain/src/introduction.cpp` and friends). Diagnostic lines (`llm: … is off`, `console.warn`, `page.error`) explain fallbacks and failures.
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

End with **Patterns** (anything that repeats across comments or days; read the last few reports) and **Suggested next steps** (at most three).

Then:

- add a row to the table in `README.md` (day, count, highlights);
- set `last_id` in `cursor.json` to the highest id analysed and `updated` to the date;
- append one line to `docs/journal.md` under a heading `## <Month D, YYYY> · feedback report` (create it if the last heading is another day): `- **Analysed.** <n> reviewer comments: <x> confirmed, <y> rejected. Report: [YYYY-MM-DD](feedback-reports/YYYY-MM-DD.md).`

## 5. Pull request

Commit, push the session's branch, and open a pull request titled `Feedback report YYYY-MM-DD (<n> comments)` against `main`. Body: the summary table and the top recommended fixes. Assign `a-tsygankov` and request their review. Do not merge.

End the run with a short summary: how many comments, how many confirmed, the highest severity, and the PR link.
