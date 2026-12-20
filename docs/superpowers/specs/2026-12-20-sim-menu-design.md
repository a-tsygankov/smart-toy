# toy-sim window: a Menu button and a conversation log

Date: 2026-12-20. Status: approved by the user (menu, then the log "as sketched").
Built in the main checkout on top of the uncommitted macOS/voice/laptop-speaker work.

## Intent

The simulator window does everything through about 30 keyboard shortcuts
(listed by F1). While testing with the ESP32 board, the user wants to click
instead of remembering keys, and to change settings that today need a restart
(`--laptop-speaker` was one) without restarting. After a test session they
want to go back through the conversation and mark any of the toy's lines with
a reason and a comment, not only the last one (X today).

## Goals

- A **☰ Menu** button in the window that runs every shortcut action.
- Live toggles for two settings that are only startup options today:
  **laptop speaker** and **LLM on/off**.
- The menu and the F1 help never drift apart.
- A **conversation log** view: the session's lines, child and toy; any toy
  line still in the history can be marked.

## Non-goals

- No native macOS/Windows menu bar (the window draws its own UI with SDL).
- The display preset stays a startup option (resizing the panel mid-run is risky).
- Shortcuts keep working exactly as now (X still marks the last line).
- The log is not saved between runs (the marks are, as today).
- The child's lines cannot be marked (marks are about what the toy says).

## Approaches

1. **Drawn UI in the window (picked).** Same look and code path as the
   existing voice drop-down (Shift+V), voice studio and side-panel views
   (F3 memory, F6 marks). Same on macOS, Windows and Linux; no new dependencies.
2. Native menu bar. SDL2 has none: Cocoa (Objective-C++) on macOS and Win32
   menus on Windows, two code paths for one feature.
3. Right-click context menu only. Hidden; the point is not needing to know a
   trick. (Right-click may open the same menu as a bonus; builder's call.)

For the log, the history already exists: `LocalBrainLink::saidHistory()`
keeps the toy's last 64 lines with an id, source, child and band, and the web
backend already marks a line by id (`web_main.cpp`, `link.said(id)`). The
window only reads `lastSaid()`. Picked: reuse that history; record the child's
lines alongside in the window so the log reads as a conversation.

## Design: menu

- **Button:** small `☰ Menu` at the top right of the side panel. Click opens
  the menu; click again or Esc closes it.
- **Menu:** a drop-down grouped like the help screen (Talk to the toy,
  Grown-up, Voice, Face, Board, 3D companion), plus a **Settings** group.
  Each row shows the action and its key: `Voice list…  Shift+V`,
  `Age band: 3-4  B`. On/off settings show their state: `Mute ✓`,
  `Laptop speaker ✓`, `LLM ✓`.
- **Use:** click a row to run it. Rows that open a view (voice list, studio,
  memory, marks, conversation, help) open it and close the menu. Toggles and
  steppers (band, pitch, volume) keep the menu open, so several can be
  changed in a row. Up/Down + Enter work; Esc closes. A long menu scrolls
  (wheel) like the voice drop-down.
- **One table:** a single list of actions (group, label, key text, run
  function, optional state function, "keeps menu open" flag) drives both the
  menu and the F1 help screen.
- **Live laptop speaker:** a setter on `DevicePump`. While a board is linked,
  on/off takes effect from the next audio (the PC-queue rule in
  `pumpSpeaker` follows it; turning it off flushes the PC queue). With no
  board linked it switches the link model on/off as `--laptop-speaker` does.
- **Live LLM:** off = `LocalBrainLink::setUnderstander(nullptr)` (offline
  script); on = the chain built at start. Offered only when the chain exists
  (keys found); otherwise the row reads "LLM: no keys" and is disabled. Must
  not race a reply in progress (switch between turns, or let the current
  thinking finish).
- A short notice ("laptop speaker: on") confirms each toggle, like the face
  switch does today.

## Design: conversation log

- Opened with **L** or the menu's `Conversation…` row; Esc or L closes. It is
  a side-panel view like F3/F6 (same exclusivity with the other views).
- Lists the run's lines oldest first, newest at the bottom (scrolled to the
  bottom on open): `child  Я буду называть тебя козявка.` and
  `toy  Козявка! Какое красивое имя! …`, the toy's source dimmed
  (`script`, `joke.ru.3`, `llm:groq/…`). Long lines wrap.
- Wheel or PgUp/PgDn scrolls; Up/Down or a click selects a **toy** line
  (child lines are skipped by the cursor).
- **Enter** or a `Mark` button on the selected toy line opens the existing
  mark form (reason 1–8, then "note | better line") for that line, using its
  `SaidRecord` (text, source, child, band) instead of `lastSaid()`. Saving
  returns to the log.
- Lines marked in this run show `✓ <reason>`.
- Scope: the toy's last 64 lines (`kSaidHistory`), with the child's lines
  between them. Older lines drop off the top.

## Left to the builder

- Exact sizes, colours and placement (follow `drawVoiceDrop` and `drawMemory`).
- Whether toggled settings are saved for next time (default: not saved; the
  command line still sets the start value).
- Where the child's lines are captured (the window already prints the
  transcript lines; a small ring buffer keyed to the toy line ids is enough).
- Tests: the action table (every help row has an action and vice versa); the
  live toggles' effect on `DevicePump`/`LocalBrainLink` where they can be
  driven without a window; marking a line by id from the history (not the last).
