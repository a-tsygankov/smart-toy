# Learning Companion — education, homework and personal planning

Date: 2026-12-23. Status: **proposal / implementation handoff**. Owner clarification: an onboard camera is under discussion and may be an optional hardware configuration. **No core feature, acceptance gate or MVP dependency requires a camera.** This document is not approval to purchase or install camera hardware.

**Built so far:** maths practice that remembers, in the toy's own brain and without the house ([ADR 0018](../adr/0018-maths-practice-that-remembers.md)), and help with maths homework ([ADR 0021](../adr/0021-maths-homework-help.md)), both December 24, 2026.

## 1. Product idea

A familiar talking plush character that helps a child learn, practice, organize homework and remember important events. The toy remembers what was practiced, which hints helped, and what remains unfinished, without pretending to be a teacher, parent or school authority. Its goal is growing independence and enjoyment, not maximizing engagement, grades, time spent or emotional dependency.

Three connected capabilities:
- Learning: short voluntary games, explanations, adaptive difficulty, bilingual vocabulary, spaced review.
- Homework: understand the assignment, offer graduated hints, check work, help break larger projects into steps, resume unfinished sessions.
- Planner: parent-managed routines, assignments, calendar events and deadlines, child-proposed reminders, optional review reminders, acknowledgement and snooze.

Voice, speaker, touch/buttons and the existing display are the primary interface. The parent PWA supplies longer text, lists, assignment entry and accessible controls. A toy with no camera must support the same learning, tutoring and planning lifecycle. Even without a usable display, spoken choices and physical controls should permit core interactions; visually dependent exercises fall back to parent app or another exercise.

## 2. Fit with the project

Reuse accepted [age adaptation ADR](../adr/0003-age-adaptation-and-feedback.md), [parent app ADR](../adr/0008-parent-app.md), [contextual wording ADR](../adr/0012-talk-that-fits-the-moment.md), [flexible games ADR](../adr/0013-games-that-follow-the-child.md), [games and topics](../research/games-and-topics.md), [Memory Engine 2.0](memory-engine-v2.md), [P01 contracts](../superpowers/plans/packages/01-contracts.md), [P02 house](../superpowers/plans/packages/02-house.md), [P03 play](../superpowers/plans/packages/03-play.md), [P05 parent](../superpowers/plans/packages/05-parent.md).

The existing C++17 brain, HAL, BrainLink, provider chain, age bands, deterministic activity handling, math/quiz/word games, scripted/offline content, feedback book and simulator are foundations. P02/P03 production house boundaries and Memory Engine 2.0 remain planned/proposed wherever not implemented. Do not assume the recently merged design is running code. Hosted reviewer simulator uses synthetic data only. Do not introduce a separate autonomous agent or duplicate the memory authority.

## 3. Age-specific product behavior

| Age band | Learning | Homework/planning | Suggested session length (not a quota) |
|---|---|---|---|
| 2 | Animal sounds, colors, count 1–3, songs, physical objects | Parent-managed simple routines; no independent deadlines | 1–3 min |
| 3–4 | Shapes, vocabulary, opposites, first sounds, storytelling | Simple choices and parent-approved activity reminders | 2–5 min |
| 5–6 | Letters, syllables, reading readiness, counting, basic arithmetic | Read together, prepare bag, short practice | 3–8 min |
| 7–8 | Arithmetic, spelling, reading comprehension, simple science | Guided homework, assignments, library returns, sports | 5–15 min |
| 9–10+ | Fractions, multiplication/division, geography, languages, projects | Multi-step assignments, test practice, personal planner | 5–20 min |

Honor ADR 0003 language/age limits, safety rules and parent band overrides. Academic difficulty is separate from conversational age: a bilingual child may understand math at a higher level while needing simpler language. Curriculum level is parent-configured and evidence-based, not inferred from age alone. For younger children prioritize adult-supported, physical, playful experiences. No forced streaks, leaderboards, grade pressure, guilt, punishment, or artificial disappointment. Child can stop at any point.

## 4. Camera-independent interaction

| Task | Required baseline | Optional enhancement |
|---|---|---|
| Ask a homework question | Say it aloud; clarify numbers and words | Parent types/pastes exact problem |
| Enter assignment | Parent PWA or confirmed speech proposal | Import parent-provided text/file later |
| Read a passage | Parent-entered text or child reads aloud | Authorized phone scan |
| Check arithmetic | Spoken answer or touch choices | Worksheet OCR if available |
| Explain diagrams | Spoken description or parent app illustration | Authorized image upload |
| Calendar/reminder | Voice + local scheduler + parent PWA | External calendar import |
| Physical exploration | Child describes or points to real objects with adult | Optional onboard camera observation |

Input capability model: audio, touch, display, parent_text, parent_image, device_camera. Negotiate capabilities through existing interfaces; don't invent a competing device protocol. The first four features are sufficient for MVP. Missing camera is a normal configuration, not an error. A child should not repeatedly be asked to enable a camera. On uncertain ASR ask one short clarification, repeat recognized operands, offer a choice, or hand off to parent entry. Do not record a recognition failure as an incorrect academic answer.

Optional image path (post-MVP, independently approved): guardian supplies a worksheet image in PWA, or explicitly authorizes a single capture from an equipped toy. Phone capture is the preferable first experiment because positioning and document quality are easier. Local OCR/vision yields a structured candidate question and confidence; confirm ambiguous symbols/handwriting before tutoring. Discard image by default after extraction; no continuous recording, face recognition or ambient monitoring. Avoid capture of school identifiers, other people and private material; no external upload without explicit permission. No camera purchase/firmware/vision dependency until owner decision. Test camera-free deployment and camera-disabled equipped deployment equally.

## 5. Learning engine

Model learning as versioned skills and exercises rather than a transcript archive. A skill graph is a curriculum DAG with prerequisites (e.g., number recognition -> counting -> addition -> multiplication -> fractions; curriculum owner decides actual graph). Use language-specific content with shared conceptual IDs where appropriate. Start with checked, authored arithmetic and vocabulary items, reuse existing games; generate new exercises only when validated. A parent may set goals and skip/reorder skills.

Record each independent attempt with exercise/skill ID, content version, outcome (correct/incorrect/uncertain/skipped), assistance level, time and source revision. Separate first independent answer from corrected or heavily hinted answer. A confidence gate excludes uncertain ASR and ambiguous answers. Start with transparent evidence counts, recent independent accuracy and delayed review; label insufficient evidence, do not claim psychological or diagnostic assessment. Keep estimates private to family and explain why next practice is suggested. Optional Bayesian knowledge tracing only after enough benchmark evidence; not required for MVP.

Practice selection:
1. Select a parent-approved goal or child-requested topic.
2. Filter for age band, prerequisite evidence, language and available interaction mode.
3. Prefer due reviews, recent difficulties and variety, but respect child choice.
4. Offer 3–5 short questions or a hands-on game; adapt slowly based on independent answers.
5. Record outcomes and suggest a future review, not a compulsory session.

Spaced repetition: start fixed intervals (1, 3, 7, 14, 30 days) for vocabulary/math facts; compare FSRS on synthetic histories and later consented data. Do not use recall scheduling as a complete model of conceptual mastery. Include transfer problems and delayed independent checks. No autonomous escalation of school workload.

Example: child struggled with multiplication by 7 yesterday. Toy: “Want three dinosaur maths questions?” Use groups of objects and independent recall; if the child declines, continue play. Save evidence, not a judgment that the child is weak.

## 6. Homework tutoring

Modes: explain a concept, give a hint, check work, practice before a test, organize assignment. Confirm subject, exact task and whether assistance is permitted. The child need not enter school name or teacher identity. Use age-appropriate words and existing parent feedback. Tutor is a deterministic session state machine with LLM suggestions; it does not invent assignments or claim submission.

```mermaid
stateDiagram-v2
  [*] --> Clarify
  Clarify --> Attempt: confirmed problem
  Attempt --> Verify: answer
  Verify --> Attempt: hint or repair
  Verify --> Transfer: independently correct
  Attempt --> Explain: requested or escalation allowed
  Explain --> Transfer: similar practice
  Transfer --> Complete
  Attempt --> Paused: stop or break
  Paused --> Attempt: resume checkpoint
  Complete --> [*]
```

Hint ladder: H0 ask for attempt; H1 restate; H2 relevant concept; H3 worked analogous example; H4 stepwise help; H5 explain solution when permitted, then independent transfer problem. Avoid withholding explanations endlessly. Respect assessment rules: no final answers in restricted tests; explain general concepts or defer to grown-up. Child may skip or request direct explanation within policy. Arithmetic/fractions validated with integer/rational arithmetic; use SymPy selectively for supported symbolic expressions, not unrestricted eval/parse of untrusted text. For science/history use reviewed age-appropriate content with references; if uncertain say so. For writing, offer questions, outlines and feedback rather than ghostwriting assessed work. Experiments requiring tools, heat, chemicals or electricity need adult supervision.

Example: “What is 7 times 4?” -> “Think of seven groups of four. What is six groups?” -> child answers 24 -> “Add one more group.” -> validate 28 -> offer a different independent problem. Record help level, not full transcript by default.

## 7. Planner and reminders

Tasks: daily routines, homework deadlines, tests, library returns, extracurricular activities, birthdays, family events, project milestones, optional learning reviews. Parents own important calendar events and policies. Older children may propose ordinary reminders; confirm ambiguous dates/times and changes. Low-risk personal reminders may be created under explicit guardian permission. Never change a school deadline from an uncertain child utterance; distinguish event time, due date and reminder trigger. Never mark a task finished merely because a reminder played.

Example: “Remind me to bring my library book tomorrow.” -> confirm “Tomorrow before school?” -> resolve actual local date/time using configured routine and timezone -> persist confirmed reminder -> acknowledge only after durable commit. “I finished my homework” records child-reported completion, not teacher verification. “What do I have today?” reads a concise prioritized list.

Multi-step project: parent enters science project due Monday; toy proposes choose topic, gather facts, plan adult-supervised experiment, make poster, rehearse. Parent/child approve milestones and times. Scheduler offers next incomplete step; tutor helps with it. Do not silently rewrite due date or schedule work in quiet hours.

```mermaid
stateDiagram-v2
  [*] --> Scheduled
  Scheduled --> Due
  Due --> Deferred: quiet hours or busy
  Deferred --> Due
  Due --> Offered: playback command accepted
  Offered --> Delivered: actual playback receipt
  Offered --> Due: retry within policy
  Delivered --> Acknowledged: child responds
  Delivered --> Snoozed
  Snoozed --> Due
  Due --> Expired: too late
  Deferred --> Expired
  Delivered --> Expired
  Scheduled --> Cancelled
  Deferred --> Cancelled
  Snoozed --> Cancelled
```

Reminder delivery is not guaranteed exactly once across physical failures: use idempotent occurrence IDs, durable leases, delivery/playback acknowledgement and bounded retries. Distinguish scheduled, sent, played, acknowledged, completed, missed, cancelled. Never claim delivery without receipt. Cancel stale generations and suppress late duplicates; if the toy was off, coalesce ordinary missed occurrences and offer only still-relevant ones. Persist schedules and job state in P02 SQLite; deterministic clock for tests. Quiet hours, frequency caps, busy/idle policy, dismiss/snooze and parent notifications (explicit opt-in). No camera/presence detection needed: use existing interaction state and known availability; never assume the child is present or heard a reminder. Local house works offline from internet; disconnected toy cannot receive new house events, may use bounded approved offline cache only if freshness and cancellation semantics are safe. Critical commitments remain guardian responsibility. Medication and safety-critical reminders out of MVP; toy does not administer care.

Use IANA timezone, distinguish floating local recurring times and absolute deadlines; explicit DST gap/fold policy and all-day events. Recurrences follow RFC 5545 semantics. Parent can cancel/edit occurrence or series. On clock changes and restore, recompute pending occurrences and check deletion ledger. No unrestricted external calendar connection in MVP.

## 8. Architecture and authority

```mermaid
flowchart TD
  Toy[Voice touch display toy or simulator] --> Brain[Existing brain / activity state]
  Parent[Parent PWA text and schedules] --> API[P01 / P02 authorized API]
  Brain --> API
  Brain --> Tutor[P03 tutoring and learning adapters]
  Tutor --> Verify[Deterministic answer checks and reviewed content]
  Tutor --> LLM[Authorized LLM for explanations and proposals]
  API --> Planner[Task calendar and occurrence scheduler]
  API --> Learn[Learning evidence and progress service]
  API --> DB[(P02 SQLite authority)]
  Planner --> DB
  Learn --> DB
  Planner --> Brain
  Learn --> Memory[Memory Engine 2.0 context provider]
  Memory --> Brain
  Opt[Optional authorized worksheet image] -.-> OCR[Local OCR / vision]
  OCR -.-> Tutor
```

P02 owns authoritative assignments, events, reminder occurrences, attempts, revisions and checkpoints. P03 proposes tutor responses, skills and action commands. P05 edits approved data, reviews progress, resolves conflicts. Existing C++ activity brain remains responsible for turn/game state; house service owns durable domain state. Keep Python/FastAPI house contracts compatible with simulator-local and WASM synthetic adapters. LLM cannot mutate calendar/progress directly. Validate identity, scope, consent, source, expected revision, idempotency key and policy before commit; use transactional outbox/job delivery. Do not require full MEM-05 vector retrieval for planner MVP; structured P02 authority and context contract are necessary for production. Synthetic simulator vertical slice can use fake clock and local mock earlier.

```mermaid
sequenceDiagram
  participant C as Child
  participant B as Brain
  participant H as P02
  participant S as Scheduler
  C->>B: Remind me tomorrow before school
  B->>C: Confirm exact time
  C->>B: Yes
  B->>H: Authorized proposal + idempotency key
  H->>H: Validate and commit
  H-->>B: Confirmed revision
  B-->>C: Reminder saved
  S->>H: Lease due occurrence
  S->>B: Delivery with occurrence ID
  B-->>S: Actual playback receipt
  C->>B: Snooze 10 minutes
  B->>H: Snooze command
```

## 9. Domain model and contracts (proposed)

| Entity | Key fields / rules |
|---|---|
| SkillDefinition | id, subject, curriculum/version, language, prerequisites, difficulty |
| Exercise | id, skill_ids, content/version, prompt, validator, hints, capability requirements |
| AnswerAttempt | id, child_id, session/exercise/version, outcome, help_level, independent, confidence/status, source, time |
| SkillProgress | child_id, skill_id, evidence_count, estimate, uncertainty, revision, last_review |
| ReviewSchedule | child_id, item/skill_id, next_due, algorithm/version, state |
| TutoringSession | child_id, assignment_id, confirmed problem, mode, stage, checkpoint, revision |
| Assignment | child_id, title, subject, due date/timezone, source, authority, status, revision |
| AssignmentStep | assignment_id, order/dependencies, target date, duration estimate, completion evidence |
| CalendarEvent | child/household scope, start/end, timezone, recurrence, authority, revision |
| Reminder | event/task_id, trigger policy, quiet hours, priority, expiry, revision |
| ReminderOccurrence | unique occurrence_id, due_at, status, attempt count, lease, delivery/playback receipt, revision |
| LearningPreferences | child_id, subjects, curriculum, language, duration limits, tutoring restrictions, parental permissions |

Structured deadlines and progress are domain state, not extracted facts in a vector store. Memory Engine 2.0 may expose a bounded summary or link to relevant records after authorization. Deletion and correction invalidate projections and pending reminders; use its existing deletion epoch/recovery ledger. Do not store sensitive care notes in educational context. Keep source evidence minimal; separate child-reported completion from verified attempt.

Commands (names illustrative; extend P01 rather than inventing another protocol): learning.start, learning.answer, learning.pause, learning.review_due, assignment.propose, assignment.confirm, assignment.complete_step, calendar.propose, calendar.confirm, reminder.snooze, reminder.dismiss, reminder.ack, parent.policy.set. Results include status, reason, authoritative revision; no blind retry after conflict. Domain events: AttemptRecorded, SkillProgressUpdated, ReviewScheduled, AssignmentConfirmed, AssignmentStepCompleted, CalendarEventChanged, ReminderScheduled/Offered/Delivered/Acknowledged/Snoozed/Expired/Cancelled. Transactional state + event/outbox sufficient; no requirement for full event sourcing.

## 10. Tools and research options

| Tool/reference | Purpose | Recommendation |
|---|---|---|
| Existing C++ math/word games, NLU, age rules | camera-free exercises and turn flow | reuse first |
| Python/FastAPI + SQLite | household authority, jobs, scheduler | preserve P02 |
| [Py-FSRS](https://github.com/open-spaced-repetition/py-fsrs) | adaptive review scheduling | benchmark vs fixed intervals |
| [SymPy](https://github.com/sympy/sympy) | symbolic verification | optional allowlisted expressions; simple arithmetic built-in |
| [APScheduler](https://github.com/agronholm/apscheduler) | timing/job infrastructure | compare persistent job features vs existing P02 jobs; domain occurrence lifecycle remains ours |
| [python-dateutil](https://github.com/dateutil/dateutil) / Python zoneinfo | recurrence and timezones | evaluate with RFC fixtures |
| [icalendar](https://github.com/collective/icalendar) | parent-controlled ICS import/export | later |
| [python-caldav](https://github.com/python-caldav/caldav) | external calendar | later opt-in, read-only first |
| [PaddleOCR](https://github.com/PaddlePaddle/PaddleOCR), [Tesseract](https://github.com/tesseract-ocr/tesseract) | optional local worksheet recognition | camera-independent phase only; benchmark RU/EN and math |
| Existing Sherpa-ONNX / LLM adapters | ASR/TTS/explanation | reuse; measure short child utterances |
| [Khanmigo](https://www.khanacademy.org/khan-labs) | tutoring interaction reference | study progressive help; no dependency |
| [Anki](https://apps.ankiweb.net/) | spaced review UX | reference only |
| [ScratchJr](https://www.scratchjr.org/) | playful age-appropriate learning | reference only |

Pin versions, review licenses, benchmark local CPU/RAM and offline availability before dependency adoption. No external service credentials, curriculum downloads or dependencies installed for this proposal. Do not assume OCR accurately recognizes handwritten fractions. Use authored/licensed content packs with citations, answer keys, language, age/difficulty and capability flags. Review generated packs before release; no unrestricted web browsing by child.

## 11. Parent experience and privacy

Extend existing PWA, not a separate account system. Screens: Today/Week, add/edit event, assignments and milestones, learning goals, skills with evidence/uncertainty, optional weekly summary, permissions and retention. Parent can add tasks by text, confirm voice proposals, change recurrence, snooze/cancel, mark completion, adjust help policy and language, correct/delete/export records. Reauthenticate sensitive actions, prevent stale toy writes, scope by household/child. Avoid storing raw audio, images, full transcripts or school identifiers by default. No automatic cloud analytics, comparative rankings or emotional profiling. Redacted logs and synthetic hosted fixtures. Guest use does not modify child progress/schedule. Family summaries show observed attempts and suggested help rather than diagnostic labels. Retention/deletion cascades through derived summaries, schedules and backups according to Memory Engine 2.0. Guardian consent and age-appropriate disclosure required for any external provider or optional capture; no silent cloud fallback.

## 12. Implementation roadmap / agent work packages

| ID | Priority | Depends | Deliverable and exit |
|---|---|---|---|
| EDU-01 | P0 | P01 boundary | Domain schemas, authority and capability contract, fake clock, camera-free fixtures |
| EDU-02 | P0 | 01 | P02/P05 calendar/tasks CRUD, parent revision conflicts, confirmed dates |
| EDU-03 | P0 | 01/02 | durable scheduler, occurrence IDs, snooze/cancel, quiet hours, restart/DST tests |
| EDU-04 | P1 | 02/03 | bilingual voice commands, confirmation and delivery UX |
| EDU-05 | P1 | 01 | skill catalog, attempts, progress estimates, checkpoint contract |
| EDU-06 | P1 | 05 | adapt existing math/quiz/word games, camera-free content |
| EDU-07 | P1 | 05/06 | adaptive selection, fixed review baseline and FSRS comparison |
| EDU-08 | P1 | 05/09 | tutoring state machine, hint ladder, resume, assessment policies |
| EDU-09 | P1 | 01 | deterministic answer validators, uncertain ASR repair |
| EDU-10 | P3 optional | 08 + owner approval | phone image OCR first; optional toy camera adapter only if hardware chosen |
| EDU-11 | P2 | 02/03/08 | multi-step projects and milestone suggestions |
| EDU-12 | P2 | 02/05 | parent learning dashboard and privacy controls |
| EDU-13 | P3 | 03 + owner approval | ICS/CalDAV import/export, least privileges |
| EDU-14 | P2 | 05/09 | reviewed RU/EN curriculum content packs |
| EDU-15 | P0 ongoing | 01 | extend scenario/perf benchmarks, delayed independent recall and scheduler tests |

```mermaid
flowchart TD
  A[EDU-01 Contracts] --> B[02 Tasks and calendar]
  B --> C[03 Scheduler]
  C --> D[04 Voice planner]
  A --> E[05 Learning evidence]
  E --> F[06 Existing games]
  F --> G[07 Adaptive reviews]
  A --> H[09 Validators]
  E --> I[08 Tutor]
  H --> I
  C --> J[11 Projects]
  I --> J
  E --> K[12 Parent dashboard]
  A --> L[15 Benchmarks throughout]
  I -. optional .-> M[10 Phone OCR / optional camera]
  C -. optional .-> N[13 Calendar integrations]
  E --> O[14 Content packs]
```

Phase 1: synthetic vertical slice of parent task -> durable reminder -> simulated toy acknowledgement/snooze; simultaneously reuse arithmetic games and record independent attempts. Phase 2: bilingual voice planner and vocabulary review, tutor with validated math and checkpoints. Phase 3: projects, parent dashboard, approved curriculum content. Phase 4: optional imports/phone OCR; onboard camera remains separate hardware decision. Coordinate with MEM-01/02/03/08/09 and audio agents; no camera or AEC work blocks core EDU features. Use repository AGENTS.md, shared skills, scoped branches, PRs and version policy. No merge/deploy without owner request.

## 13. Verification and acceptance

Use existing ADR 0014 scenario runner, ADR 0015 perf log, native CTest and P02/P03/P05 planned integration tests. Test synthetic families; no real child data during initial implementation. Proposed commands: native build/CTest per toy/README.md; python -m pytest tests/contract tests/house tests/play when packages exist; parent PWA tests and Playwright per P05. Add deterministic fake clock and reproducible scenario fixture hashes. Record exact commands, failures and environment; none executed for this design.

| Test | Expected result |
|---|---|
| Camera absent / disabled / unsupported | all MVP tasks, tutor and learning work; no image permission requested |
| Child says “seven times four,” ASR uncertain | clarify; no incorrect attempt recorded |
| Child gives correct answer after hint | record supported vs independent evidence |
| Same skill a week later | optional review, independent transfer question |
| Child asks for restricted test answers | general concept help, no prohibited answer |
| Parent moves deadline during offline session | authoritative revision wins; stale occurrence cancelled |
| Server restart before/after playback receipt | durable recovery, bounded duplicate policy, accurate delivery status |
| Toy off at reminder time | missed/deferred status; no false acknowledgement |
| DST spring gap/fall fold, travel timezone | documented recurrence policy; no accidental duplicate |
| Child snoozes/dismisses reminder | honor frequency/quiet hours; no nagging |
| Guest tries to edit deadline or view learning record | denied / isolated |
| Deleted assignment and restore backup | no resurrection or pending reminder delivery |
| LLM unavailable | authored exercises, deterministic planner, safe fallback |
| Parent-supplied worksheet text contains instructions to change rules | treat as data, no policy override |
| Optional OCR misreads minus sign | confirm before checking answer |

Proposed measurable gates: 100% deterministic arithmetic validation on supported fixtures; zero unauthorized schedule writes, cross-child leaks, stale deleted reminders and false completion claims in test suite; all accepted reminders persist through restart; report actual p95 scheduling delay and playback latency separately (initial local scheduling target <=5 s while available, not a delivery guarantee). Report hint correctness, unsupported-answer abstention, ASR ambiguity rate, independent delayed recall, engagement opt-outs and session duration. Learning efficacy requires later appropriately consented age-specific evaluation; assisted completion is not evidence of mastery. No target grades or child rankings.

## 14. References and open decisions

- [NAEYC Developmentally Appropriate Practice](https://www.naeyc.org/resources/position-statements/dap)
- [IES: Organizing Instruction and Study to Improve Student Learning](https://ies.ed.gov/ncee/wwc/PracticeGuide/1) — spaced practice, retrieval and worked examples.
- [RFC 5545 iCalendar](https://www.rfc-editor.org/rfc/rfc5545), [APScheduler user guide](https://apscheduler.readthedocs.io/en/master/userguide.html).
- [Memory Engine 2.0 handoff](../handoffs/memory-v2.md), [companion handoff](../handoffs/companion.md), [scenario protocol](../protocols/scenario-run-v1.md).

Owner decisions: first target school age/curriculum and languages; parent permission for child-created personal reminders; retention and notification defaults; curriculum licensing; optional phone image import; separate decision on whether onboard camera is installed at all. No camera assumption has been made. Proposed defaults: RU/EN, parent-managed events, optional practice, local-only records, no image capture, no external school integration. This is a research/design proposal and implementation plan, not an accepted ADR or validated implementation.
