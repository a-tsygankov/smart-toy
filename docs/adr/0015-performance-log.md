# ADR 0015: A performance log in both simulators

Status: Accepted (asked for by Andrey, December 23, 2026; built with the defaults below)

## Context

Andrey asked to keep a performance log (processor load, memory, queries to models and the like) and to report on it. The toy already knew the times of its last 24 turns and its last model requests, but forgot them at exit and did not measure its load at all.

## Options

| Option | For | Against |
|---|---|---|
| A. A monitoring service (Datadog, Cloudflare Analytics) | ready charts and alarms | another account and key, data about a child's toy goes to one more company, nothing for the desktop without a network |
| B. A log only on the hosted page | one place | the desktop, where voices and local models run, is the more interesting one |
| **C. The same small rows in both, kept where the simulator runs** | one report for both, no new service, works offline | two places to look |

## Decision

Option C.

- **Four kinds of row** ([format](../protocols/perf-log-v1.md)): a start, a load sample every 30 s, an answer, a model request.
- **No words.** Rows hold times, sizes, counts and names of models and voices. A provider's error is reduced to one of a few reasons.
- **On by default** in the window and on the hosted page, off in scripts and tests. Kept 90 days.
- **One report**, made by `sim-ui/src/perf.ts`: the Performance page, its text for copying, and `web/perf-report.mjs`. It starts with what stands out.
- **The daily report** gets a Performance section from the hosted table.

## Consequences

- A browser does not tell a page its processor load. The hosted report shows how busy the page was instead and says so. The two must not be compared.
- Hosted rows are kept with the reviewer's sign-in name, like their other data, but the report never shows it.
- Desktop logs are not in the daily report; they stay on that computer.
- The toy's board already sends its free memory in its status. Its processor load is the next step, once there is a board to measure.
