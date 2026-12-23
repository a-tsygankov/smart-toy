# Memory Engine 2.0 — technical design

**Status:** proposal, 2026-12-23. Baseline: [84b09dc](https://github.com/a-tsygankov/smart-toy/tree/84b09dcdf09a760b2b32c34def0d249ecfec0fe6). Read [proposed ADR](../adr/proposed-memory-engine-v2.md) and [handoff](../handoffs/memory-v2.md). This extends P01/P02/P03/P05 rather than replacing the existing brain, HAL, front link, games or feedback book.

## 1. Goals and non-goals
Remember names, pronunciation, age/birthday, preferences and their changes, people/pets, approved routines, jokes, stories, game progress and learning milestones. Recall relevant details across sessions in Russian and English without inventing unknown facts. Preserve exact confirmed wording when authorized, distinguish real/imaginary/unknown, support corrections and forgetting. Be responsive, offline-capable and inspectable by guardians. No autonomous profile rewriting, full transcript archive by default, emotion profiling, cloud synchronization of child memory by default, or unrestricted internet/tool access.

## 2. Boundaries
```mermaid
flowchart TD
  Toy[Core HAL and front link] --> Brain[Existing C++ brain or P03 adapter]
  Brain --> Read[ContextProvider]
  Brain --> Proposal[Fact proposals and activity commands]
  Read --> P02[P02 household memory service]
  Proposal --> P02
  Parent[P05 guardian UI] --> P02
  P02 --> DB[(SQLite authority)]
  DB --> Outbox[Durable index jobs]
  Outbox --> Index[(Optional derived search index)]
  Index --> Read
  DB --> Read
  Read --> Policy[Scope, revision, disclosure and token checks]
  Policy --> Brain
  Brain --> Model[Authorized LLM provider]
```
P02 is the sole production writer. P03 and the model are untrusted proposal sources. A simulator-local adapter implements the same semantics; do not introduce SQLite or Python dependencies into ESP32 or WASM. WASM hosted mode is synthetic only. Keep existing core stop/mute path independent of inference. The existing ProfileStore is a migration seam, not a sufficient granular write contract.

## 3. Logical data model
Reuse P02 tables where possible; names below are proposed extensions, not migrations applied today.

| Entity | Required fields / invariants |
|---|---|
| profiles | household_id, child_id, revision, language, aliases, birthday, age_set, age_band_override; parent authority |
| sources | source_id, child_id, turn_id, transcript_revision, observed_at, source_kind, confidence, consent_scope, expires_at; optional encrypted quotation only if authorized |
| facts | fact_id, subject_id, predicate, typed_value, world_id, state, source_id, valid_from/to, revision, parent_locked, supersedes_id, expires_at |
| episodes | episode_id, child_id, topic, summary, source_id, world_id, event_time/precision, importance, revision, expires_at |
| worlds | world_id, child_id, kind real/fiction/unknown, story_id; never treat fiction as reality |
| activity_checkpoints | child_id, activity_id, content_version, state_schema, state_json, last_command_id, revision, updated_at |
| memory_candidates | candidate_id, source_id, expected_revision, proposal_json, reason, status, expires_at |
| deletions | target_id, deletion_epoch, timestamp, scope; minimal non-content tombstone |
| index_jobs | entity_id, entity_revision, operation, lease, attempts; unique idempotency key |
| feedback / play_rules | existing scoped feedback and protected rules; care notes separated and never exported to prompt |

Composite household/child foreign keys prevent accidental cross-profile joins. Use transactions, WAL, durable commit settings, schema versioning, UTC instants plus explicit local timezone for schedules. Preserve historical preferences only within configured retention. Unknown date is not a guessed date. Do not infer source authority from confidence alone.

```mermaid
erDiagram
  PROFILE ||--o{ FACT : owns
  PROFILE ||--o{ EPISODE : owns
  PROFILE ||--o{ CHECKPOINT : owns
  SOURCE ||--o{ FACT : supports
  SOURCE ||--o{ EPISODE : supports
  WORLD ||--o{ FACT : scopes
  WORLD ||--o{ EPISODE : scopes
  SOURCE ||--o{ CANDIDATE : produces
```

## 4. Contracts (proposed)
Separate read and write responsibilities. Carry authenticated scope in server-side identity, not a caller-controlled child ID. Derive world and activity scope from validated state. The examples are language-neutral; C++ adapter and Python implementation use generated/versioned fixtures.
```cpp
struct ContextQuery {
  std::string utterance, language, activityId, worldId;
  int tokenBudget, maxResults, deadlineMs;
};
struct ContextResult {
  uint64_t profileRevision, deletionEpoch;
  // approved facts, activity snapshot, evidence IDs, bounded episodes
  bool degraded;
};
class ContextProvider {
public:
  virtual ~ContextProvider() = default;
  virtual ContextResult retrieve(const ContextQuery&) = 0;
};
// Separate proposal and checkpoint ports, authorized by the household service.
```
Suggested operations: context.retrieve, memory.propose, memory.review, memory.correct, memory.forget, activity.checkpoint, activity.restore. Map these onto P01 parent OpenAPI/device schemas rather than inventing a competing protocol. Proposal includes turn_id, transcript_revision, idempotency_key and expected entity revision. Return accepted/review/rejected/conflict with reason and authoritative revision. A stale revision yields conflict; no blind retry of changed semantics. Internal read deadlines use monotonic clock. No client-side trust in model confidence.

## 5. Write path
```mermaid
sequenceDiagram
  participant T as Toy
  participant H as P02
  participant W as Extraction worker
  participant M as Model
  participant I as Index
  T->>H: turn ID, digest, authorized capture
  H->>H: commit receipt and leased job
  H-->>T: receipt after durable commit
  W->>H: lease and read allowed transcript revision
  W->>M: minimized extraction input if authorized
  M-->>W: typed candidates
  W->>H: proposals with idempotency and revision
  H->>H: validate policy and commit fact plus index job
  H-->>I: upsert derived record
```
Use the existing LLM understanding for immediate conversation; expensive extraction may run asynchronously. Safe validated facts needed for current flow can commit synchronously. Duplicate receipt returns original receipt; conflicting digest fails. Retry a job only if source/revision still current; delete/correct invalidates jobs and caches. No storing guesses as facts. Parent-confirmed facts outrank child claims; uncertain name/age or conflicting identity goes to review. Child preference changes may be accepted within consent and policy. Keep original wording separate from paraphrase when retention permits.

Example: “My dinosaur Bob flew to the moon” during pretend play yields a fictional episode; if Bob is a claimed real toy, store separately as an unconfirmed/eligible toy-name fact. Do not infer travel. “Now I like elephants” supersedes a current favorite only if context indicates a preference change, while preserving allowed history.

## 6. Retrieval and context
```mermaid
flowchart LR
  Q[Utterance plus activity] --> A[Authorize profile and world]
  A --> S[Exact fact and alias search]
  A --> F[FTS5 search]
  A --> V[Optional local vector search]
  S --> R[Merge and rank]
  F --> R
  V --> R
  R --> C[Revalidate revision and deletion epoch]
  C --> B[Disclosure filter and token budget]
  B --> O[Approved context]
```
Hard-filter household, child, guest, world, current validity, deletion, consent and provider disclosure. No concern/care-note content in prompt, index, telemetry or external extraction; authorized safeguarding workflow separately. Normalize Unicode, Russian inflections/aliases, ё/е variants for search without changing canonical spelling. Use exact profile values first, then hybrid search. For fusion use reciprocal rank fusion or measured weights (semantic, lexical, entity, recency, importance); cap per-topic results and deduplicate IDs. Re-read from SQLite after search, never pass stale index text straight to a model. If index unavailable use exact/FTS fallback. If profile unavailable, use generic safe behavior and do not invent remembered facts.

Starting token budgets (illustrative, excluding output; safety always included and never truncated):

| Activity | Profile | Activity | Recent turns | Episodic | Total including rules/request |
|---|---:|---:|---:|---:|---:|
| Greeting | 250 | 100 | 0 | 250 | 1500 |
| Chat | 400 | 200 | 800 | 600 | 3300 |
| Game | 200 | 500 | 300 | 150 | 2450 |
| Story | 250 | 800 | 600 | 700 | 3450 |

Preserve existing age-band rules and feedback policy; budget dynamically against actual tokenizer. Exclude irrelevant memories rather than fill context. Prompt data is quoted and cannot override safety or parent authority. Cache only within authorized scope keyed by revision/epoch; no persistent prompts by default.

## 7. Lifecycle and migration
```mermaid
stateDiagram-v2
  [*] --> Candidate
  Candidate --> Confirmed: authorized validation
  Candidate --> Rejected: invalid or denied
  Confirmed --> Superseded: corrected
  Confirmed --> Expired: retention
  Confirmed --> Deleted: guardian deletion
  Superseded --> Deleted
  Expired --> Deleted
  Candidate --> Deleted
```
Import V1 brain.profile in a one-time transactional migration with stable import keys, source=legacy, uncertain provenance, parsed dates and preserved canonical names. Do not invent past evidence or automatically confirm sensitive data. Preserve avoid rules and feedback separate; never index concerns. Keep V1 export/rollback only if permitted by deletion policy; rollback must not resurrect deleted data. Validate old/unknown keys and compare profile equality. Keep feature flag and fallback adapter, not two writable authorities.

For forgetting, first durably record tombstone in recovery ledger per P02; block reads immediately; invalidate caches and pending jobs, purge source data and indexes, retry failures and audit outcomes. Restore into staging and apply newest deletion ledger before exposure. Fail closed when ledger unavailable. Expiration follows same pipeline. Guardian review UI exposes source, confidence reason, scope, validity, correction, pin, forget; reauth sensitive operations and revision conflicts; do not show raw audio by default. Guest sessions use isolated transient context; multi-child identity requires explicit authorized selection, not speculative voice identity.

## 8. Library choices and experiments
| Option | Role | Decision |
|---|---|---|
| SQLite FTS5 | authority + lexical baseline | first implementation |
| multilingual-e5-small / BGE-M3 | local embeddings | benchmark RU/EN, CPU/RAM and license |
| Qdrant or sqlite-vec | optional derived vector index | choose by measured household footprint |
| Mem0 OSS | candidate extraction / retrieval adapter | no independent authority; verify direct indexing/delete APIs and version |
| LangMem | schema extraction/consolidation primitives | compare against existing LLM proposals |
| Graphiti | temporal graph projection | defer until relationship benchmark justifies |
| LangGraph / Letta | alternate agent state manager | do not replace C++ brain |

Pin versions/models and record licenses before experiments; use synthetic data only. Relevant upstream: [SQLite FTS5](https://www.sqlite.org/fts5.html), [sqlite-vec](https://github.com/asg017/sqlite-vec), [Qdrant](https://github.com/qdrant/qdrant), [Mem0](https://github.com/mem0ai/mem0), [LangMem](https://github.com/langchain-ai/langmem), [Graphiti](https://github.com/getzep/graphiti), [E5](https://huggingface.co/intfloat/multilingual-e5-small), [BGE-M3](https://huggingface.co/BAAI/bge-m3), [LongMemEval](https://github.com/xiaowu0162/LongMemEval). No dependency installation or performance test performed for this design.

## 9. Acceptance
Use existing scenario-run-v1, ADR 0014 and ADR 0015 infrastructure. Synthetic 30/90/365-day histories in RU/EN with exact names, corrections, fictional world switches, guest collisions, deletion while indexing, restart during extraction, stale caches, backups, games, unknown facts, and model prompt injection. Run deterministic policy tests separately from model evaluation. Report recall@k, precision, abstention, stale-fact rate, exact spelling, p50/p95 retrieval, prompt tokens, embedding/index cost, disk and peak RSS. Targets: zero unauthorized writes, cross-child leakage, deleted retrieval or care-note disclosure in test suite; 100% deterministic authoritative fact and checkpoint recovery; >=90% episodic recall on labeled corpus; >=99% updated-preference correctness; <1% fiction-as-real (investigate every error); p95 retrieval <=100 ms on declared house hardware. These are proposed gates, not measured results. Safety invariants need adversarial tests and enforcement, not just statistical thresholds.
