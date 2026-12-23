# ADR 0011: Talking without a squeeze, and over the toy

Status: Accepted (asked for by Andrey, December 23, 2026; built with the defaults below)

## Context

Andrey asked that the toy pause between phrases and listen for the child, and to consider duplex audio: the microphone works while the toy speaks, the toy's own voice is filtered out using what is known about the sound sent to the speaker, and the toy reacts to what the child says (stops and listens, answers, or something else).

[ADR 0009](0009-singing-together.md) allowed listening without a squeeze only inside a song. This record widens that to ordinary talk, because Andrey asked for it. The eye still shows when the toy listens, mute closes the microphone, and nothing is stored.

## Options for telling the child from the toy

| Option | For | Against |
|---|---|---|
| A. Listen only in the pauses | simple, no echo work | the child cannot interrupt a phrase |
| B. Echo gate (ADR 0009, step 2): a voice counts when it is louder than the expected echo | works on any setup | a child quieter than the speaker is missed, and the recogniser hears both voices |
| C. The operating system's canceller (Windows, webrtc, ESP-SR) | mature | different on every target, needs a recent Windows, cannot be tested in CI |
| **D. Our own canceller in the core, told exactly what was played** | the same code on every target, testable, gives clean audio to the recogniser | must handle distortion and two clocks itself |

## Decision

Option D, together with A's pauses and B's idea of measuring what is left.

- **Pauses.** `splitPhrases` cuts a reply at sentence ends. The pause after each phrase depends on the age band. The microphone is open during phrases and pauses.
- **Removing the toy's voice.** `DuplexEar` (`toy/core/duplex_ear.hpp`) finds where the played sound sits in the microphone (correlation with whitened spectra, checked for fit and for the toy being audible whenever it is loud), then subtracts it with an adaptive filter (partitioned frequency-domain Kalman filter, 160 ms). It keeps measuring what is left, and only a voice louder than that counts as the child.
- **Reacting like a listener.** After 80 ms of a child's voice the toy lowers its own. After 350 ms over a phrase, or 120 ms in a pause, it stops and listens. A shorter word goes to the brain while the toy talks on. A false alarm raises the threshold for a while.
- **What the words mean.** `judgeOverheard` sorts them: the toy's own words or nothing (go on), "ага" and other listening sounds (start the cut phrase again), "стоп", "тихо", "подожди" (be quiet and listen), or a real answer or request, which is handled as a turn. "Да" before the question was asked does not answer it.
- **Open windows.** After a question the toy listens for up to 9 s, after a statement for 4 s. The squeeze still works at any time.
- **Where.** `toy-sim` with speech recognition, on by default. `--duplex off`, or "Talk without a squeeze" in the settings, brings the squeeze back. Headless runs keep it off unless asked. Songs keep ADR 0009's own rules.

## Measured (simulated rooms)

The toy's voice was 4 to 16 dB louder than the child in the microphone. Synthetic voices, eight utterances each; tool: [bench/duplex](../../bench/duplex/README.md).

| Room | Echo removed | Child noticed | False alarms |
|---|---|---|---|
| ordinary, four variants | 16 to 26 dB | 31 of 32 | 0 |
| clocks 60 ppm apart | 14 dB | 6 of 8 | 0 |
| speaker clipping | 14 dB | 3 of 8 | 0 |
| speaker distorting heavily | 9 dB | 3 of 8 | 0 |
| clocks 800 ppm apart | 1 dB | 3 of 8 | 0 |
| no echo (headphones) | nothing to remove | 8 of 8 | 0 |
| nobody but the toy | 18 dB | | 0 |

Before cleaning, the recogniser mostly wrote the toy's words; after it, the child's words for most utterances. A lone "стоп" is often misheard.

## Consequences

- With a loud, distorting speaker the child has to wait for a pause. The pauses, the squeeze and the stop button remain.
- Not tried yet with a real speaker, microphone and child. The thresholds may need tuning there.
- **Hosted simulator:** unchanged. The browser gives it words, not sound. The browser's own echo cancellation is the way there.
- **Board:** its microphone and speaker run on clocks of their own. With the board as speaker and microphone the link's delay also makes a stop later. ESP-SR on the board, with its playback reference, is the next step.
- Singing together can use the same ear instead of its echo gate later.

## Needed next: show when and what the toy hears

Andrey asked for this on December 23, 2026. It is not designed or built yet.

- **When it hears.** With the squeeze the child knew when the toy was listening. Now the microphone is also open while the toy talks, and nothing shows it: the face and the simulator's microphone light change only in the listening state. The core already has the facts (`CoreStatus::duplex`, `childOver`, `handsFree`, `hearLevel`).
- **What it heard.** The child, or a grown-up testing the toy, should see that a voice was noticed, what was understood, and what the toy did with it: stopped, went on, waited or ignored it.
- **Where.** To decide: on the toy's own face for a child who cannot read, and in words on the simulator page. It should also be clear when the toy does not hear at all (muted, no microphone, speaker too loud).
