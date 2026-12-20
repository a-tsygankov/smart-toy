# toy-sim Menu and Conversation Log Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A ☰ Menu button in the toy-sim window that runs every shortcut (plus live laptop-speaker and LLM toggles), and a conversation log (L) where any recent toy line can be marked.

**Architecture:** Two SDL-free units in `toy_sim_backend` so they can be unit-tested: an action table (`sim_actions`) that the window's F1 help, menu and key handler all use, and a conversation record (`sim_conversation`) fed by `logSpeech`. `markLast` becomes a wrapper over a new `markSaid(id)` like the web backend's `markLine`. The window (`sdl_window.cpp`, not unit-tested) draws the menu and log views following `drawVoiceDrop` / `drawMemory`.

**Tech Stack:** C++17, SDL2, CMake/ctest; tests are plain executables with the existing `CHECK` style (`toy/tests/*.cpp`).

**Spec:** `docs/superpowers/specs/2026-12-20-sim-menu-design.md`

## Global Constraints

- Work in the main checkout `/Users/adancha/code/own/smart-toy`, on top of the uncommitted work there. **Commit nothing** (the user said "Not yet"); the "Checkpoint" steps below only run the tests.
- Every existing shortcut keeps working exactly as now; X still marks the last line.
- No native menu bar, no new dependencies.
- Display presets 1-5 already switch live by key, so they get menu rows; only the `--preset` start value stays a startup option.
- Menu toggles are not saved between runs; the command line sets the start value.
- The log is per run (not saved); marks are saved as today (`saveFeedback`).
- Only toy lines can be marked; the history is `LocalBrainLink::kSaidHistory` (64) toy lines.
- toy-sim has no version string of its own (only the ESP32 front has one, untouched here), so there is nothing to bump; `toy/README.md` gets the new keys (L, Menu).

## Review Focus

1. **Typing while a view is open:** the menu or log must not swallow keys meant for the mark form's text box (Enter/Esc/Backspace), nor open on letters typed into it. Pinned by Task 5's manual check list; keep `typing_` handled first in `handle()`.
2. **A line that drops out of the history while selected/being marked:** marking it must fail with "that line is too old to mark", not mark another line. Test in Task 2.
3. **Laptop speaker toggled off mid-sentence:** the line must end without waiting for the PC queue, and the PC must go quiet. Test in Task 3.
4. **LLM toggled while the model is thinking:** the current answer still arrives (the async call holds its own pointer); the next turn uses the new setting. Test in Task 3.
5. **Parrot mode / no keys / no board:** rows that cannot work (`Conversation…` without a link, `LLM` without a chain, `Laptop speaker` without `--device`) show as disabled and do nothing when clicked. Test in Task 1 (`available` flags).

---

### Task 1: Action table shared by help, menu and keys

**Files:**
- Create: `toy/backends/sim/src/sim_actions.hpp`, `toy/backends/sim/src/sim_actions.cpp`
- Modify: `toy/CMakeLists.txt` (add `sim_actions.cpp` to `toy_sim_backend`; add test target `toy_sim_ui_tests` from `tests/sim_ui_tests.cpp`, `add_test(NAME sim_ui ...)`)
- Test: `toy/tests/sim_ui_tests.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace toy::sim {
  enum class ActionKind { Do, View, Toggle, Step };  // View: closes the menu; Toggle/Step: keeps it open
  enum class Need { None, Brain, Link, Voices, Feedback, Device, Llm };  // when the row is usable
  enum class ActionId { Squeeze, Type, Stop, Mute, Shutter, StartOver, Band,
      Memory, MemoryScroll, MarkLast, Marks, Conversation,
      NextVoice, VoiceList, Studio, VoicesPage, Pitch,
      Temperature, Battery, Charger, RoundScreen, Preset, Zoom, Screenshot,
      Face, EyePanel, Mood, Character, Material, Quality, AutoRotate, Movement, Turn,
      LaptopSpeaker, Llm, Help, Quit };
  struct ActionInfo { ActionId id; const char* group; const char* keys; const char* label;
                      ActionKind kind; Need need; bool inMenu; };
  const std::vector<ActionInfo>& simActions();   // in help order
  struct ActionContext { bool brain, link, voices, feedback, device, llm; };
  bool available(const ActionInfo& a, const ActionContext& c);
  }
  ```
  Groups and copy: exactly the current `drawHelp` groups/rows (TALK TO THE TOY, GROWN-UP, VOICE, DEVICE, FACE, WINDOW), plus `{"L", "conversation log (mark any line)"}` in GROWN-UP and a new `SETTINGS` group: `LaptopSpeaker` (keys `""`, label `"laptop speaker"`, Toggle, Need::Device) and `Llm` (keys `""`, `"LLM understanding"`, Toggle, Need::Llm). Rows that are scroll/hold gestures (`Squeeze` "Space / hold click", `MemoryScroll`, `Turn`, `Pitch`, `Zoom`, `Temperature`, `Battery`, `Preset`) are `inMenu = false` except where a menu row makes sense — builder's call, but `Squeeze` and `Quit` stay out of the menu.

- [ ] **Step 1: Write the failing tests** in `sim_ui_tests.cpp`:
  - `testEveryActionOnce`: every `ActionId` value from `Squeeze` to `Quit` appears exactly once in `simActions()`.
  - `testHelpGroupsInOrder`: groups appear contiguously in the order TALK TO THE TOY, GROWN-UP, VOICE, DEVICE, FACE, SETTINGS, WINDOW.
  - `testConversationRow`: the `Conversation` row has `keys == "L"`, kind View, need Link.
  - `testAvailability`: with `ActionContext{}` (all false) `LaptopSpeaker`, `Llm`, `Conversation`, `MarkLast`, `NextVoice` are unavailable and `Mute`, `Help` are available; with all true, all are available.
- [ ] **Step 2: Run** `cmake --build build -j && ctest --test-dir build -R sim_ui --output-on-failure` — expect a build failure (`sim_actions.hpp` missing).
- [ ] **Step 3: Implement** `sim_actions.hpp/.cpp` as above (a static vector; `available` maps `Need` to the context field).
- [ ] **Step 4: Run** the same command — expect `sim_ui` PASS.
- [ ] **Step 5: Checkpoint** — `ctest --test-dir build` all pass (no commit).

### Task 2: Conversation record and marking any line

**Files:**
- Create: `toy/backends/sim/src/sim_conversation.hpp`, `toy/backends/sim/src/sim_conversation.cpp`
- Modify: `toy/backends/sim/src/sim_app.hpp` (add `Conversation* conversation = nullptr;` to `App`; declare `markSaid`), `toy/backends/sim/src/headless.cpp` (`logSpeech` appends; `markLast` → `markSaid(app, app.link->lastSaidId(), ...)`), `toy/backends/sim/src/main.cpp` (own a `Conversation`, set `app.conversation`), `toy/CMakeLists.txt` (add source)
- Test: `toy/tests/sim_ui_tests.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct ConvLine { bool toy = false; std::string text; std::string source; uint32_t saidId = 0;
                    std::optional<brain::MarkReason> mark; };
  class Conversation {
   public:
    // who: "toy" or "child" (other logSpeech kinds such as "llm" are ignored).
    // saidId: LocalBrainLink::lastSaidId() for a toy line, 0 for the child.
    void add(const std::string& who, const std::string& text, const std::string& source, uint32_t saidId);
    // Drops lines older than the oldest toy line still marked-able (oldestSaidId);
    // child lines before it go too.
    void trim(uint32_t oldestSaidId);
    void setMark(uint32_t saidId, brain::MarkReason r);
    const std::deque<ConvLine>& lines() const;
  };
  // Marks one of the toy's recent lines by id (LocalBrainLink::said). spec as markLast.
  // Fails with "that line is too old to mark" / "the toy has not said anything yet".
  bool markSaid(App& app, uint32_t id, const std::string& spec, std::string& message);
  ```
  `markSaid` uses the record's own `child` and `band` (as `web_main.cpp` `markLine` does), saves via `saveFeedback`, and calls `app.conversation->setMark` when present. `logSpeech` for `"toy"` takes source/id from `app.link->saidHistory().back()` when the link exists, then trims to `saidHistory().front().id`.

- [ ] **Step 1: Write the failing tests:**
  - `testConversationOrderAndTrim`: add child "привет", toy "Привет!" (id 1), child "как дела", toy "Хорошо" (id 2); `lines().size()==4`, `lines()[1].toy && lines()[1].saidId==1`; after `trim(2)`, `lines().size()==2` and `lines()[0].text=="как дела"`.
  - `testIgnoresOtherKinds`: `add("llm", ...)` leaves `lines()` empty.
  - `testSetMark`: `setMark(2, MarkReason::Scary)` sets `lines()[3].mark == Scary`; unknown id changes nothing.
- [ ] **Step 2: Run** `ctest --test-dir build -R sim_ui` after building — expect build failure.
- [ ] **Step 3: Implement** `Conversation`, `markSaid`, the `logSpeech`/`markLast`/`main.cpp` wiring.
- [ ] **Step 4: Add a headless script test** `toy/tests/scripts/mark_earlier_ru.txt` + `add_test(NAME sim_mark_earlier_ru ...)`: needs a script command `mark_line <n-back> <reason>[|note[|better]]` (n-back 1 = the line before the last) parsed in `sim_support.cpp` next to `mark`, run in `headless.cpp` via `markSaid(app, lastSaidId()-n, ...)`. Script: start the intro, let the toy say two lines, `mark_line 1 too_hard|слишком длинно`. PASS_REGULAR_EXPRESSION: `mark +marked too hard[^\n]*: "<the first line's text>"`; and a second run marking `mark_line 70 scary` expects `that line is too old to mark` (Review Focus 2).
- [ ] **Step 5: Run** `cmake --build build -j && ctest --test-dir build -R "sim_ui|sim_mark" --output-on-failure` — PASS, and `sim_marks_ru` still PASS.
- [ ] **Step 6: Checkpoint** — full `ctest` passes.

### Task 3: Live laptop speaker and LLM toggles

**Files:**
- Modify: `toy/backends/sim/src/sim_device.hpp/.cpp` (`void setLaptopSpeaker(bool on)`), `toy/backends/sim/src/sim_app.hpp` (`brain::Understander* llm = nullptr;` — the chain built at start, null without keys), `toy/backends/sim/src/main.cpp` (set `app.llm = llm.get()`)
- Test: `toy/tests/device_link_tests.cpp`, `toy/tests/brain_tests.cpp` (or wherever `LocalBrainLink` async tests live)

**Interfaces:**
- Produces: `void DevicePump::setLaptopSpeaker(bool on);` — sets `cfg_.laptopSpeaker`; turning off clears `echo_`, sets `laptopQueued_ = 0`, and the next `pumpSpeaker` pending ignores the PC. `bool laptopSpeaker() const` already exists. LLM toggle is `link->setUnderstander(on ? app.llm : nullptr)` (no new API).

- [ ] **Step 1: Write the failing tests:**
  - `device_link_tests.cpp` `testLaptopSpeakerOffMidLine` (copy `testLaptopQueueHoldsTheLine`'s setup): while Speaking with `setLaptopQueued(8000)`, call `setLaptopSpeaker(false)`; after the device has played everything plus 60 steps, CHECK Idle. Register as "laptop speaker: off mid-line ends the line".
  - `testLaptopSpeakerOnLive`: start with `laptopSpeaker=false`, `setLaptopSpeaker(true)` before a turn; CHECK `takeLaptopAudio` returns > 0 samples once the device reports playout.
  - LLM: a fake `Understander` that blocks on a promise; start a turn with async on, call `setUnderstander(nullptr)` while it thinks, release the promise; CHECK the reply arrives (`poll` returns true) and the log has the model's `llm intent=` line; next turn logs no `llm` line (Review Focus 4).
- [ ] **Step 2: Run** `ctest --test-dir build -R "device_link|brain" --output-on-failure` — expect the new device tests to fail to compile (`setLaptopSpeaker` missing); the LLM test may already pass (it pins existing behaviour; keep it).
- [ ] **Step 3: Implement** `setLaptopSpeaker` and the `App::llm` wiring.
- [ ] **Step 4: Run** the same — PASS.
- [ ] **Step 5: Checkpoint** — full `ctest` passes.

### Task 4: Window — help from the table, `runAction`, the Menu

**Files:**
- Modify: `toy/backends/sim/src/sdl_window.cpp`

**Interfaces:**
- Consumes: `simActions()`, `available()`, `ActionContext` (Task 1); `DevicePump::setLaptopSpeaker` and `App::llm` (Task 3).
- Produces (Window members): `void runAction(ActionId id, int dir = 1);` `ActionContext actionContext() const;` `bool menu_ = false; int menuCursor_ = 0, menuFirst_ = 0; SDL_Rect menuButton_{}, menuBox_{}; std::vector<std::pair<SDL_Rect, ActionId>> menuRows_;` `void drawMenu(); void menuClick(int x, int y); void menuKey(const SDL_KeyboardEvent&);`

- [ ] **Step 1: `drawHelp` from the table:** replace the literal `groups` vector with a loop over `simActions()` (group headers when `group` changes). Visual check: F1 shows the same rows as before plus L and SETTINGS.
- [ ] **Step 2: `runAction`:** a `switch` over every `ActionId` with no `default` (so `-Wswitch` flags a missing one), each case the body of today's key case; `dir` = −1 for Shift/Left variants (mood back, pitch down, band unchanged). Key cases in `handle()` call `runAction` instead of their inline bodies. `LaptopSpeaker`: `app_.device->setLaptopSpeaker(!on)`, and when turning off `SDL_ClearQueuedAudio(play_)`. `Llm`: toggle `llmOn_` (start: `app_.llm != nullptr && opt.llm == "auto"`), `app_.link->setUnderstander(llmOn_ ? app_.llm : nullptr)`. Both set `notice_` `"laptop speaker: on|off"` / `"LLM: on|off"` for 2500 ms.
- [ ] **Step 3: Menu button and drop-down:** `☰ Menu` drawn top-right of the side panel (`menuButton_`, beside the "SMART TOY SIMULATOR" title; use `"= Menu"` if the font lacks ☰). Click toggles `menu_`. `drawMenu` follows `drawVoiceDrop`: group headers in `kAccent`, rows `label` left and `keys` right in `kDim`; Toggle rows show `[x]`/`[ ]` state (Mute, Shutter, Charger, Auto-rotate, Laptop speaker, LLM); Step rows show the current value (`Age band: 3-4`, `Face: eye`); unavailable rows in `kDim` and inert. Click: run the row; `View` and `Do` rows close the menu; `Toggle`/`Step` keep it open. Up/Down/Enter, wheel scroll, Esc closes. Mouse/keys go to the menu first while `menu_` (after `typing_` and `help_`, before `studio_`).
- [ ] **Step 4: Build and run** `cmake --build build -j && ctest --test-dir build` — all PASS (no new failures; `-Wswitch` clean).
- [ ] **Step 5: Manual check** with `./build/toy/toy-sim --preset gc9a01 --scale 2 --llm auto`: every menu row does what its key does; band/face toggles keep the menu open; Esc closes; F1 unchanged apart from the additions; with `--brain parrot` the brain rows are dim.

### Task 5: Window — conversation log view

**Files:**
- Modify: `toy/backends/sim/src/sdl_window.cpp`, `toy/README.md` (keys table: L, Menu)

**Interfaces:**
- Consumes: `App::conversation`, `ConvLine`, `markSaid` (Task 2); `ActionId::Conversation` (Task 1).
- Produces: `bool logView_ = false; int logCursor_ = -1; int logScroll_ = 0; uint32_t markId_ = 0;` `void drawLog(int x, int y); void logClick(int x, int y);`

- [ ] **Step 1: The view:** `runAction(Conversation)` toggles `logView_` (closing memory/voices/notes/mark views, like F3/F6 do), cursor on the newest toy line, scrolled to the bottom. `drawPanel` dispatches to `drawLog` first among the views. Rows: `child` / `toy` tag in `kDim`, text wrapped with `utext` to `kPanelW - 8`, toy source on a dim second line, `✓ <describe(mark)>` in `kGreen` for marked lines (`"v"` if the font lacks ✓). Selected toy line on `kRowBg`. Footer: `Up/Down line  Enter mark  Esc close`.
- [ ] **Step 2: Navigation:** Up/Down move between toy lines only; wheel and PgUp/PgDn scroll; click on a toy line selects it, a second click (or Enter) marks it.
- [ ] **Step 3: Marking:** Enter sets `markId_ = line.saidId`, opens the existing mark view (`markView_ = true`) which now shows the chosen line's text (`app_.link->said(markId_)`) instead of `lastSaid()`; X sets `markId_ = 0` (= last). Saving calls `markSaid(app_, markId_ ? markId_ : lastSaidId(), spec, msg)` instead of `markLast`, then returns to the log if it was open. A too-old line shows `msg` as the notice.
- [ ] **Step 4: Build and run** `cmake --build build -j && ctest --test-dir build` — all PASS.
- [ ] **Step 5: Manual check** (Review Focus 1, 5): talk four turns; L shows them in order; mark the second toy line with "too hard" and a note — the notice names that line, F6 lists it, the log shows ✓; typing a note containing "L" or "m" does not open the log or toggle mute; in `--brain parrot` the menu's Conversation row is dim and L does nothing.
- [ ] **Step 6: README:** add `L` and the Menu to the window keys in `toy/README.md`.
- [ ] **Step 7: Final checkpoint** — full `ctest` passes; restart the user's simulator with `--laptop-speaker` for them to try. No commit.
