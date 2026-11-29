# Handoff · family memory, supervision and offline play

**Goal.** Build a hardware-independent vertical slice on Linux using a simulated toy and phone browser. See the [software research](../research/software.md). Keep the first conversation scripted so ASR/LLM variation cannot conceal a memory bug.

1. Introduce the toy, ask the child to name it, confirm spelling or pronunciation, play one karaoke gap and save a family joke. Represent original wording, extracted facts and parent corrections separately. Use an idempotent turn ID, transactional write and acknowledgement.
2. Test disconnect before save, disconnect after save before acknowledgement, restart during extraction, deliberate power loss after acknowledged save and offline queue exhaustion. Retry from a simulated device. Expect one copy of every acknowledged turn, no invented source and no silent queue overflow.
3. Add a parent screen for current activity, acknowledged pause, profile, private care notes, pronunciation, favorite songs, language and character. Separate a parent's enduring instructions from playful claims and guest speech. Simulate a sibling saying a different birthday. Check that the original profile survives.
4. Replay the next-day greeting after both processes restart. Correct one Cyrillic letter, swap a favorite, and restore an encrypted backup. Verify correction in the response, removal of deleted data from derived indexes and handling of deletion when restoring an older backup.
5. Test a lost parent connection, stop during playback, and no internet with the LAN still up. The child can always stop locally. Cache an offline song and a tap game. Keep logs free of health notes and raw media by default.

**Return:** schema/turn-flow notes, scripted fixture, short demo, observed failures and open decisions. Keep operating state local. Cloudflare routing can be benchmarked separately with synthetic turns.
