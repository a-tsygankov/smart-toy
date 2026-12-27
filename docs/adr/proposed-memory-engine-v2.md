# Proposed ADR: Memory Engine 2.0 — authority and retrieval

Date: 2026-12-23. Status: **Proposed, not accepted**. Baseline: 84b09dcdf09a760b2b32c34def0d249ecfec0fe6. Allocate an ADR number only after review to avoid concurrent-agent collisions.

**What is built, December 24, 2026.** The toy's own half, without the server: [ADR 0017](0017-memory-that-finds-old-facts.md) and [ADR 0018](0018-maths-practice-that-remembers.md). Points 1, 4 and the deletion rules below still wait for the house and for the owner's decision. Point 3 is answered in the toy by its own word search; embeddings were tried and gave no gain. Point 6 was not run. Status, diagrams and results: [architecture](../design/memory-engine-v2.md). The text below is the proposal of December 23, unchanged.

## Context
The portable C++17 brain already keeps ChildProfile, ProfileStore, up to 60 dated/topic memories, feedback, age bands, prewritten lines and deterministic activities. The architecture handoff describes last-20 recall in free talk. Hosted D1 blobs are a synthetic-reviewer implementation, not a production child-data store. P01 defines transport; P02 owns durable household writes in Python/FastAPI + SQLite; P03 proposes replies and facts; P05 owns guardian workflows. ADR 0008 records a cross-device stale-write risk. We must preserve offline behavior and Russian/English support.

## Decision proposed
1. P02 SQLite is the single authority per household. Preserve existing ProfileStore/BrainLink and C++ scenario behavior. Extend with a read-only context provider and separate proposal/checkpoint interfaces. The local simulator can use an equivalent in-process provider; WASM uses a bounded mock for synthetic data until P01 integration.
2. Core profile, facts, activity checkpoints, safety policies, feedback, and episodic memory are distinct. Structured facts use typed values and provenance. A child statement is a claim, not necessarily a verified fact. Preserve fictional worlds and uncertainty. Parent-locked data cannot be overwritten by a model or guest.
3. Default retrieval: exact keys, aliases, SQL filters, FTS5, then optional local multilingual embeddings. Recency is a ranking signal, not an eligibility rule. Every returned item is authorized and revalidated against the authoritative revision. No care notes or concern text enter model context; only approved play rules may.
4. Models propose candidates. P02 validates and commits transactionally with an idempotency key and expected revision. No library writes the authority directly. Indexes are derived and disposable; deletion tombstones suppress retrieval immediately, including stale caches and restored backups.
5. Retrieval is bounded by activity, token budget, deadline and provider disclosure policy. No silent cloud fallback. A local model failure yields safe local scripted behavior unless an external provider is explicitly authorized. Do not make memory retrieval an availability dependency for stop/mute or offline activities.
6. Evaluate Mem0, LangMem and Graphiti on synthetic fixtures behind adapters. Ship none by default unless a repeatable benchmark demonstrates advantage. Keep model and embedding providers replaceable.

## Alternatives
- Keep last-20 only: simplest but misses old relevant facts and evicts important memories.
- Mem0 as sole authority: convenient extraction but conflicts with P02 ownership and deletion guarantees.
- LangGraph/Letta as brain: duplicates activity authority and breaks portable/offline behavior.
- Graph-first: powerful temporal queries; operational overhead not yet justified.
- SQLite + optional derived search: recommended because consistent with P02 and incremental.

## Consequences
New contract and schema migrations; explicit memory revision, deletion epoch and context budgets; test isolation, recovery, correction, expiration and bilingual recall. Retain raw evidence only when authorized and necessary; do not promise permanent transcript storage. Audit logs contain identifiers/outcomes rather than child utterances. The hosted reviewer path must stay synthetic. Do not modify accepted ADRs until owner approves.

## References
- [Architecture handoff](../handoffs/architecture.md), [companion handoff](../handoffs/companion.md)
- [P01](../superpowers/plans/packages/01-contracts.md), [P02](../superpowers/plans/packages/02-house.md), [P03](../superpowers/plans/packages/03-play.md), [P05](../superpowers/plans/packages/05-parent.md)
- [ADR 0003](0003-age-adaptation-and-feedback.md), [ADR 0008](0008-parent-app.md), [ADR 0012](0012-talk-that-fits-the-moment.md), [ADR 0013](0013-games-that-follow-the-child.md)
- [Detailed design](../design/memory-engine-v2.md), [implementation plan](../handoffs/memory-v2.md)
