# P02 · House service, private records and recovery

**Own** house/app/{device,profiles,commands,memory,jobs,backup}.py, house/migrations/, tests/house/. Python/FastAPI, SQLite with foreign keys, WAL and durable commit settings on persistent local disk. One house owns each household. API signatures are in P01.

| Local tables | Data and lifecycle |
|---|---|
| devices, guardians, sessions, grants | Household membership, revocable device/guardian credentials, guest flag, capture consent and scope |
| turns, media, jobs | Unique (device_id, turn_id), digest, receipt, capture/receipt times, transcript revisions, transient encrypted audio and restartable extraction status |
| profiles, aliases, facts, sources, routines | Birthdate, names/pronunciation, dated favorites, places, activities, pretend-world scope, recurring schedule and timezone. Keep earlier preferences with dates. |
| care_notes, play_rules, character, game_events | Separately encrypted/restricted medical notes. Only parent-approved play rules reach dialogue. Character version and explicit favorites remain distinct from observed replay counts. |
| commands, events, deletions | Command status, resumable parent event stream, deletion revision and IDs for suppression after recovery |

### 1. Make receipt and processing crash-safe

- [ ] Write test_lost_ack_returns_original_receipt and test_conflicting_digest. Implement commit_turn(device_id, turn_id, digest, audio) → receipt_id. Start with an encrypted audio BLOB and job row in the same transaction. ACK only after commit. Reject over-limit, malformed or unauthorized input.
- [ ] Lease queued work with retry/backoff and expiry. Extract facts with source and expected transcript revision. A crash between stages replays safely. Never overwrite a parent correction or merge a guest turn by default.
- [ ] Run python -m pytest tests/house -k 'receipt or digest or lease'. Include killed-process recovery using a real filesystem database.

### 2. Implement profile, supervision and recovery

- [ ] Enforce paired guardian sessions, scoped device operations, single-use physical pairing, revocation, and optimistic revisions. Log access to care records without recording content. Implement durable command transitions, bounded event history and state resync.
- [ ] Preserve exact quotes and uncertainty separately from extracted facts. For an unclear nickname queue it for parent review. Parent-confirmed fact changes invalidate dependent caches; edited transcript revisions trigger re-extraction. Derive age from birthdate when available.
- [ ] Implement encrypted consistent snapshots using SQLite backup semantics; keep keys outside backup media. For deletion, first durably register tombstones in a separately retained house recovery ledger, then purge sources, derived data and pending jobs. Restore into staging and apply the latest ledger before opening service. Fail recovery closed if that ledger is unavailable. Expire backup generations and document their retention.
- [ ] Run python -m pytest tests/house. Verify duplicate retries, stale concurrent edits, midnight/DST routines, guest isolation, no care-note disclosure, restore of corrected facts and deletion during extraction. Return migration files, restore transcript and sample anonymized event stream.
