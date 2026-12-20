# ADR 0007 · Giving the character a life of its own

- **Status:** Proposed, built with the defaults below (December 20, 2026). The owner asked for this work to go ahead without supervision; every default is a setting and can change.
- **Context owner:** Andrey
- **Related:** [ADR 0001](0001-hardware-abstraction-layer.md) (core and HAL), [ADR 0005](0005-device-front-end.md) (the round-screen board), the goggle eye (architecture handoff revision 22).

## Context

Between turns the toy only blinked and swayed its gaze on a sine. Moods came only from the brain's replies and faded 3.5 s after each line. The round-screen board already sends `tap`, `long_press`, `shake` and `pickup`, but the core had no meaning for them (`InputKind` had no such kinds), so the simulator logged them as "not used by the core yet". A toy that a small child holds all day should look like it notices them, gets tired, gets bored, and enjoys being touched, and it should do so offline and on every board.

## Decision

A `Character` in the core (`toy/core/character.hpp`), beside the face renderers, that says how the face should look; `ToyCore` blends that with the reply's mood and the mode's expression. Behaviour that needs words stays in the brain.

### Drives

| Drive | Goes up | Goes down | Default |
|---|---|---|---|
| Energy (1 fresh, 0 exhausted) | dozing (dimmed) or resting | awake time, each turn (−0.02), taps | empty after 45 min awake, full after 4 min dozing |
| Boredom (0..1) | time alone and idle | any interaction, waiting for an answer, dozing | starts at 12 s, full at 40 s |
| Joy (−1..1) | happy (+0.2), excited (+0.25), caring (+0.1) replies, taps (+0.12) | sad replies (−0.3) | drifts to 0, time constant 90 s |
| Excitement (0..1) | squeeze (+0.15), tap (+0.2), excited reply (+0.35), surprise (+0.2), shake, pick-up | | fades, time constant 8 s |

### What the face does

- **Idle mood** (when no reply mood is stronger): sleepy when energy is below 0.35, excited while excitement is high, a small smile when joy is above 0.25, a little sad when below −0.25, curious when bored.
- **Idle bits**, every 7 to 16 s while idle and awake, weighted by the drives: double blink, look around (more when bored), wiggle for attention (bored and still has energy), sigh (very bored and not cheerful), yawn (tired), giggle to itself (cheerful). While waiting for an answer only a double blink, so nothing pulls attention away.
- **Waiting for an answer:** an expectant look straight at the child (curious, 0.45).
- **Held but silent:** after 1.5 s without the child's voice the eye tilts, "go on?"; the voice resets it.
- **Tired:** slower blinks (140 ms fresh, up to 300 ms) and the toy dozes off after half the usual idle time when energy is below 0.2. A squeeze always wakes it and always starts listening.

### Touch and motion (defaults)

| Gesture | Meaning |
|---|---|
| Tap | Giggle: the happy eye with a shaking gaze and a short synthetic "hee-hee" (0.4–0.6 s) through the speaker, a little higher with each tap in a series. Only when the toy is idle; while it thinks, only the face giggles. A giggle is not a reply: a question keeps waiting for its answer. |
| Five taps within 6 s | Dizzy: the gaze circles for 2.2 s, no sound. |
| Long press | The status page (battery, temperature, mode, uptime, turns, mic, Wi-Fi and link lines, and now "feels …  energy N%") for 8 s. The board sends `squeeze_down` at touch and `long_press` after 0.9 s while still held, so a long press is also push-to-talk: if the child's voice was heard (peak at or above `quietLevel`, 0.12), it stays a normal turn; if the hold was silent, it is not a turn and the page shows. When the toy is not listening (muted, idle, resting) the page shows at once. |
| Shake | Dizzy. |
| Picked up | Startle: wide eyes for 0.9 s. |

### Wiring

- HAL: `InputKind::Tap`, `LongPress`, `Shake`, `PickedUp`, appended so the web page's numeric kinds keep their meaning.
- Core: `CoreConfig::character` (`CharacterConfig`), `giggleSound`, `statusPageMs`, `quietLevel`; `ToyCore::playBit`, `setLively`, `character()`; `CoreStatus::faceMood`, `faceMoodLevel`, `hasLook`/`lookX`/`lookY`, `bit`, `drives`, `giggling`, `taps`. `status().mood` stays the reply's mood.
- Device mode: the `eye` message carries the blended `mood`/`mood_level` and the character's `look` (or `look: null` to give the gaze back to the board), all already in front link v1. Blinks stay on the board, so the slower tired blink and the double blink are seen in the simulator window but not yet on the board.
- Simulator: T tap (as the board sends it: a short squeeze, then `tap`), H long press, K shake, J previews the next bit, Shift+J or `--calm` turns the character's life off. Scripts take `tap`, `long_press`, `shake`, `pickup`. The info panel shows energy, joy and boredom; the headless status line adds `bit=` and `energy=`.

## Options considered

- **A. In the core (chosen).** Works offline, on the ESP32 core later and in every simulator; no protocol change; small (one pass per frame, no allocation).
- **B. In the brain.** The brain would send idle moods and gestures over P01. Rejected for the idle life: it would stop when the link drops and adds traffic for something that needs no words. The brain still owns what the toy says, and could later be told about taps (a tickle game) with a P01 event.
- **C. On the board only.** The board already blinks and darts its gaze. Rejected as the main home: tiredness and joy depend on turns and replies, which the board does not see, and the simulator window would differ from the board.

## Consequences

- The toy looks alive while nobody talks to it, and the tap and long press on the board have meanings.
- A shy child who holds the toy for a second without speaking now gets the status page instead of "I didn't hear you". The page times out after 8 s and any squeeze returns to the eye. If this happens with real children, raise the long-press time on the board or require a second gesture.
- A tap while the toy is speaking still stops it, because the board's touch sends `squeeze_down` first (squeeze interrupts the toy). Then the toy giggles.
- Energy, boredom and joy are not saved; a restart gives a fresh, content toy.

## Open questions for the owner

1. Is a giggle on every tap right, or should repeated taps start a tickle game (needs a P01 event to the brain)?
2. Long press: keep "silent hold = status page", or use a different gesture (two-finger, BOOT key) so a shy child never sees it?
3. Should tiredness ever make the toy say "I'm sleepy" (a brain line), or stay on the face only?
4. Idle sounds (a hum, a snore while dozing): off now; wanted?
