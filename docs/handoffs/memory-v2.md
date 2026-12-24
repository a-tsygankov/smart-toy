# Memory Engine 2.0 — implementation plan and agent handoff

**Status, December 24, 2026:** the toy's own half is built ([ADR 0017](../adr/0017-memory-that-finds-old-facts.md), [ADR 0018](../adr/0018-maths-practice-that-remembers.md)); the house is not. See the Status column, and the [architecture](../design/memory-engine-v2.md) for details, results and the next steps suggested. The rest is the plan of December 23 for the house.

Date: 2026-12-23. Proposed; no implementation or tests run by author. Baseline 84b09dc. Read AGENTS.md, shared skills, accepted ADRs, [design](../design/memory-engine-v2.md), [proposed ADR](../adr/proposed-memory-engine-v2.md). Rebase onto current main and inspect active PRs before coding. Do not merge/deploy without owner request. Use separate branches and scoped PRs; documentation-only changes need no runtime version bump.

## Work breakdown
| ID | Status | Priority | Depends | Ownership / deliverable | Exit gate |
|---|---|---|---|---|---|
| MEM-01 | suggested | P0 | none | P01 contract owner: versioned context/proposal/checkpoint/parent operations, synthetic fixtures; C++ ports and V1 adapter | old simulator behavior preserved; golden contract tests |
| MEM-02 | suggested | P0 | 01 | P02: SQLite migration, facts/sources/worlds/episodes, jobs, revisions, idempotent import | lost ACK, crash, duplicate digest, correction race pass |
| MEM-03 | partly: locks, worlds, Forget in the toy | P0 | 01/02 | P02/security: scoped authorization, parent locks, guest isolation, deletion ledger, restore, provider consent | zero prohibited reads/writes, stale restore and index race tests |
| MEM-04 | built: `toy_memory_bench`, two conversations | P1 | 01 | Evaluation agent: extend existing scenario runner and perf logs with memory provider ID, seed, labeled histories | reproducible V1 baseline with JSON reports |
| MEM-05 | built by words, in the toy; embeddings tried, no gain | P1 | 02/03/04 | Retrieval agent: exact alias/FTS5, optional embedding adapter, index job lifecycle | bilingual recall and p95 compared to baseline; no privacy regressions |
| MEM-06 | not now: needs the house | P1 | 03/04/05 | Research agent: Mem0/LangMem adapters under same contract | pinned versions, licenses, comparable fixture scores, accept/reject rationale |
| MEM-07 | partly: 20 facts at most, no token limits | P1 | 01/05 | P03: context builder, activity budgets, safe fallbacks, provider disclosure, C++ integration | token/latency comparison and unchanged deterministic games |
| MEM-08 | built in the toy, for 3 hours | P1 | 02/03 | P03/P02: versioned game/story checkpoints and restart recovery | idempotent resume, stop/mute preemption, stale command rejected |
| MEM-09 | partly: keep, forget, correct, real or not | P1 | 02/03 | P05: review/correct/forget/pin/provenance/retention, reauth and conflict UX | synthetic parent UI and API integration tests, stale toy cannot overwrite |
| MEM-10 | suggested | P2 | 05/09 | P02: background consolidation and expiry with source links | no resurrection or invented facts; parent approval for merged rules |
| MEM-11 | not now: nothing failed for lack of it | P3 | 06 | Graphiti projection only if justified by relational/temporal test failures | benchmark evidence and cost comparison |

## Execution sequence
```mermaid
flowchart TD
  A[01 Contracts] --> B[02 Durable authority]
  B --> C[03 Privacy and recovery]
  A --> D[04 Benchmark baseline]
  C --> E[05 Hybrid retrieval]
  D --> E
  E --> F[06 Library experiments]
  E --> G[07 Context integration]
  C --> H[08 Checkpoints]
  C --> I[09 Parent UI]
  I --> J[10 Consolidation]
  E --> J
  F --> K[11 Optional temporal graph]
```
MEM-04 can start in parallel with MEM-02/03; MEM-08/09 can proceed once authority is stable. Coordinate shared schemas and fixtures through MEM-01 owner. Avoid changes to audio/face, activity semantics or front-link protocol in these PRs unless separately approved.

## Deliverables and tests
1. Contract PR: fixtures, schema version negotiation, error codes, deterministic V1 adapter. Preserve current ProfileStore import/export; explicit disabled switch for new retrieval.
2. Authority PR: P02 durable turn receipts, lease recovery, transaction commits and deletion recovery ledger. Add migration from V1 blobs with unknown provenance; never use real child data.
3. Safety PR: authenticated profile identity, denial-by-default provider export, sensitive scope, parent corrections, guest/fiction separation. Cache invalidation tied to revision and deletion epoch. Add regression for ADR 0008 cross-device overwrite.
4. Retrieval PR: first exact/FTS5 (multilingual tokenizer/aliases); then vector backend optional. Derived index can be rebuilt from approved facts. Fault injection: index down, stale search hit, deletion during upsert, embedder timeout. A no-hit yields abstention, not fabricated recall.
5. Benchmark PR: extend scenario-run-v1, no production prompt logging. Matrix: V1 last-20 vs SQL/FTS vs embeddings vs library adapters. Same model version, fixture, time, seed and budgets; repeat stochastic runs, report p50/p95 and sample count. Separate extraction quality from retrieval quality by feeding gold records. Include 30/90/365-day histories, RU->EN and EN->RU paraphrases, homonyms, Cyrillic corrections, fictional characters, favorite updates, guest names, parent pins, and unknown facts.
6. Integration/UI PRs: context by activity, authorized checkpoint restore, guardian review operations, privacy-safe logs. Hosted simulator remains synthetic and in-process; no cloud child data migration.
7. Consolidation: summarize only approved low-risk content, provenance and reversible candidate review; expires per configured purpose. No background online calls without authorization.

Proposed commands (adapt to actual build layout; do not claim these ran):
- Existing native CMake/CTest from toy/README.md; run brain, profile, llm, scenario and duplex regression suites.
- P01/P02 planned tests: python -m pytest tests/contract tests/sim tests/house.
- P03 planned tests: python -m pytest tests/play.
- Parent UI existing: web/test/parent.test.mjs via repository's documented runner; add integration tests.
- Add memory benchmark CLI under existing bench/ or benchmarks/ per agent coordination; emit anonymized JSON with fixture hash, versions, config, hardware, latency and accuracy. No raw child text.
- All PRs report exact commands/results, feature flags, version bumps where applicable and known failures. No claims of deployment based on green CI.

## Required acceptance fixtures
| Test | Expected |
|---|---|
| Child names dinosaur Bob, 100 later memories, then asks about Bob | relevant old fact recalled |
| Preference blue → purple | current purple; earlier blue only for historical query |
| Parent corrects Cyrillic nickname, stale model proposes old value | parent value survives |
| Story about moon | fictional scope, never real fact |
| Sibling/guest says different birthday | no modification of original profile |
| Deleted memory still present in vector cache or restored backup | no retrieval; ledger suppresses and purge retries |
| Process killed before/after receipt and extraction | one logical committed turn, restartable job |
| Interrupted game after checkpoint | resume committed state, no stale playback |
| Care note or concern embedded in unrelated input | no leakage to model/index/log |
| Local provider unavailable | approved offline fallback, no unauthorized cloud switch |
| Unknown favorite | honest uncertainty |
| Model output attempts to change rules | rejected |

## Open owner decisions
Retention defaults by category; whether and how to preserve exact family jokes; multi-child enrollment and guest UX; which authorized cloud providers (if any) are permitted; whether production house uses C++ brain process behind P03 or a compatible port; acceptable latency and resource thresholds after hardware measurements. Default conservative until decided. ADR numbering and acceptance are intentionally deferred.
