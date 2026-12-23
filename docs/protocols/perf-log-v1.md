# Performance log, version 1

What both simulators write down about their own load, their answers and every request to a language model, and how it becomes a report. Decision: [ADR 0015](../adr/0015-performance-log.md).

One JSON object a line (desktop) or an array of them (hosted). Every row has `t` (its type), `at` (UTC, ISO 8601) and `run`: `desktop-…` or `web-…`, new at each start. **No row holds words anybody said, a name, a prompt or an answer.** A field that is missing was not measured. A reader skips types and fields it does not know.

## Rows

`run`, once at each start:

| Field | What |
|---|---|
| `build` | Commit the simulator was built from |
| `system`, `cores` | Windows, macOS, Linux, or browser and system; processor cores |
| `readyMs` | From the start until the toy could be used |
| `memory` | Desktop: MB in the computer |

`use`, every 30 s:

| Field | Desktop | Browser |
|---|---|---|
| `seconds` | Length of the sample | the same |
| `cpu` | Processor time of `toy-sim`, % of **one core** (200 is two cores) | not available |
| `computer` | Load of the whole computer, % of all cores | not available |
| `busy` | | **Estimate:** share of the time the page's main thread was busy with the toy. Speech recognition, the voice, the graphics chip and the toy's other threads are not in it |
| `memory`, `peak` | Memory of `toy-sim`, MB, now and at most | `memory` only: the whole page in Chrome and Edge; elsewhere **only the toy's own part** (WebAssembly) |
| `gap` | Longest standstill of the main loop, ms | the same, between two drawn frames |
| `pictures` | Pictures a second, while the toy is drawn | the same |

The desktop also writes a first sample after 5 s and a last one at exit. A page that is not in view is not measured.

`turn`, each answer of the toy (ms):

| Field | What |
|---|---|
| `hearing`, `audio`, `hear` | Speech recogniser, length of what was said, time to recognise it |
| `llm`, `think` | What came of the language model (`answered`, `no answer`, `not needed`, …), time spent on it |
| `voice`, `make`, `speech` | The toy's voice, time to make the line, length of the line. In a browser that speaks by itself `make` is the wait until its voice starts |
| `total` | From the end of the child's words to the toy's |

`call`, each request to a language model:

| Field | What |
|---|---|
| `provider`, `model` | Who was asked |
| `for` | `turn` (the child waits) or `ahead` (lines written in advance) |
| `ms` | Until the answer or the failure |
| `out`, `in` | Bytes sent and received |
| `promptTokens`, `answerTokens` | As the provider counted them |
| `failed` | Only on failure, one of: `unusable answer`, `daily limit`, `rate limit`, `key refused`, `options refused`, `too slow`, `no connection`, `HTTP nnn`. The provider's own text is left out, because it can name an account |

Written conversations ([scenario runs](scenario-run-v1.md)) keep their own times and are not in this log.

## Where the rows are

- **Desktop:** `.toy-sim/perf/YYYY-MM-DD.jsonl` (UTC days), kept 90 days. `--perf-log on|off|auto`; `auto` is on with a window and off in scripts. They stay on that computer.
- **Hosted:** the D1 table `perf` (migration 0005), one row a batch, about one a minute, kept 90 days. `POST /api/perf` takes an array of at most 500 rows and 64 KB. `GET /api/perf?days=N` returns everyone's rows without saying whose they are.
- **Page to `toy-sim`:** `{"t":"perf","request":1,"days":7}`; the answer is `{"t":"perf","request":1,"on":true,"rows":[…]}`.

## The report

`sim-ui/src/perf.ts` makes the same report for the Performance page, "Copy as text" and the command line:

```
node web/perf-report.mjs [--days N] .toy-sim/perf/*.jsonl
node web/perf-report.mjs rows.json      # the answer of a D1 query for perf.rows
```

"Usual" is the middle value. "1 in 10" is the value that one in ten is worse than. A line stands out when:

- the usual answer takes over 2 s, or 1 in 10 over 4 s (from 10 answers);
- over 10% of a model's requests fail (from 10 requests);
- the toy stands still for over 1 s;
- memory grows by over 30 MB an hour in a run of half an hour or more;
- with at least 5 minutes measured, the computer or the page is over 50% busy, or fewer than 15 pictures a second are drawn.

These limits are first guesses to be corrected with real use. A log from one computer says nothing about the toy's own board, which is not measured yet.
