# Handoff · Russian/English speech, character voice and vision

**Goal.** Pick a speech pipeline for the Ubuntu house and quantify where the toy needs confirmation. Read the [software comparison](../research/software.md).

1. Prepare a consented-adult or synthetic fixture manifest with reference text, language, exact names, pauses and expected game intents. Include “Тебя зовут Бубусь,” “Бубусь сказал буль-буль-плюх,” English, mixed-language names, silence, interruptions and singing. Record quiet, playback and servo conditions. Keep identifiable recordings outside git.
2. Compare multilingual whisper.cpp base/small and Vosk small RU on identical Russian clips. Report hardware, model hashes, CPU/RAM, real-time factor, median and p95 finalization latency, exact nickname hits, spurious words during silence and correct game intents. Run English fixtures through the English-capable configuration. Separate results by language and noise condition.
3. Audition Piper, Silero and an optional hosted adult/synthetic-text sample. Play fixed recordings and generated lines on the same speaker. Blind-rate stress, names, warmth and consistency with the recorded character. Record model, voice, terms and time to first audio. Give a reason for or against custom training.
4. Test OpenCV with red, green, blue, ambiguous and dark objects across daylight and warm lamps. Report wrong guesses and abstentions. A closed shutter must suppress capture. Only expand to an object detector for a defined game with measurable target classes.
5. Deliver a reproducible benchmark command, anonymized result table and recommended RU/EN fallbacks. Label adult-only results distinctly. A later consented child evaluation should report by age band and count how often play continues after a misunderstanding.

**Acceptance:** one repeatable turn from captured audio to audible response, the same inputs across competing engines, and a documented failure case for each selected approach.
