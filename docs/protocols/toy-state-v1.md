# The toy's state, version 1

A saved toy ([ADR 0019](../adr/0019-the-toy-as-a-file.md)). Code: `toy/bridge/toy_state.hpp` (`writeState`, `readState`, `moveTime`, `describeState`, `StateDesk`), page: `web/public/toy-state.js`.

```json
{
  "format": "smart-toy-state",
  "version": 1,
  "at": "2026-12-24T12:00",
  "saved": "2026-12-24T09:00:00Z",
  "origin": "desktop",
  "build": "d487f3a",
  "profile": [
    "version=2",
    "child_name=Андрюша",
    "memory=2026-12-17|pets|Есть кот Тири.",
    "played=riddle|4|2026-12-23"
  ],
  "talk": ["version=1", "at=2026-12-24T11:50", "turn=привет\tПривет, Андрюша!"],
  "marks": ["version=1", "note=2026-12-22||scary|ru|7-8|1|joke.ru.1|Бу!|не пугать|"]
}
```

| Field | What |
|---|---|
| `at` | The toy's own local time when it was saved. In a fast-forwarded story this is the story's time |
| `saved` | The real time, UTC |
| `origin`, `build` | `web`, `desktop` or `story`, and the commit when known. For people; nothing depends on them |
| `profile`, `talk`, `marks` | The lines kept under `brain.profile`, `brain.talk` and `brain.feedback` (`profile.cpp`, `introduction.cpp`, `feedback.cpp`). An empty list: nothing |

Refused: over 900 KB, another format, a version above 1, broken UTF-8, more facts or marks than a toy keeps, a text over 600 characters, a date that does not exist, no `at`. Lines a toy does not know are left out, and an unknown topic becomes `other`. A talk that cannot be read, or that is over 32 KB, is left out.

## stats

What the memory window counts (`StateDesk::stats`): `{since, lastTalk, facts, most, real, over, past, imagined, concerns, kept, week, about, fields, fieldsAll, topics, games, sumsAlone, sumsHelped, sumsTold, sumsWaiting, marks, bytes}`. `real`, `over`, `past`, `imagined` and `concerns` add up to `facts`. `week` counts facts and answers of the last seven days. `topics` and `games` are lists of `[name, times]`, the most first. `bytes` is the size of the profile.

## about

What a page shows before an import: `{child, toy, age, lang, facts, about, games, marks, talk, at, saved, origin, minutesAgo}`. The numbers count entries, `games` counts how often any was played, `talk` tells whether the last exchanges will go on now, and `minutesAgo` is -1 for a state from later than now.
