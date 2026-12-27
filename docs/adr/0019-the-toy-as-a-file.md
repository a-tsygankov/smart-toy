# ADR 0019: The toy as a file

Status: Accepted (asked for by Andrey, December 24, 2026; built with the defaults below)

## Context

What a toy knows lived in one place: a folder on the PC, or the server under a reviewer's name. It could not be moved between the simulators, copied before an experiment, or given to a test as a starting point. Andrey asked for export and import of the whole state: memories, facts and games, with correct timestamps.

## Decision

- **One JSON file** ([format](../protocols/toy-state-v1.md)) with the profile, the talk of the moment and the grown-up's marks. Inside are the same lines the brain stores, one per row, so there is one format to maintain and a person can read or edit the file.
- **The brain's own code reads and writes it** (`toy/bridge/toy_state.hpp`), the same in the browser, on the desktop and on the command line. The pages only show it.
- **An import replaces, it does not merge.** Two children's facts must not mix, and merging two histories of one child has no right answer for facts that changed.
- **Checked first.** The person sees whose toy it is, how much it knows and when it was saved. A file that is damaged, too big, from a newer version or with impossible dates is refused, and the toy stays as it was.
- **Dates stay as they were.** On request all of them move together, as if the file had been saved just now: "three days ago" stays three days ago, also inside a fact ("on December 26"). The birthday never moves. For a file from later than now, such as the end of a fast-forwarded story, this is switched on beforehand.
- **A way back.** The replaced toy is kept under `brain.before_import` for seven days. Since December 24, 2026 (Andrey: "protect story/memory/toy from accidental removal") this also holds when the toy starts over, and bringing the earlier toy back keeps the present one in its place. A toy that has only just met somebody does not push out a copy that knows more. Forget in the parent app still deletes the copy, so that nothing forgotten returns.
- **Nothing goes at one press.** Loading, bringing back and starting over show what comes and what goes, and ask. Said aloud, "давай заново" gets a question first; only a plain yes counts, not a model's reading and not silence.
- **What is too old stays out.** A talk is saved only while the toy could still go on with it (12 hours; a game 3).

## Consequences

- The file holds everything the child said that the toy kept, worries included. It is plain text, not encrypted. The page says to keep it like a diary.
- Voice, looks and the choice of model belong to the simulator and are not in the file.
- Marks loaded in the hosted simulator appear in its list of marks like any others, and all reviewers see that list.
- Files saved earlier are not reached by Forget.
- The desktop simulator must be closed before `--import-state`, or it writes its own memory over the new one. The page has no such limit.

## Added later

- **The parent app** saves and loads the file too (Andrey: "Maybe I will need this option in parents app"). It works on the texts on the server, with the checks repeated in JavaScript (`web/public/parent/toy-file.js`), and does not move dates.
